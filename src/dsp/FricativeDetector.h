// ROBOVOX-64 — fast fricative detector on the full-rate input (5 ms frames).
// Decides only "noise-like consonant present"; pitch validity is the YIN detector's job.
#pragma once

#include <algorithm>
#include <cmath>

#include "CytomicSVF.h"

namespace robovox {

class FricativeDetector {
public:
    static constexpr float kFrameSeconds = 0.005f;
    static constexpr float kSpeechDb = -50.0f;      // same speech gate as the pitch detector (A5)
    static constexpr float kHfRatioOn = 0.095f;     // vowels measure <= 0.03, /h/ 0.15-0.25, /s/ ~0.9
    static constexpr float kZcrOnPerSecond = 2450.0f;  // vowels <= 2400 /s, /h/ 2800-4600 /s, /s/ ~9000 /s
    static constexpr int kOnFrames = 1;             // 5 ms single-frame capture for short plosives/affricates
    static constexpr int kOffFrames = 2;

    void prepare(float sampleRate) noexcept {
        fs_ = sampleRate;
        frameLength_ = std::max(1, static_cast<int>(std::lround(kFrameSeconds * sampleRate)));
        hp_.setCoefficients(2500.0f, 0.7071f, sampleRate);
        reset();
    }

    void reset() noexcept {
        hp_.reset();
        energy_ = hfEnergy_ = 0.0;
        crossings_ = count_ = onCount_ = offCount_ = 0;
        prev_ = 0.0f;
        lastHfRatio_ = 0.0f;
        active_ = false;
    }

    // Samples between a fricative onset and the moment active() reports it (kOnFrames full frames).
    int latencySamples() const noexcept { return kOnFrames * frameLength_; }

    void push(float x) noexcept {
        const float h = hp_.highpass(x);
        energy_ += static_cast<double>(x) * x;
        hfEnergy_ += static_cast<double>(h) * h;
        crossings_ += ((x >= 0.0f) != (prev_ >= 0.0f)) ? 1 : 0;
        prev_ = x;
        if (++count_ < frameLength_) return;
        decide();
    }

    bool active() const noexcept { return active_; }
    float lastHfRatio() const noexcept { return lastHfRatio_; }

private:
    void decide() noexcept {
        const double meanSq = energy_ / frameLength_;
        const bool speech = 10.0 * std::log10(meanSq + 1.0e-20) > kSpeechDb;
        const double hfRatio = energy_ > 1.0e-20 ? hfEnergy_ / energy_ : 0.0;
        lastHfRatio_ = speech ? static_cast<float>(std::clamp(hfRatio, 0.0, 1.0)) : 0.0f;
        const float zcrRate = static_cast<float>(crossings_) * fs_ / static_cast<float>(frameLength_);
        const bool raw = speech && hfRatio > kHfRatioOn && zcrRate > kZcrOnPerSecond;
        onCount_ = raw ? onCount_ + 1 : 0;
        offCount_ = raw ? 0 : offCount_ + 1;
        if (onCount_ >= kOnFrames) active_ = true;
        if (offCount_ >= kOffFrames) active_ = false;
        hp_.flush();
        energy_ = hfEnergy_ = 0.0;
        crossings_ = count_ = 0;
    }

    float fs_ = 48000.0f;
    int frameLength_ = 240;
    CytomicSVF hp_;
    double energy_ = 0.0, hfEnergy_ = 0.0;
    int crossings_ = 0, count_ = 0, onCount_ = 0, offCount_ = 0;
    float prev_ = 0.0f;
    float lastHfRatio_ = 0.0f;
    bool active_ = false;
};

}  // namespace robovox
