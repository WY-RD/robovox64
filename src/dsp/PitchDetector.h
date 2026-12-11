// ROBOVOX-64 — YIN pitch detector with 3-state speech classification (A5, A8).
// Runs on a ~24 kHz decimated stream; analysis is driven by per-sample counters (A7).
#pragma once

#include <array>
#include <cmath>
#include <cstdint>

#include "CytomicSVF.h"

namespace robovox {

struct PitchFrame {
    float f0Hz = 0.0f;
    float cmndf = 1.0f;
    float levelDb = -120.0f;
    float zcr = 0.0f;
    float hfRatio = 0.0f;
    bool pitchValid = false;  // this frame alone passes the voicing test
    bool speech = false;
    bool voiced = false;      // with 3-on / 2-off hysteresis
    bool unvoiced = false;
    std::uint32_t index = 0;
};

class PitchDetector {
public:
    static constexpr int kRing = 2048;
    static constexpr int kWindow = 512;
    static constexpr int kHop = 128;
    static constexpr int kMaxTau = 600;
    static constexpr float kThreshold = 0.18f;

    void prepare(double sampleRate) noexcept {
        decim_ = std::max(1, static_cast<int>(std::lround(sampleRate / 24000.0)));
        fYin_ = static_cast<float>(sampleRate / decim_);
        tauMin_ = std::max(2, static_cast<int>(std::floor(fYin_ / 600.0f)));
        tauMax_ = std::min(kMaxTau, static_cast<int>(std::ceil(fYin_ / 60.0f)));
        lp1_.setCoefficients(1500.0f, 0.7071f, fYin_);
        lp2_.setCoefficients(1500.0f, 0.7071f, fYin_);
        hp_.setCoefficients(2500.0f, 0.7071f, fYin_);
        reset();
    }

    void reset() noexcept {
        raw_.fill(0.0f);
        low_.fill(0.0f);
        high_.fill(0.0f);
        lp1_.reset();
        lp2_.reset();
        hp_.reset();
        acc_ = 0.0f;
        decCount_ = hopCount_ = write_ = filled_ = 0;
        onCount_ = offCount_ = 0;
        frame_ = PitchFrame{};
    }

    // Returns true when a new analysis frame is available.
    bool push(float x) noexcept {
        acc_ += x;
        if (++decCount_ < decim_) return false;
        const float xd = acc_ / static_cast<float>(decim_);
        acc_ = 0.0f;
        decCount_ = 0;

        raw_[write_] = xd;
        low_[write_] = lp2_.lowpass(lp1_.lowpass(xd));
        high_[write_] = hp_.highpass(xd);
        write_ = (write_ + 1) & (kRing - 1);
        if (filled_ < kRing) ++filled_;

        if (++hopCount_ < kHop) return false;
        hopCount_ = 0;
        lp1_.flush();
        lp2_.flush();
        hp_.flush();
        if (filled_ < kWindow + tauMax_) return false;
        analyze();
        return true;
    }

    const PitchFrame& frame() const noexcept { return frame_; }
    float yinRate() const noexcept { return fYin_; }
    int hopSamples() const noexcept { return kHop * decim_; }

    // Age (full-rate samples) of the moment a frame describes when it is published: the CMNDF
    // compares the oldest kWindow samples of a (kWindow + tauMax) span, so its centre lies
    // span - kWindow/2 decimated samples back; frames arrive every hop, adding kHop/2 on average.
    int analysisLatencySamples() const noexcept {
        return decim_ * (kWindow + tauMax_ - kWindow / 2 + kHop / 2);
    }

private:
    float at(const std::array<float, kRing>& ring, int ageFromOldest, int span) const noexcept {
        return ring[(write_ - span + ageFromOldest + kRing) & (kRing - 1)];
    }

    void computeFeatures(PitchFrame& f) const noexcept {
        double energy = 0.0, hfEnergy = 0.0;
        int crossings = 0;
        float prev = at(raw_, 0, kWindow);
        for (int j = 0; j < kWindow; ++j) {
            const float r = at(raw_, j, kWindow);
            const float h = at(high_, j, kWindow);
            energy += static_cast<double>(r) * r;
            hfEnergy += static_cast<double>(h) * h;
            crossings += ((r >= 0.0f) != (prev >= 0.0f)) ? 1 : 0;
            prev = r;
        }
        const double meanSq = energy / kWindow;
        f.levelDb = static_cast<float>(10.0 * std::log10(meanSq + 1.0e-20));
        f.zcr = static_cast<float>(crossings) / static_cast<float>(kWindow);
        f.hfRatio = energy > 1.0e-20 ? static_cast<float>(hfEnergy / energy) : 0.0f;
    }

    void computeCmndf() noexcept {
        const int span = kWindow + tauMax_;
        for (int j = 0; j < span; ++j) buf_[j] = at(low_, j, span);

        cmndf_[0] = 1.0f;
        double runningSum = 0.0;
        for (int tau = 1; tau <= tauMax_; ++tau) {
            double d = 0.0;
            for (int j = 0; j < kWindow; ++j) {
                const float diff = buf_[j] - buf_[j + tau];
                d += static_cast<double>(diff) * diff;
            }
            runningSum += d;
            cmndf_[tau] = runningSum > 1.0e-9 ? static_cast<float>(d * tau / runningSum) : 1.0f;
        }
    }

    int findTau() const noexcept {
        int best = tauMin_;
        for (int tau = tauMin_; tau <= tauMax_; ++tau) {
            if (cmndf_[tau] < cmndf_[best]) best = tau;
            if (cmndf_[tau] >= kThreshold) continue;
            while (tau + 1 <= tauMax_ && cmndf_[tau + 1] < cmndf_[tau]) ++tau;
            return tau;
        }
        return best;
    }

    float refineTau(int tau) const noexcept {
        if (tau <= 1 || tau >= tauMax_) return static_cast<float>(tau);
        const float a = cmndf_[tau - 1], b = cmndf_[tau], c = cmndf_[tau + 1];
        const float denom = a - 2.0f * b + c;
        if (std::fabs(denom) < 1.0e-12f) return static_cast<float>(tau);
        const float shift = std::clamp(0.5f * (a - c) / denom, -1.0f, 1.0f);
        return static_cast<float>(tau) + shift;
    }

    void updateHysteresis(bool rawVoiced) noexcept {
        onCount_ = rawVoiced ? onCount_ + 1 : 0;
        offCount_ = rawVoiced ? 0 : offCount_ + 1;
        if (onCount_ >= 3) frame_.voiced = true;
        if (offCount_ >= 2) frame_.voiced = false;
    }

    void analyze() noexcept {
        PitchFrame f = frame_;
        computeFeatures(f);
        computeCmndf();
        const int tau = findTau();
        f.cmndf = cmndf_[tau];
        f.f0Hz = fYin_ / refineTau(tau);
        f.speech = f.levelDb > -50.0f;
        f.pitchValid = f.speech && f.cmndf < 0.20f && f.zcr < 0.25f && f.hfRatio < 0.45f;
        frame_ = f;
        updateHysteresis(f.pitchValid);
        frame_.voiced = frame_.voiced && frame_.speech;
        frame_.unvoiced = frame_.speech && !frame_.voiced;
        ++frame_.index;
    }

    int decim_ = 2;
    float fYin_ = 24000.0f;
    int tauMin_ = 40, tauMax_ = kMaxTau;
    CytomicSVF lp1_, lp2_, hp_;
    std::array<float, kRing> raw_{}, low_{}, high_{};
    std::array<float, kWindow + kMaxTau> buf_{};
    std::array<float, kMaxTau + 1> cmndf_{};
    float acc_ = 0.0f;
    int decCount_ = 0, hopCount_ = 0, write_ = 0, filled_ = 0;
    int onCount_ = 0, offCount_ = 0;
    PitchFrame frame_{};
};

}  // namespace robovox
