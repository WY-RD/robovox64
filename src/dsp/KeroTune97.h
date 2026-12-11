// ROBOVOX-64 v3.1 — Early Antares Auto-Tune (1997-2001 ATR-1 / AT1..4) "KeroTune97" DSP Primitives:
// 1. KeroAutoCorrTracker: classical normalized autocorrelation without 3-tap median or 3-on/2-off hysteresis.
// 2. KeroPitchShifter: clean 80 Hz protective HPF + 4-pt Hermite direct resampling (ratio^alpha formant coupling)
//    + pitch-synchronous short-splice crossfade.
// Pure C++20 header-only, zero heap allocation, real-time safe across 8 kHz..384 kHz.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace robovox {

class KeroAutoCorrTracker {
public:
    static constexpr int kBufSize = 512;
    static constexpr int kBufMask = kBufSize - 1;
    static constexpr float kPi = 3.14159265358979323846f;

    void prepare(float sampleRate) noexcept {
        fs_ = std::clamp(sampleRate, 8000.0f, 384000.0f);
        decim_ = std::max(1, static_cast<int>(std::round(fs_ / 24000.0f)));
        effFs_ = fs_ / static_cast<float>(decim_);
        lpfCoef_ = 1.0f - std::exp(-2.0f * kPi * 1500.0f / fs_);
        reset();
    }

    void reset() noexcept {
        ring_.fill(0.0f);
        rBuf_.fill(0.0f);
        writePos_ = 0;
        decimCount_ = 0;
        hopCount_ = 0;
        lpState_ = 0.0f;
        f0Hz_ = 0.0f;
        voiced_ = false;
        confidence_ = 0.0f;
    }

    bool push(float x, float tracking01) noexcept {
        const float clampedTrack = std::clamp(tracking01, 0.0f, 1.0f);
        lpState_ += lpfCoef_ * (x - lpState_);
        if (++decimCount_ < decim_) return false;
        decimCount_ = 0;

        ring_[static_cast<std::size_t>(writePos_)] = lpState_;
        writePos_ = (writePos_ + 1) & kBufMask;

        const int hopDecim = std::clamp(
            static_cast<int>(std::round(effFs_ * (0.0040f - 0.0022f * clampedTrack))),
            16, 160);
        if (++hopCount_ < hopDecim) return false;
        hopCount_ = 0;
        analyzeFrame(clampedTrack);
        return true;
    }

    float f0Hz() const noexcept { return f0Hz_; }
    bool isVoiced() const noexcept { return voiced_; }
    float confidence() const noexcept { return confidence_; }

private:
    float sampleBack(int backOffset) const noexcept {
        const int idx = (writePos_ - 1 - backOffset) & kBufMask;
        return ring_[static_cast<std::size_t>(idx)];
    }

    float computeNormCorr(int tau, int winLen, float e0) const noexcept {
        float dot = 0.0f;
        float eLag = 0.0f;
        for (int k = 0; k < winLen; ++k) {
            const float a = sampleBack(k);
            const float b = sampleBack(k + tau);
            dot += a * b;
            eLag += b * b;
        }
        return dot / (std::sqrt(e0 * eLag) + 1.0e-10f);
    }

    int selectFirstPeak(int minLag, int maxLag, float peakFloor) const noexcept {
        int bestLag = -1;
        float bestVal = -1.0f;
        for (int tau = minLag + 1; tau < maxLag; ++tau) {
            const float v = rBuf_[static_cast<std::size_t>(tau)];
            if (v >= rBuf_[static_cast<std::size_t>(tau - 1)] &&
                v >= rBuf_[static_cast<std::size_t>(tau + 1)] &&
                v >= peakFloor) {
                bestLag = tau;
                bestVal = v;
                break;
            }
        }
        if (bestLag > 0) return bestLag;
        for (int tau = minLag; tau <= maxLag; ++tau) {
            const float v = rBuf_[static_cast<std::size_t>(tau)];
            if (v > bestVal) {
                bestVal = v;
                bestLag = tau;
            }
        }
        return bestLag;
    }

    void analyzeFrame(float tracking01) noexcept {
        const int winLen = std::clamp(
            static_cast<int>(std::round(effFs_ * (0.015f - 0.004f * tracking01))),
            80, 320);
        const int minLag = std::max(8, static_cast<int>(std::floor(effFs_ / 720.0f)));
        const int maxLag = std::min(kBufSize - winLen - 2, static_cast<int>(std::ceil(effFs_ / 68.0f)));
        if (maxLag <= minLag + 2) {
            voiced_ = false;
            confidence_ = 0.0f;
            return;
        }

        float e0 = 0.0f;
        for (int k = 0; k < winLen; ++k) {
            const float s = sampleBack(k);
            e0 += s * s;
        }
        const float rms = std::sqrt(e0 / static_cast<float>(winLen));
        const float rmsGate = 0.0080f - 0.0055f * tracking01;
        if (rms < rmsGate) {
            voiced_ = false;
            confidence_ = 0.0f;
            return;
        }

        float maxR = -1.0f;
        for (int tau = minLag; tau <= maxLag; ++tau) {
            const float r = computeNormCorr(tau, winLen, e0);
            rBuf_[static_cast<std::size_t>(tau)] = r;
            maxR = std::max(maxR, r);
        }

        const float peakFloor = maxR * (0.94f - 0.14f * tracking01);
        const int bestLag = selectFirstPeak(minLag, maxLag, peakFloor);
        const float bestR = (bestLag >= minLag && bestLag <= maxLag)
                                ? rBuf_[static_cast<std::size_t>(bestLag)]
                                : -1.0f;
        const float voicingThresh = 0.72f - 0.34f * tracking01;
        if (bestR < voicingThresh || bestLag <= minLag || bestLag >= maxLag) {
            voiced_ = false;
            confidence_ = bestR;
            return;
        }

        const float y1 = rBuf_[static_cast<std::size_t>(bestLag - 1)];
        const float y2 = rBuf_[static_cast<std::size_t>(bestLag)];
        const float y3 = rBuf_[static_cast<std::size_t>(bestLag + 1)];
        const float denom = 2.0f * (y1 - 2.0f * y2 + y3);
        const float delta = (std::fabs(denom) > 1.0e-7f)
                                ? std::clamp((y1 - y3) / denom, -0.5f, 0.5f)
                                : 0.0f;
        const float refinedLag = static_cast<float>(bestLag) + delta;
        f0Hz_ = std::clamp(effFs_ / std::max(1.0f, refinedLag), 65.0f, 760.0f);
        voiced_ = true;
        confidence_ = bestR;
    }

    float fs_ = 48000.0f;
    int decim_ = 2;
    float effFs_ = 24000.0f;
    float lpfCoef_ = 0.18f;
    std::array<float, kBufSize> ring_{};
    std::array<float, kBufSize> rBuf_{};
    int writePos_ = 0;
    int decimCount_ = 0;
    int hopCount_ = 0;
    float lpState_ = 0.0f;
    float f0Hz_ = 0.0f;
    bool voiced_ = false;
    float confidence_ = 0.0f;
};

class KeroPitchShifter {
public:
    static constexpr int kRingSize = 8192;
    static constexpr int kRingMask = kRingSize - 1;
    static constexpr float kPi = 3.14159265358979323846f;

    void prepare(float sampleRate) noexcept {
        fs_ = std::clamp(sampleRate, 8000.0f, 384000.0f);
        hpCoef_ = std::exp(-2.0f * kPi * 80.0f / fs_);
        speedStepCoef_ = 1.0f - std::exp(-1.0f / (0.003f * fs_));
        reset();
    }

    void reset() noexcept {
        ring_.fill(0.0f);
        writePos_ = 0;
        hpX_ = hpY_ = 0.0f;
        readDelay_ = 256.0f;
        prevDelay_ = 256.0f;
        xfadePos_ = 0;
        xfadeLen_ = 0;
        currentTargetMidi_ = 60.0f;
        hasTarget_ = false;
        lastDetectedMidi_ = 60.0f;
        lastF0_ = 220.0f;
        speedSmooth_ = 1.0f;
    }

    float processSample(float dryIn, float detectedF0, bool trackerVoiced, float fricative,
                        float targetMidi, float retuneMs, float formantAlpha, float formantSt,
                        float spliceBite01, float consonantProtect, float& outActivePitchMidi) noexcept {
        const float clean = dryIn - hpX_ + hpCoef_ * hpY_;
        hpX_ = dryIn;
        hpY_ = clean;
        ring_[static_cast<std::size_t>(writePos_)] = clean;
        writePos_ = (writePos_ + 1) & kRingMask;

        updatePitchState(detectedF0, trackerVoiced, targetMidi, retuneMs);
        const float speed = computeResampleSpeed(
            trackerVoiced, fricative, retuneMs, formantAlpha, formantSt, consonantProtect);

        const float period = std::clamp(fs_ / std::max(lastF0_, 65.0f), 16.0f,
                                        static_cast<float>(kRingSize / 3));
        const float minDelay = std::max(24.0f, 0.55f * period);
        const float maxDelay = minDelay + 1.45f * period;

        readDelay_ += (1.0f - speed);
        if (xfadePos_ < xfadeLen_) prevDelay_ += (1.0f - speed);

        if (readDelay_ < minDelay || readDelay_ > maxDelay) {
            triggerSpliceJump(minDelay, maxDelay, period, spliceBite01);
        }

        float y = readHermite(readDelay_);
        if (xfadePos_ < xfadeLen_) {
            const float t = static_cast<float>(xfadePos_ + 1) / static_cast<float>(xfadeLen_);
            const float w = 0.5f - 0.5f * std::cos(kPi * t);
            const float yPrev = readHermite(prevDelay_);
            y = (1.0f - w) * yPrev + w * y;
            ++xfadePos_;
        }

        outActivePitchMidi = currentTargetMidi_;
        return std::isfinite(y) ? y : 0.0f;
    }

private:
    void updatePitchState(float detectedF0, bool trackerVoiced, float targetMidi, float retuneMs) noexcept {
        if (!trackerVoiced || detectedF0 <= 50.0f) return;
        lastF0_ = std::clamp(detectedF0, 65.0f, 760.0f);
        lastDetectedMidi_ = 69.0f + 12.0f * std::log2(lastF0_ / 440.0f);
        if (!hasTarget_ || retuneMs <= 0.05f) {
            currentTargetMidi_ = targetMidi;
            hasTarget_ = true;
            return;
        }
        const float c = 1.0f - std::exp(-1.0f / (0.001f * retuneMs * fs_));
        currentTargetMidi_ += c * (targetMidi - currentTargetMidi_);
    }

    float computeResampleSpeed(bool trackerVoiced, float fricative, float retuneMs,
                               float formantAlpha, float formantSt, float consonantProtect) noexcept {
        const float ratio = std::clamp(std::exp2((currentTargetMidi_ - lastDetectedMidi_) / 12.0f), 0.25f, 4.0f);
        const float formantMul = std::exp2(std::clamp(formantSt, -12.0f, 12.0f) / 12.0f);
        float desired = std::clamp(std::pow(ratio, std::clamp(formantAlpha, 0.0f, 1.0f)) * formantMul, 0.25f, 4.0f);

        const float unvoicedBypass = (!trackerVoiced ? 1.0f : 0.0f) * std::clamp(consonantProtect * 1.4f, 0.0f, 1.0f);
        const float bypass = std::clamp(unvoicedBypass + fricative * consonantProtect, 0.0f, 1.0f);
        desired = desired * (1.0f - bypass) + 1.0f * bypass;

        if (retuneMs <= 0.05f && bypass < 0.5f) {
            speedSmooth_ = desired;
        } else {
            speedSmooth_ += speedStepCoef_ * (desired - speedSmooth_);
        }
        return speedSmooth_;
    }

    void triggerSpliceJump(float minDelay, float maxDelay, float period, float spliceBite01) noexcept {
        prevDelay_ = readDelay_;
        float wrapped = readDelay_;
        if (wrapped < minDelay) {
            const float k = std::ceil((minDelay - wrapped) / period);
            wrapped += k * period;
        } else if (wrapped > maxDelay) {
            const float k = std::ceil((wrapped - maxDelay) / period);
            wrapped -= k * period;
        }
        readDelay_ = std::clamp(wrapped, 8.0f, static_cast<float>(kRingSize - 8));
        const float frac = 0.34f - 0.22f * std::clamp(spliceBite01, 0.0f, 1.0f);
        xfadeLen_ = std::clamp(static_cast<int>(std::round(period * frac)), 4,
                                static_cast<int>(std::max(4.0f, period * 0.45f)));
        xfadePos_ = 0;
    }

    float readHermite(float delaySamples) const noexcept {
        const float clamped = std::clamp(delaySamples, 2.0f, static_cast<float>(kRingSize - 4));
        const int idx0 = static_cast<int>(clamped);
        const float mu = clamped - static_cast<float>(idx0);

        const auto at = [&](int d) noexcept {
            const int pos = (writePos_ - 1 - d) & kRingMask;
            return ring_[static_cast<std::size_t>(pos)];
        };

        // Note: delay index increases backwards in time, so invert neighborhood step.
        const float y0 = at(idx0 - 1);
        const float y1 = at(idx0);
        const float y2 = at(idx0 + 1);
        const float y3 = at(idx0 + 2);

        const float a0 = -0.5f * y0 + 1.5f * y1 - 1.5f * y2 + 0.5f * y3;
        const float a1 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
        const float a2 = -0.5f * y0 + 0.5f * y2;
        const float a3 = y1;
        return ((a0 * mu + a1) * mu + a2) * mu + a3;
    }

    float fs_ = 48000.0f;
    float hpCoef_ = 0.989f;
    float speedStepCoef_ = 0.007f;
    std::array<float, kRingSize> ring_{};
    int writePos_ = 0;
    float hpX_ = 0.0f, hpY_ = 0.0f;
    float readDelay_ = 256.0f;
    float prevDelay_ = 256.0f;
    int xfadePos_ = 0;
    int xfadeLen_ = 0;
    float currentTargetMidi_ = 60.0f;
    bool hasTarget_ = false;
    float lastDetectedMidi_ = 60.0f;
    float lastF0_ = 220.0f;
    float speedSmooth_ = 1.0f;
};

}  // namespace robovox
