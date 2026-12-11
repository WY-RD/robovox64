// ROBOVOX-64 v3.0 — SR-Adaptive 16-Band Residual Spectral Match EQ (+-4.5 dB cap).
// Pure C++20 header-only, zero heap allocation, hard-bypasses with 0-ULP invariance when all gains == 0.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

#include "../CytomicSVF.h"

namespace robovox {

class ResidualMatchFilter16 {
public:
    static constexpr int kBands = 16;
    static constexpr float kMaxGainDb = 4.5f;
    static constexpr float kBandQ = 2.15f;

    static float bandCenter(int k) noexcept {
        return 112.0f * std::pow(7600.0f / 112.0f, static_cast<float>(k) / static_cast<float>(kBands - 1));
    }

    void prepare(float sampleRate) noexcept {
        fs_ = std::clamp(sampleRate, 8000.0f, 384000.0f);
        updateAllBands();
        reset();
    }

    void reset() noexcept {
        for (int k = 0; k < kBands; ++k) {
            left_[static_cast<std::size_t>(k)].reset();
            right_[static_cast<std::size_t>(k)].reset();
        }
    }

    void flush() noexcept {
        for (int k = 0; k < kBands; ++k) {
            left_[static_cast<std::size_t>(k)].flush();
            right_[static_cast<std::size_t>(k)].flush();
        }
    }

    void setGainsDb(const std::array<float, kBands>& gainsDb) noexcept {
        bool anyActive = false;
        for (int k = 0; k < kBands; ++k) {
            const float clamped = std::clamp(gainsDb[static_cast<std::size_t>(k)], -kMaxGainDb, kMaxGainDb);
            gainsDb_[static_cast<std::size_t>(k)] = std::isfinite(clamped) ? clamped : 0.0f;
            anyActive = anyActive || (std::fabs(gainsDb_[static_cast<std::size_t>(k)]) > 1.0e-4f);
        }
        active_ = anyActive;
        updateAllBands();
    }

    const std::array<float, kBands>& gainsDb() const noexcept { return gainsDb_; }
    bool isActive() const noexcept { return active_; }

    void tickStereo(float& l, float& r) noexcept {
        if (!active_) return;
        for (int k = 0; k < kBands; ++k) {
            const auto idx = static_cast<std::size_t>(k);
            if (!bandActive_[idx]) continue;
            l = left_[idx].tick(l);
            r = right_[idx].tick(r);
        }
    }

private:
    struct TptBell {
        float a1 = 1.0f, a2 = 0.0f, a3 = 0.0f, k = 1.0f, m1 = 0.0f;
        float ic1 = 0.0f, ic2 = 0.0f;

        void setCoefficients(float fc, float q, float gainDb, float fs) noexcept {
            const float maxFc = 0.45f * fs;
            const float safeFc = std::clamp(fc, std::min(20.0f, maxFc), maxFc);
            const float A = std::pow(10.0f, gainDb / 40.0f);
            const float g = std::tan(kPi * safeFc / fs);
            k = 1.0f / std::max(0.1f, q * A);
            a1 = 1.0f / (1.0f + g * (g + k));
            a2 = g * a1;
            a3 = g * a2;
            m1 = k * (A * A - 1.0f);
        }

        float tick(float x) noexcept {
            const float v3 = x - ic2;
            const float v1 = a1 * ic1 + a2 * v3;
            const float v2 = ic2 + a2 * ic1 + a3 * v3;
            ic1 = 2.0f * v1 - ic1;
            ic2 = 2.0f * v2 - ic2;
            return x + m1 * v1;
        }

        void reset() noexcept { ic1 = ic2 = 0.0f; }
        void flush() noexcept {
            ic1 = flushDenormal(ic1);
            ic2 = flushDenormal(ic2);
        }
    };

    void updateAllBands() noexcept {
        for (int k = 0; k < kBands; ++k) {
            const auto idx = static_cast<std::size_t>(k);
            const float gDb = gainsDb_[idx];
            bandActive_[idx] = std::fabs(gDb) > 1.0e-4f;
            if (!bandActive_[idx]) continue;
            const float fc = bandCenter(k);
            left_[idx].setCoefficients(fc, kBandQ, gDb, fs_);
            right_[idx].setCoefficients(fc, kBandQ, gDb, fs_);
        }
    }

    float fs_ = 48000.0f;
    bool active_ = false;
    std::array<float, kBands> gainsDb_{};
    std::array<bool, kBands> bandActive_{};
    std::array<TptBell, kBands> left_{};
    std::array<TptBell, kBands> right_{};
};

}  // namespace robovox
