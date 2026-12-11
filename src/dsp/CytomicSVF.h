// ROBOVOX-64 — TPT state variable filter (Zavalishin / Cytomic form).
// Pure C++20, no allocation, safe under per-sample coefficient modulation.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

#if defined(__SSE__) || defined(__x86_64__)
#include <immintrin.h>
#endif

namespace robovox {

inline constexpr float kPi = 3.14159265358979323846f;

inline float midiToHz(float note) noexcept {
    return 440.0f * std::exp2((note - 69.0f) / 12.0f);
}

inline float flushDenormal(float v) noexcept {
    return std::fabs(v) < 1.0e-15f ? 0.0f : v;
}

// Enables flush-to-zero for the current thread while in scope.
class ScopedNoDenormals {
public:
    ScopedNoDenormals() noexcept {
#if defined(__aarch64__)
        asm volatile("mrs %0, fpcr" : "=r"(saved_));
        const std::uint64_t ftz = saved_ | (1ull << 24);
        asm volatile("msr fpcr, %0" : : "r"(ftz));
#elif defined(__SSE__) || defined(__x86_64__)
        saved_ = _mm_getcsr();
        _mm_setcsr(static_cast<unsigned>(saved_) | 0x8040u);
#endif
    }
    ~ScopedNoDenormals() {
#if defined(__aarch64__)
        asm volatile("msr fpcr, %0" : : "r"(saved_));
#elif defined(__SSE__) || defined(__x86_64__)
        _mm_setcsr(static_cast<unsigned>(saved_));
#endif
    }
    ScopedNoDenormals(const ScopedNoDenormals&) = delete;
    ScopedNoDenormals& operator=(const ScopedNoDenormals&) = delete;

private:
    std::uint64_t saved_ = 0;
};

class CytomicSVF {
public:
    struct Out {
        float lp;
        float bp;
        float hp;
    };

    void setCoefficients(float fc, float q, float sampleRate) noexcept {
        const float maxFc = 0.45f * sampleRate;
        fc = std::clamp(fc, std::min(20.0f, maxFc), maxFc);
        q = std::max(q, 0.1f);
        g_ = std::tan(kPi * fc / sampleRate);
        k_ = 1.0f / q;
        a1_ = 1.0f / (1.0f + g_ * (g_ + k_));
        a2_ = g_ * a1_;
        a3_ = g_ * a2_;
    }

    Out tick(float x) noexcept {
        const float v3 = x - ic2_;
        const float v1 = a1_ * ic1_ + a2_ * v3;
        const float v2 = ic2_ + a2_ * ic1_ + a3_ * v3;
        ic1_ = 2.0f * v1 - ic1_;
        ic2_ = 2.0f * v2 - ic2_;
        return {v2, v1, x - k_ * v1 - v2};
    }

    // Unity-peak-gain bandpass (A3): k * y_bp.
    float bandpassNorm(float x) noexcept { return k_ * tick(x).bp; }
    float lowpass(float x) noexcept { return tick(x).lp; }
    float highpass(float x) noexcept { return tick(x).hp; }

    void reset() noexcept { ic1_ = ic2_ = 0.0f; }
    void flush() noexcept {
        ic1_ = flushDenormal(ic1_);
        ic2_ = flushDenormal(ic2_);
    }
    bool isFinite() const noexcept { return std::isfinite(ic1_) && std::isfinite(ic2_); }

private:
    float g_ = 0.0f, k_ = 1.0f, a1_ = 1.0f, a2_ = 0.0f, a3_ = 0.0f;
    float ic1_ = 0.0f, ic2_ = 0.0f;
};

// Staggered-pole 4th-order flat-top bandpass: exact unity peak gain at fc, -24 dB/oct skirts,
// and minimal inter-band passband ripple across the 16-band vocoder crossover.
class CascadedBandpass {
public:
    void setCoefficients(float fc, float q, float sampleRate) noexcept {
        const float maxFc = 0.45f * sampleRate;
        const float minFc = std::min(20.0f, maxFc);
        fc = std::clamp(fc, minFc, maxFc);
        q = std::max(q, 0.25f);
        const float delta = 0.34f / std::max(q, 1.0f);
        const float ratio = std::exp(delta);
        const float qStage = 1.32f * q;
        const float f1 = std::clamp(fc / ratio, minFc, maxFc);
        const float f2 = std::clamp(fc * ratio, minFc, maxFc);
        a_.setCoefficients(f1, qStage, sampleRate);
        b_.setCoefficients(f2, qStage, sampleRate);

        const float gc = std::tan(kPi * fc / sampleRate);
        const float g1 = std::tan(kPi * f1 / sampleRate);
        const float g2 = std::tan(kPi * f2 / sampleRate);
        const float d1 = (gc / g1) - (g1 / gc);
        const float d2 = (gc / g2) - (g2 / gc);
        const float qs2 = qStage * qStage;
        normGain_ = std::sqrt((1.0f + qs2 * d1 * d1) * (1.0f + qs2 * d2 * d2));
    }
    float tick(float x) noexcept { return normGain_ * b_.bandpassNorm(a_.bandpassNorm(x)); }
    void reset() noexcept {
        a_.reset();
        b_.reset();
    }
    void flush() noexcept {
        a_.flush();
        b_.flush();
    }

private:
    CytomicSVF a_, b_;
    float normGain_ = 1.0f;
};

using ButterworthBandpass4 = CascadedBandpass;

}  // namespace robovox
