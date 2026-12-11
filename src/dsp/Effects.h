// ROBOVOX-64 — post effects: consonant HPF, 12-bit DAC crusher, short BBD-style chorus.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>

#include "CytomicSVF.h"

namespace robovox {

class OnePole {
public:
    void setTime(float seconds, float sampleRate) noexcept {
        coef_ = seconds <= 0.0f ? 0.0f : std::exp(-1.0f / (seconds * sampleRate));
    }
    void snap(float v) noexcept { y_ = v; }
    float tick(float target) noexcept {
        y_ = target + coef_ * (y_ - target);
        return y_;
    }
    float value() const noexcept { return y_; }

private:
    float coef_ = 0.0f;
    float y_ = 0.0f;
};

// Fixed integer delay; the length is set in prepare() and never changes while processing.
class DelayLine {
public:
    static constexpr int kSize = 16384;  // > 13568 = largest engine latency (384 kHz)

    void setDelay(int samples) noexcept { delay_ = std::clamp(samples, 0, kSize - 1); }
    int delay() const noexcept { return delay_; }
    void reset() noexcept {
        line_.fill(0.0f);
        write_ = 0;
    }
    float process(float x) noexcept {
        line_[static_cast<std::size_t>(write_)] = x;
        const float y = line_[static_cast<std::size_t>((write_ - delay_) & (kSize - 1))];
        write_ = (write_ + 1) & (kSize - 1);
        return y;
    }

private:
    std::array<float, kSize> line_{};
    int write_ = 0;
    int delay_ = 0;
};

// 2 cascaded 2-pole TPT highpasses at 2.5 kHz (24 dB/oct) plus 6.8 kHz
// band-limiting lowpass to focus sibilant intelligibility without mic hiss.
class ConsonantFilter {
public:
    void prepare(float sampleRate) noexcept {
        a_.setCoefficients(2500.0f, 0.7071f, sampleRate);
        b_.setCoefficients(2500.0f, 0.7071f, sampleRate);
        lp_.setCoefficients(std::min(6800.0f, 0.42f * sampleRate), 0.7071f, sampleRate);
        reset();
    }
    float tick(float x) noexcept { return lp_.lowpass(b_.highpass(a_.highpass(x))); }
    void reset() noexcept {
        a_.reset();
        b_.reset();
        lp_.reset();
    }
    void flush() noexcept {
        a_.flush();
        b_.flush();
        lp_.flush();
    }

private:
    CytomicSVF a_, b_, lp_;
};

// Bits = 16 - 8*crush (12-bit at the default 0.5) + sample-and-hold toward 24 kHz in Modern mode.
// In Retro mode: asymmetric VCA saturation + 10.5-12 bit / 19-28 kHz vintage DAC quantization (Markdown §4).
class BitCrusher {
public:
    void prepare(float sampleRate) noexcept {
        fs_ = std::max(8000.0f, sampleRate);
        ureiAtkCoef_ = std::exp(-1.0f / (0.0005f * fs_));  // UREI 1176LN fast JFET attack (0.5 ms)
        ureiRelCoef_ = std::exp(-1.0f / (0.0650f * fs_));  // UREI 1176LN release (65 ms)
        reset();
        updateSettings();
    }
    void reset() noexcept {
        phase_ = 1.0f;
        held_ = 0.0f;
        ureiEnv_ = 0.0f;
        reconLp_.reset();
    }
    void flush() noexcept {
        reconLp_.flush();
        ureiEnv_ = flushDenormal(ureiEnv_);
    }
    void setRetro(bool retro) noexcept {
        retro_ = retro;
        updateSettings();
    }
    void setDrySpeechChip(bool chip) noexcept {
        drySpeechChip_ = chip;
        chipMorph_ = chip ? 1.0f : 0.0f;
        updateSettings();
    }
    void setChipMorph(float morph) noexcept {
        const float clamped = std::clamp(morph, 0.0f, 1.0f);
        if (std::fabs(clamped - chipMorph_) > 1.0e-3f) {
            chipMorph_ = clamped;
            updateSettings();
        } else {
            chipMorph_ = clamped;
        }
    }
    void setChipGrit(float grit) noexcept {
        const float clamped = std::clamp(grit, 0.0f, 1.0f);
        if (std::fabs(clamped - chipGrit_) > 1.0e-3f) {
            chipGrit_ = clamped;
            updateSettings();
        } else {
            chipGrit_ = clamped;
        }
    }
    void setChipSub(float sub) noexcept {
        const float clamped = std::clamp(sub, 0.0f, 1.0f);
        if (std::fabs(clamped - chipSub_) > 1.0e-3f) {
            chipSub_ = clamped;
            updateSettings();
        } else {
            chipSub_ = clamped;
        }
    }
    void setDigitalLove(float dl) noexcept { dlMorph_ = std::clamp(dl, 0.0f, 1.0f); }
    void setTalkboxMorph(float morph) noexcept { tbMorph_ = std::clamp(morph, 0.0f, 1.0f); }
    float talkboxMorph() const noexcept { return tbMorph_; }
    void setKorgMorph(float korg) noexcept { korgMorph_ = std::clamp(korg, 0.0f, 1.0f); }
    float korgMorph() const noexcept { return korgMorph_; }
    void setTalkerMorph(float talker) noexcept { talkerMorph_ = std::clamp(talker, 0.0f, 1.0f); }
    float talkerMorph() const noexcept { return talkerMorph_; }
    void setVocalistMorph(float vocalist) noexcept { vocalistMorph_ = std::clamp(vocalist, 0.0f, 1.0f); }
    float vocalistMorph() const noexcept { return vocalistMorph_; }
    void setAmount(float crush) noexcept {
        amount_ = std::clamp(crush, 0.0f, 1.0f);
        updateSettings();
    }

    float tick(float x) noexcept {
        if (amount_ <= 0.0f) return x;
        return retro_ ? tickRetro(x) : tickModern(x);
    }

private:
    float advanceHold(float in, float rawBlend) noexcept {
        phase_ += ratio_;
        if (phase_ >= 1.0f) {
            phase_ -= std::floor(phase_);
            held_ = std::round(in / step_) * step_;
        }
        const float filtered = reconLp_.lowpass(held_);
        return (ratio_ < 0.94f) ? ((1.0f - rawBlend) * filtered + rawBlend * held_) : held_;
    }

    float tickModern(float x) noexcept {
        const float dacOut = advanceHold(x, 0.12f);
        const float drive = 1.0f + 0.72f * amount_;
        const float driven = x * drive + 0.05f * x * std::fabs(x);
        const float studioClean = (driven / (1.0f + 0.24f * std::fabs(driven))) / (1.0f + 0.16f * amount_);
        const float dacWeight = std::clamp((amount_ - 0.22f) / 0.55f, 0.0f, 0.65f);
        const float baseModern = (1.0f - dacWeight) * studioClean + dacWeight * dacOut;

        if (tbMorph_ > 0.0001f) {
            // Dynamic 1-state JFET envelope follower modeling UREI 1176LN (0.5 ms attack / 65 ms release):
            // lets consonant mouth bursts punch before clamping vowel sustain.
            const float absX = std::fabs(x);
            const float envCoef = (absX > ureiEnv_) ? ureiAtkCoef_ : ureiRelCoef_;
            ureiEnv_ = absX + envCoef * (ureiEnv_ - absX);
            const float thresh = 0.14f - 0.06f * amount_;
            const float over = std::max(0.0f, ureiEnv_ - thresh);
            const float gr = 1.0f / (1.0f + (3.2f + 2.5f * amount_) * over);
            const float tbDrive = (1.18f + 0.85f * amount_) * gr;
            const float tbDriven = x * tbDrive + 0.08f * x * absX;
            const float urei = (tbDriven / (1.0f + 0.28f * std::fabs(tbDriven))) / (1.0f + 0.10f * amount_);
            return (1.0f - tbMorph_) * baseModern + tbMorph_ * urei;
        }
        const float analogMorph = std::max({dlMorph_, korgMorph_, talkerMorph_, vocalistMorph_});
        if (analogMorph <= 0.0001f) return baseModern;

        const float tapeDrive = 1.0f + 0.80f * amount_;
        const float tapeDriven = x * tapeDrive + 0.06f * x * std::fabs(x);
        const float tape = (tapeDriven / (1.0f + 0.26f * std::fabs(tapeDriven))) / (1.0f + 0.14f * amount_);
        return (1.0f - analogMorph) * baseModern + analogMorph * tape;
    }

    float tickRetro(float x) noexcept {
        const float effGrit = 1.0f - chipMorph_ * (1.0f - chipGrit_);
        float sat = 0.0f;
        if (effGrit >= 0.9999f) {
            const float drive = (1.20f + 0.12f * chipMorph_) + amount_ * 1.45f;
            const float driven = x * drive + 0.10f * x * std::fabs(x);
            sat = (driven / (1.0f + 0.42f * std::fabs(driven))) / (1.0f + 0.30f * amount_);
        } else {
            const float drive = 1.0f + effGrit * ((0.22f + 0.12f * chipMorph_) + amount_ * 1.45f);
            const float driven = x * drive + (0.10f * effGrit) * x * std::fabs(x);
            sat = (driven / (1.0f + (0.05f + 0.37f * effGrit) * std::fabs(driven))) /
                  (1.0f + 0.30f * effGrit * amount_);
        }
        const float rawBlend = 0.12f + 0.16f * effGrit;
        return advanceHold(sat, rawBlend);
    }

    void configureHold(float bits, float holdRate) noexcept {
        step_ = std::exp2(1.0f - bits);
        ratio_ = std::clamp(holdRate / fs_, 0.001f, 1.0f);
        const float fcRecon = std::clamp(0.43f * holdRate, 3200.0f, 0.45f * fs_);
        reconLp_.setCoefficients(fcRecon, 0.7071f, fs_);
    }

    void updateSettings() noexcept {
        if (!retro_) {
            const float bits = 16.0f - 8.0f * amount_;
            const float holdRate = fs_ + (std::min(fs_, 24000.0f) - fs_) * amount_;
            configureHold(bits, std::max(holdRate, 4000.0f));
            return;
        }
        const float m = chipMorph_;
        const float effGrit = 1.0f - m * (1.0f - chipGrit_);
        if (effGrit >= 0.9999f) {
            const float bits = (12.2f - 0.7f * m) - (2.3f + 0.1f * m) * amount_;
            const float minClock = 19500.0f - 6000.0f * m;
            const float maxClock = 28500.0f - 5500.0f * m;
            const float holdRate = std::min(fs_, maxClock - (maxClock - minClock) * amount_);
            configureHold(bits, holdRate);
            return;
        }
        if (chipSub_ <= 0.0001f) {
            const float bits = (14.0f - 2.0f * effGrit - 0.8f * m * effGrit) -
                               (1.5f + (1.0f + 0.1f * m) * effGrit) * amount_;
            const float minClock = 24000.0f - 5000.0f * effGrit - 7000.0f * m * effGrit;
            const float maxClock = 32000.0f - 4000.0f * effGrit - 5746.0f * m * effGrit;
            const float holdRate = std::min(fs_, maxClock - (maxClock - minClock) * amount_);
            configureHold(bits, holdRate);
            return;
        }
        const float s = chipSub_ * m * (1.0f - effGrit);
        const float bits = (14.0f - 1.35f * s - 2.0f * effGrit - 0.8f * m * effGrit) -
                           (1.5f + 0.45f * s + (1.0f + 0.1f * m) * effGrit) * amount_;
        const float minClock = 24000.0f - 5600.0f * s - 5000.0f * effGrit - 7000.0f * m * effGrit;
        const float maxClock = 32000.0f - 9000.0f * s - 4000.0f * effGrit - 5746.0f * m * effGrit;
        const float holdRate = std::min(fs_, maxClock - (maxClock - minClock) * amount_);
        configureHold(bits, holdRate);
    }

    float fs_ = 48000.0f;
    float amount_ = 0.5f;
    bool retro_ = false;
    bool drySpeechChip_ = false;
    float chipMorph_ = 0.0f;
    float chipGrit_ = 1.0f;
    float chipSub_ = 0.0f;
    float dlMorph_ = 0.0f;
    float tbMorph_ = 0.0f;
    float korgMorph_ = 0.0f;
    float talkerMorph_ = 0.0f;
    float vocalistMorph_ = 0.0f;
    float ureiAtkCoef_ = 0.96f;
    float ureiRelCoef_ = 0.999f;
    float ureiEnv_ = 0.0f;
    float step_ = 1.0f / 2048.0f;
    float ratio_ = 1.0f;
    float phase_ = 1.0f;
    float held_ = 0.0f;
    CytomicSVF reconLp_{};
};

class StereoChorus {
public:
    static constexpr int kSize = 16384;  // >= 50 ms at 192 kHz

    void prepare(float sampleRate) noexcept {
        fs_ = std::max(8000.0f, sampleRate);
        const float vpCut = std::min(9800.0f, 0.44f * fs_);
        const float korgCut = std::min(6800.0f, 0.42f * fs_);
        lpL_.setCoefficients(vpCut, 0.7071f, fs_);
        lpR_.setCoefficients(vpCut, 0.7071f, fs_);
        lpKorgL_.setCoefficients(korgCut, 0.7071f, fs_);
        lpKorgR_.setCoefficients(korgCut, 0.7071f, fs_);
        const float gL = std::tan(kPi * 520.0f / fs_);
        const float gR = std::tan(kPi * 1450.0f / fs_);
        apCoefL_ = (1.0f - gL) / (1.0f + gL);
        apCoefR_ = (1.0f - gR) / (1.0f + gR);
        reset();
    }
    void reset() noexcept {
        line_.fill(0.0f);
        write_ = 0;
        lfoVpSlowPhase_ = 0.0f;
        lfoVpFastPhase_ = 0.25f;
        lfoKorgSlowPhase_ = 0.0f;
        lfoKorgFastPhase_ = 0.25f;
        apStateL_ = 0.0f;
        apStateR_ = 0.0f;
        lpL_.reset();
        lpR_.reset();
        lpKorgL_.reset();
        lpKorgR_.reset();
    }
    void setAmount(float chorus) noexcept { amount_ = std::clamp(chorus, 0.0f, 1.0f); }
    void setKorgMorph(float korg) noexcept { korgMorph_ = std::clamp(korg, 0.0f, 1.0f); }

    void tick(float x, float& outL, float& outR) noexcept {
        line_[static_cast<std::size_t>(write_)] = x;
        write_ = (write_ + 1) & (kSize - 1);

        lfoVpSlowPhase_ += 0.52f / fs_;
        lfoVpSlowPhase_ -= lfoVpSlowPhase_ >= 1.0f ? 1.0f : 0.0f;
        lfoVpFastPhase_ += 5.70f / fs_;
        lfoVpFastPhase_ -= lfoVpFastPhase_ >= 1.0f ? 1.0f : 0.0f;

        lfoKorgSlowPhase_ += 0.42f / fs_;
        lfoKorgSlowPhase_ -= lfoKorgSlowPhase_ >= 1.0f ? 1.0f : 0.0f;
        lfoKorgFastPhase_ += 5.40f / fs_;
        lfoKorgFastPhase_ -= lfoKorgFastPhase_ >= 1.0f ? 1.0f : 0.0f;

        if (amount_ <= 0.0f) {
            outL = x;
            outR = x;
            return;
        }

        const float ensMix = std::clamp((amount_ - 0.30f) / 0.35f, 0.0f, 1.0f);
        float wetL = 0.0f;
        float wetR = 0.0f;

        if (korgMorph_ < 0.999f) {
            // Roland VP-330 MkII Ensemble: MN3004 (512-stage) + MN3009 (256-stage, 2:1 delay ratio)
            // + quadrature triangle LFOs (0.52 Hz slow / 5.7 Hz fast) + 9.8 kHz 2nd-order LPF.
            auto tri = [](float p) noexcept {
                const float w = p - std::floor(p);
                return 1.0f - 4.0f * std::fabs(w - 0.5f);
            };
            const float slow512 = 0.00095f * amount_ * fs_;
            const float fast512 = 0.00022f * ensMix * amount_ * fs_;
            const float slow256 = 0.5f * slow512;
            const float fast256 = 0.5f * fast512;

            const float modL512 = slow512 * tri(lfoVpSlowPhase_) + fast512 * tri(lfoVpFastPhase_);
            const float modR512 = slow512 * tri(lfoVpSlowPhase_ + 0.25f) + fast512 * tri(lfoVpFastPhase_ + 0.25f);
            const float modL256 = slow256 * tri(lfoVpSlowPhase_ + 0.50f) + fast256 * tri(lfoVpFastPhase_ + 0.50f);
            const float modR256 = slow256 * tri(lfoVpSlowPhase_ + 0.75f) + fast256 * tri(lfoVpFastPhase_ + 0.75f);

            const float tap512L = read(0.0104f * fs_ + modL512);
            const float tap512R = read(0.0104f * fs_ + modR512);
            const float tap256L = read(0.0052f * fs_ + modL256);
            const float tap256R = read(0.0052f * fs_ + modR256);

            const float vpRawL = (0.58f + 0.06f * ensMix) * tap512L + (0.42f - 0.04f * ensMix) * tap256L;
            const float vpRawR = (0.58f + 0.06f * ensMix) * tap512R + (0.42f - 0.04f * ensMix) * tap256R;
            wetL = lpL_.lowpass(vpRawL);
            wetR = lpR_.lowpass(vpRawR);
        }

        if (korgMorph_ > 0.001f) {
            // KORG PS-3100 KLM-61/76 Ensemble: MN3004 x 3 parallel 120-degree 3-phase LFO + Sansui QS-1 swirl.
            constexpr float kPhi120 = 2.0943951f;
            constexpr float kPhi240 = 4.1887902f;
            const float angleSlow = 2.0f * kPi * lfoKorgSlowPhase_;
            const float angleFast = 2.0f * kPi * lfoKorgFastPhase_;
            const float slowDepth = 0.00105f * amount_ * fs_;
            const float fastDepth = 0.00024f * ensMix * amount_ * fs_;

            const float mod0 = slowDepth * std::sin(angleSlow) + fastDepth * std::sin(angleFast);
            const float mod1 = slowDepth * std::sin(angleSlow + kPhi120) + fastDepth * std::sin(angleFast + kPhi120);
            const float mod2 = slowDepth * std::sin(angleSlow + kPhi240) + fastDepth * std::sin(angleFast + kPhi240);

            const float tap0 = read(0.0118f * fs_ + mod0);
            const float tap1 = read(0.0156f * fs_ + mod1);
            const float tap2 = read(0.0202f * fs_ + mod2);

            float korgRawL = 0.72f * tap0 + 0.34f * tap1;
            float korgRawR = 0.72f * tap2 + 0.34f * tap1;
            if (ensMix > 0.001f) {
                const float ensL = 0.64f * tap0 + 0.38f * tap2 - 0.18f * tap1;
                const float ensR = 0.64f * tap2 + 0.38f * tap1 - 0.18f * tap0;
                korgRawL = (1.0f - ensMix) * korgRawL + ensMix * ensL;
                korgRawR = (1.0f - ensMix) * korgRawR + ensMix * ensR;
            }
            float korgWetL = lpKorgL_.lowpass(korgRawL);
            float korgWetR = lpKorgR_.lowpass(korgRawR);
            const float yL = apCoefL_ * korgWetL + apStateL_;
            apStateL_ = korgWetL - apCoefL_ * yL;
            const float yR = apCoefR_ * korgWetR + apStateR_;
            apStateR_ = korgWetR - apCoefR_ * yR;
            korgWetL = 0.35f * korgWetL + 0.65f * yL;
            korgWetR = 0.35f * korgWetR - 0.65f * yR;

            wetL = (1.0f - korgMorph_) * wetL + korgMorph_ * korgWetL;
            wetR = (1.0f - korgMorph_) * wetR + korgMorph_ * korgWetR;
        }

        const float dryGain = 1.0f - 0.34f * amount_;
        const float wetGain = 0.78f * amount_;
        outL = x * dryGain + wetL * wetGain;
        outR = x * dryGain + wetR * wetGain;
    }

    void flush() noexcept {
        lpL_.flush();
        lpR_.flush();
        lpKorgL_.flush();
        lpKorgR_.flush();
        apStateL_ = flushDenormal(apStateL_);
        apStateR_ = flushDenormal(apStateR_);
    }

private:
    float read(float delaySamples) const noexcept {
        float pos = static_cast<float>(write_ - 1) - delaySamples;
        while (pos < 0.0f) pos += static_cast<float>(kSize);
        const int i1 = static_cast<int>(pos);
        const float t = pos - static_cast<float>(i1);
        const float y0 = sample(i1 - 1), y1 = sample(i1), y2 = sample(i1 + 1), y3 = sample(i1 + 2);
        const float c1 = 0.5f * (y2 - y0);
        const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
        const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * t + c2) * t + c1) * t + y1;
    }
    float sample(int i) const noexcept { return line_[static_cast<std::size_t>(i & (kSize - 1))]; }

    float fs_ = 48000.0f;
    float amount_ = 0.3f;
    float korgMorph_ = 0.0f;
    float apCoefL_ = 0.0f, apCoefR_ = 0.0f;
    float apStateL_ = 0.0f, apStateR_ = 0.0f;
    std::array<float, kSize> line_{};
    int write_ = 0;
    float lfoVpSlowPhase_ = 0.0f;
    float lfoVpFastPhase_ = 0.25f;
    float lfoKorgSlowPhase_ = 0.0f;
    float lfoKorgFastPhase_ = 0.25f;
    CytomicSVF lpL_, lpR_, lpKorgL_, lpKorgR_;
};

}  // namespace robovox
