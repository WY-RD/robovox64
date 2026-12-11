#pragma once

#include "CytomicSVF.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace robovox {

// ============================================================================
// TmsChirpExciter: TI TMS5100/5220 silicon glottal chirp excitation (~51 tap
// phase-dispersed glottal pulse with flat spectral envelope and low crest
// factor, eliminating high-frequency comb nulls on F2/F3 formants).
// ============================================================================
class TmsChirpExciter {
public:
    static constexpr int kTableSize = 52;

    void reset() noexcept {
        phase_ = 0.0f;
        hpPrevIn_ = 0.0f;
        hpState_ = 0.0f;
        shPhase_ = 1.0f;
        heldStepped_ = 0.0f;
    }

    void flush() noexcept {
        hpPrevIn_ = flushDenormal(hpPrevIn_);
        hpState_ = flushDenormal(hpState_);
        heldStepped_ = flushDenormal(heldStepped_);
    }

    void setLsiSteppedMode(bool stepped) noexcept {
        setLsiSteppedAmount(stepped ? 1.0f : 0.0f);
    }

    void setLsiSteppedAmount(float amount) noexcept {
        const float clamped = std::clamp(amount, 0.0f, 1.0f);
        if (steppedAmount_ <= 0.0001f && clamped > 0.0001f) {
            shPhase_ = 1.0f;
        }
        steppedAmount_ = clamped;
    }

    float tick(float f0, float sampleRate) noexcept {
        const float safeFs = std::max(8000.0f, sampleRate);
        const float safeF0 = std::clamp(f0, 30.0f, 0.40f * safeFs);
        const float out = evalAtPhase(phase_, safeF0, safeFs);
        phase_ += safeF0 / safeFs;
        if (phase_ >= 1.0f) {
            phase_ -= std::floor(phase_);
        }
        return out;
    }

    float tickAtPhase(float phase01, float f0, float sampleRate) noexcept {
        const float safeFs = std::max(8000.0f, sampleRate);
        const float safeF0 = std::clamp(f0, 30.0f, 0.40f * safeFs);
        const float wrapped = phase01 - std::floor(phase01);
        return evalAtPhase(wrapped, safeF0, safeFs);
    }

private:
    float evalAtPhase(float phase01, float safeF0, float safeFs) noexcept {
        // Native 8 kHz 52-sample TMS chirp lasts ~6.5 ms; at higher f0 smoothly
        // scale chirp duration inside the pitch period to avoid truncation clicks.
        const float periodSec = 1.0f / safeF0;
        const float chirpSec = std::min(0.0065f, 0.92f * periodSec);
        const float chirpFrac = chirpSec / periodSec;

        float raw = 0.0f;
        if (phase01 < chirpFrac && chirpFrac > 1e-5f) {
            const float u = phase01 / chirpFrac;
            const float fIdx = u * static_cast<float>(kTableSize - 1);
            const int i0 = std::clamp(static_cast<int>(fIdx), 0, kTableSize - 2);
            const float frac = fIdx - static_cast<float>(i0);
            raw = kChirpRom[static_cast<std::size_t>(i0)]
                + frac * (kChirpRom[static_cast<std::size_t>(i0 + 1)]
                        - kChirpRom[static_cast<std::size_t>(i0)]);
            if (u > 0.85f) {
                const float fade = 0.5f * (1.0f + std::cos(kPi * (u - 0.85f) / 0.15f));
                raw *= fade;
            }
        }

        if (steppedAmount_ > 0.0001f) {
            shPhase_ += 8000.0f / safeFs;
            if (shPhase_ >= 1.0f) {
                shPhase_ -= std::floor(shPhase_);
                heldStepped_ = std::round(raw * 127.0f) * (1.0f / 127.0f);
            }
            raw += steppedAmount_ * (heldStepped_ - raw);
        }

        // DC blocker at ~25 Hz keeps sub-low clean across arbitrary f0/duty.
        const float hpCoef = std::clamp(1.0f - (157.0f / safeFs), 0.90f, 0.9995f);
        const float y = raw - hpPrevIn_ + hpCoef * hpState_;
        hpPrevIn_ = raw;
        hpState_ = flushDenormal(y);
        return y;
    }

    // Zero-mean phase-dispersed glottal chirp inspired by TI TMS5100 ROM.
    static constexpr std::array<float, kTableSize> kChirpRom{{
        -0.0140f,  0.1960f,  0.5380f,  0.8650f,  0.9650f,  0.6620f,
         0.0120f, -0.6180f, -0.8750f, -0.5840f,  0.0720f,  0.6540f,
         0.7720f,  0.3480f, -0.3260f, -0.7180f, -0.5250f,  0.0950f,
         0.5920f,  0.5240f, -0.0220f, -0.5100f, -0.4680f,  0.0480f,
         0.4460f,  0.3620f, -0.1040f, -0.4020f, -0.2280f,  0.1860f,
         0.3420f,  0.0880f, -0.2420f, -0.2460f,  0.0440f,  0.2440f,
         0.1320f, -0.1460f, -0.1880f,  0.0280f,  0.1680f,  0.0680f,
        -0.1080f, -0.1120f,  0.0320f,  0.1040f,  0.0220f, -0.0740f,
        -0.0520f,  0.0320f,  0.0440f, -0.0120f
    }};

    float phase_ = 0.0f;
    float hpPrevIn_ = 0.0f;
    float hpState_ = 0.0f;
    float steppedAmount_ = 0.0f;
    float shPhase_ = 1.0f;
    float heldStepped_ = 0.0f;
};

// ============================================================================
// LpcVocalTract: 12th/24th-order Levinson-Durbin vocal-tract PARCOR analyzer
// and passive Kelly-Lochbaum all-pole lattice synthesizer.
// Computes continuous vocal tract formants on either ~12 kHz decimated audio
// (P=12, Vintage/Chip) or native 44.1/48 kHz audio (P=24, DigiTech Talker),
// aligned inside engineLatencySamples for zero extra latency.
// ============================================================================
class LpcVocalTract {
public:
    static constexpr int kOrder = 12;
    static constexpr int kWin = 240;       // 20 ms at 12 kHz
    static constexpr int kHop = 48;        // 4 ms at 12 kHz
    static constexpr int kMaxOrder = 24;   // Native 44.1/48 kHz LPC-24 order
    static constexpr int kMaxWin = 960;    // 20 ms at 48 kHz
    static constexpr int kFrameRing = 32;  // Covers up to ~128 ms engine latency

    struct Frame {
        std::array<float, kMaxOrder> k{};
        float gain = 1.0f;
    };

    LpcVocalTract() noexcept {
        reconfigureGeometry();
    }

    void prepare(double sampleRate, int engineLatencySamples = 0) noexcept {
        fs_ = static_cast<float>(std::max(8000.0, sampleRate));
        engineLatencySamples_ = std::max(0, engineLatencySamples);
        reconfigureGeometry();
        reset();
    }

    void reset() noexcept {
        modAaLp_.reset();
        carAaLp_.reset();
        reconLp_.reset();

        modRing_.fill(0.0f);
        modWrite_ = 0;
        preEmphState_ = 0.0f;
        modDecimCount_ = 0;
        hopCount_ = 0;

        for (auto& fr : frameRing_) {
            fr.k.fill(0.0f);
            fr.gain = 1.0f;
        }
        frameWrite_ = 0;
        heldFrame_ = Frame{};
        shTimerSamples_ = 0;
        hasHeld_ = false;

        synthDecimCount_ = 0;
        latticeDelay_.fill(0.0f);
        kCurr_.fill(0.0f);
        gainCurr_ = 1.0f;
        prevLatticeOut_ = 0.0f;
        currLatticeOut_ = 0.0f;
    }

    void flush() noexcept {
        modAaLp_.flush();
        carAaLp_.flush();
        reconLp_.flush();
        preEmphState_ = flushDenormal(preEmphState_);
        prevLatticeOut_ = flushDenormal(prevLatticeOut_);
        currLatticeOut_ = flushDenormal(currLatticeOut_);
        for (float& d : latticeDelay_) {
            d = flushDenormal(d);
        }
    }

    void setWidebandMode(bool wideband) noexcept {
        if (wideband_ == wideband) return;
        wideband_ = wideband;
        reconfigureGeometry();
        reset();
    }

    bool isWidebandMode() const noexcept { return wideband_; }
    int activeOrder() const noexcept { return activeOrder_; }

    void setParcorCoarseMode(bool coarse) noexcept { parcorCoarse_ = coarse; }

    void setSampleAndHoldRate(float hz) noexcept {
        shRateHz_ = std::clamp(hz, 0.0f, 250.0f);
    }

    void setFormantSharpen(float sharpen) noexcept {
        sharpen_ = std::clamp(sharpen, 0.0f, 1.0f);
    }

    void pushModulator(float rawX) noexcept {
        const float lp = modAaLp_.lowpass(rawX);
        if (modDecimCount_++ < decim_ - 1) {
            return;
        }
        modDecimCount_ = 0;

        // First-order pre-emphasis lifts F2/F3 prior to Levinson autocorrelation.
        const float pe = lp - 0.94f * preEmphState_;
        preEmphState_ = lp;

        modRing_[static_cast<std::size_t>(modWrite_)] = pe;
        modWrite_ = (modWrite_ + 1) % activeWin_;

        if (++hopCount_ >= activeHop_) {
            hopCount_ = 0;
            analyzeCurrentFrame();
        }
    }

    float processCarrier(float carrierSample) noexcept {
        const float aaCar = carAaLp_.lowpass(carrierSample);
        if (synthDecimCount_ == 0) {
            stepLatticeFrame();
            prevLatticeOut_ = currLatticeOut_;
            currLatticeOut_ = tickLattice(aaCar);
        }

        const float frac = static_cast<float>(synthDecimCount_ + 1)
                         / static_cast<float>(decim_);
        synthDecimCount_ = (synthDecimCount_ + 1) % decim_;

        const float interp = prevLatticeOut_ + frac * (currLatticeOut_ - prevLatticeOut_);
        const float smooth = reconLp_.lowpass(interp);
        return 1.65f * std::tanh(smooth * 0.60f);
    }

private:
    void reconfigureGeometry() noexcept {
        activeOrder_ = wideband_ ? kMaxOrder : kOrder;
        const float targetFs = wideband_ ? 48000.0f : 12000.0f;
        decim_ = std::max(1, static_cast<int>(std::lround(fs_ / targetFs)));
        fsDecim_ = fs_ / static_cast<float>(decim_);
        activeWin_ = wideband_
                         ? std::clamp(static_cast<int>(std::lround(0.020f * fsDecim_)), 120, kMaxWin)
                         : kWin;
        activeHop_ = wideband_
                         ? std::clamp(static_cast<int>(std::lround(0.004f * fsDecim_)), 24, kMaxWin / 4)
                         : kHop;

        for (int n = 0; n < activeWin_; ++n) {
            const float arg = 2.0f * kPi * static_cast<float>(n)
                            / static_cast<float>(activeWin_ - 1);
            hannWin_[static_cast<std::size_t>(n)] = 0.5f * (1.0f - std::cos(arg));
        }

        const float sigmaF = wideband_ ? 48.0f : 65.0f;
        const float lagFs = wideband_ ? fsDecim_ : 12000.0f;
        for (int m = 0; m <= activeOrder_; ++m) {
            const float tau = static_cast<float>(m) / lagFs;
            const float c = 2.0f * kPi * sigmaF * tau;
            lagWin_[static_cast<std::size_t>(m)] = std::exp(-0.5f * c * c);
        }
        lagWin_[0] *= wideband_ ? 1.0008f : 1.0012f;

        coefAlpha_ = wideband_
                         ? (1.0f - std::exp(-1.0f / (0.0018f * fsDecim_)))
                         : 0.045f;

        const float maxCut = wideband_ ? 14500.0f : 4800.0f;
        const float aaCut = std::min(0.42f * fsDecim_, maxCut);
        modAaLp_.setCoefficients(aaCut, 0.7071f, fs_);
        carAaLp_.setCoefficients(aaCut, 0.7071f, fs_);
        reconLp_.setCoefficients(std::min(0.45f * fsDecim_, maxCut), 0.7071f, fs_);

        updateLatencyHopOffset();
    }

    void updateLatencyHopOffset() noexcept {
        const float frameCenterLag = 0.5f * static_cast<float>(activeWin_ * decim_);
        const float targetSamples = std::max(0.0f,
            static_cast<float>(engineLatencySamples_) - frameCenterLag);
        const float samplesPerHop = static_cast<float>(activeHop_ * decim_);
        hopsBack_ = std::clamp(
            static_cast<int>(std::lround(targetSamples / std::max(1.0f, samplesPerHop))),
            0, kFrameRing - 1);
    }

    void analyzeCurrentFrame() noexcept {
        std::array<float, kMaxWin> winBuf{};
        float energy = 0.0f;
        for (int i = 0; i < activeWin_; ++i) {
            const int idx = (modWrite_ + i) % activeWin_;
            const float s = modRing_[static_cast<std::size_t>(idx)]
                          * hannWin_[static_cast<std::size_t>(i)];
            winBuf[static_cast<std::size_t>(i)] = s;
            energy += s * s;
        }

        Frame frame{};
        if (energy < 1e-8f) {
            pushFrame(frame);
            return;
        }

        std::array<float, kMaxOrder + 1> r{};
        for (int lag = 0; lag <= activeOrder_; ++lag) {
            float acc = 0.0f;
            const int limit = activeWin_ - lag;
            for (int n = 0; n < limit; ++n) {
                acc += winBuf[static_cast<std::size_t>(n)]
                     * winBuf[static_cast<std::size_t>(n + lag)];
            }
            r[static_cast<std::size_t>(lag)] = acc * lagWin_[static_cast<std::size_t>(lag)];
        }

        solveLevinson(r, frame);
        pushFrame(frame);
    }

    void solveLevinson(const std::array<float, kMaxOrder + 1>& r, Frame& out) const noexcept {
        if (r[0] <= 1e-9f) {
            out.k.fill(0.0f);
            out.gain = 1.0f;
            return;
        }

        std::array<float, kMaxOrder> a{};
        std::array<float, kMaxOrder> aPrev{};
        float err = r[0];
        float gainSq = 1.0f;
        const float maxK = wideband_ ? 0.975f : 0.94f;

        for (int m = 0; m < activeOrder_; ++m) {
            float num = r[static_cast<std::size_t>(m + 1)];
            for (int j = 0; j < m; ++j) {
                num -= a[static_cast<std::size_t>(j)]
                     * r[static_cast<std::size_t>(m - j)];
            }
            const float kmRaw = std::clamp(num / std::max(err, 1e-9f), -maxK, maxK);
            float km = kmRaw;
            if (wideband_) {
                km = std::clamp(std::round(kmRaw * 32768.0f) * (1.0f / 32768.0f), -maxK, maxK);
            } else if (parcorCoarse_) {
                km = std::clamp(std::round(kmRaw * 16.0f) * (1.0f / 16.0f), -maxK, maxK);
            }
            out.k[static_cast<std::size_t>(m)] = km;
            gainSq *= std::max(0.02f, 1.0f - km * km);

            aPrev = a;
            a[static_cast<std::size_t>(m)] = km;
            for (int j = 0; j < m; ++j) {
                a[static_cast<std::size_t>(j)] = aPrev[static_cast<std::size_t>(j)]
                    - km * aPrev[static_cast<std::size_t>(m - 1 - j)];
            }
            err *= std::max(0.02f, 1.0f - km * km);
        }

        out.gain = std::clamp(std::sqrt(gainSq), wideband_ ? 0.08f : 0.14f, 1.0f);
    }

    void pushFrame(const Frame& fr) noexcept {
        frameWrite_ = (frameWrite_ + 1) % kFrameRing;
        frameRing_[static_cast<std::size_t>(frameWrite_)] = fr;
    }

    void stepLatticeFrame() noexcept {
        const int readIdx = (frameWrite_ - hopsBack_ + kFrameRing) % kFrameRing;
        const Frame* target = &frameRing_[static_cast<std::size_t>(readIdx)];

        if (shRateHz_ > 1.0f) {
            const int shPeriod = std::max(1, static_cast<int>(std::lround(fsDecim_ / shRateHz_)));
            if (!hasHeld_ || shTimerSamples_ <= 0) {
                heldFrame_ = *target;
                hasHeld_ = true;
                shTimerSamples_ = shPeriod;
            }
            --shTimerSamples_;
            target = &heldFrame_;
        } else {
            hasHeld_ = false;
        }

        const float kScale = wideband_ ? 1.0f : (0.88f + 0.11f * sharpen_);
        const float maxK = wideband_ ? 0.975f : 0.94f;
        for (int i = 0; i < activeOrder_; ++i) {
            const float kt = std::clamp(
                target->k[static_cast<std::size_t>(i)] * kScale, -maxK, maxK);
            kCurr_[static_cast<std::size_t>(i)] += coefAlpha_
                * (kt - kCurr_[static_cast<std::size_t>(i)]);
        }
        gainCurr_ += coefAlpha_ * (target->gain - gainCurr_);
    }

    float tickLattice(float exc) noexcept {
        // Two-multiply all-pole Kelly-Lochbaum lattice for H(z) = G / A_P(z).
        float f = exc * gainCurr_;
        for (int idx = activeOrder_ - 1; idx >= 0; --idx) {
            const auto u = static_cast<std::size_t>(idx);
            f += kCurr_[u] * latticeDelay_[u];
            if (idx + 1 < activeOrder_) {
                latticeDelay_[u + 1] = -kCurr_[u] * f + latticeDelay_[u];
            }
        }
        latticeDelay_[0] = f;
        return flushDenormal(f);
    }

    float fs_ = 48000.0f;
    bool wideband_ = false;
    bool parcorCoarse_ = false;
    int activeOrder_ = kOrder;
    int activeWin_ = kWin;
    int activeHop_ = kHop;
    int decim_ = 4;
    float fsDecim_ = 12000.0f;
    float coefAlpha_ = 0.045f;
    int engineLatencySamples_ = 0;
    int hopsBack_ = 0;

    CytomicSVF modAaLp_;
    CytomicSVF carAaLp_;
    CytomicSVF reconLp_;

    std::array<float, kMaxWin> hannWin_{};
    std::array<float, kMaxOrder + 1> lagWin_{};
    std::array<float, kMaxWin> modRing_{};
    int modWrite_ = 0;
    float preEmphState_ = 0.0f;
    int modDecimCount_ = 0;
    int hopCount_ = 0;

    std::array<Frame, kFrameRing> frameRing_{};
    int frameWrite_ = 0;
    Frame heldFrame_{};
    int shTimerSamples_ = 0;
    bool hasHeld_ = false;
    float shRateHz_ = 0.0f;
    float sharpen_ = 0.55f;

    int synthDecimCount_ = 0;
    std::array<float, kMaxOrder> latticeDelay_{};
    std::array<float, kMaxOrder> kCurr_{};
    float gainCurr_ = 1.0f;
    float prevLatticeOut_ = 0.0f;
    float currLatticeOut_ = 0.0f;
};

}  // namespace robovox
