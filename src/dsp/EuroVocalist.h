// ROBOVOX-64 — DigiTech MIDI Vocalist / IVL TD-PSOLA style real-time pitch-synchronous vocal processor.
// Pure C++20, zero heap allocation, real-time safe up to 384 kHz.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

#include "CytomicSVF.h"

namespace robovox {

class EuroVocalist {
public:
    static constexpr int kRingSize = 16384;  // ~341 ms @ 48 kHz, ~42.6 ms @ 384 kHz
    static constexpr int kRingMask = kRingSize - 1;
    static constexpr int kMaxVoices = 4;     // 4-part MIDI Vocalist chord harmony
    static constexpr int kGrainsPerVoice = 8;

    void prepare(float sampleRate) noexcept {
        fs_ = std::clamp(sampleRate, 8000.0f, 384000.0f);
        const float lpAlpha = 1.0f - std::exp(-2.0f * kPi * 320.0f / fs_);
        epochLpCoef_ = std::clamp(lpAlpha, 0.001f, 0.85f);
        f0InSmoothCoef_ = 1.0f - std::exp(-1.0f / (0.0045f * fs_));
        voicedAtkCoef_ = std::exp(-1.0f / (0.0040f * fs_));
        voicedRelCoef_ = std::exp(-1.0f / (0.0090f * fs_));
        glideFastCoef_ = std::exp(-1.0f / (0.0012f * fs_));
        glideSlowCoef_ = std::exp(-1.0f / (0.0250f * fs_));
        voiceAtkStep_ = 1.0f / (0.0025f * fs_);
        voiceRelStep_ = 1.0f / (0.0220f * fs_);
        agcAtkCoef_ = std::exp(-1.0f / (0.0020f * fs_));
        agcRelCoef_ = std::exp(-1.0f / (0.0550f * fs_));

        hp1_.setCoefficients(std::min(235.0f, 0.40f * fs_), 0.7071f, fs_);
        hp2_.setCoefficients(std::min(235.0f, 0.40f * fs_), 0.7071f, fs_);
        nasalBp_.setCoefficients(std::min(1050.0f, 0.42f * fs_), 1.15f, fs_);
        clarityBp_.setCoefficients(std::min(2250.0f, 0.42f * fs_), 1.35f, fs_);
        lpOut_.setCoefficients(std::min(6200.0f, 0.44f * fs_), 0.7071f, fs_);
        consHpf_.setCoefficients(std::min(2800.0f, 0.42f * fs_), 0.7071f, fs_);
        reset();
    }

    void reset() noexcept {
        ring_.fill(0.0f);
        writePos_ = 0;
        sampleClock_ = 0;
        lp1_ = lp2_ = 0.0f;
        f0InSmooth_ = 140.0f;
        voicedFade_ = 0.0f;
        unvoicedDelay_ = std::clamp(0.008f * fs_, 32.0f, static_cast<float>(kRingSize) * 0.25f);
        nextPred_ = 200.0;
        confirmedEpoch_ = 0.0;
        bestVal_ = -1.0e9f;
        bestIdx_ = 0.0;
        epochInit_ = false;
        agcEnv_ = 0.0f;
        shPhase_ = 1.0f;
        heldAutoTarget_ = autoTarget_;
        autoChordCount_ = 1;
        autoChordNotes_.fill(autoTarget_);

        resetVoice(autoVoice_, autoTarget_, true);
        for (auto& v : midiVoices_) {
            resetVoice(v, 58.0f, false);
        }
        hp1_.reset();
        hp2_.reset();
        nasalBp_.reset();
        clarityBp_.reset();
        lpOut_.reset();
        consHpf_.reset();
        ageCounter_ = 0;
    }

    void flush() noexcept {
        lp1_ = flushDenormal(lp1_);
        lp2_ = flushDenormal(lp2_);
        agcEnv_ = flushDenormal(agcEnv_);
        voicedFade_ = flushDenormal(voicedFade_);
        hp1_.flush();
        hp2_.flush();
        nasalBp_.flush();
        clarityBp_.flush();
        lpOut_.flush();
        consHpf_.flush();
    }

    void setManual(bool m) noexcept { manual_ = m; }

    void setAutoTarget(float midiNote, bool immediate = false) noexcept {
        autoTarget_ = midiNote;
        if (immediate || datarate_ >= 155.0f || retuneSpeedMs_ >= 0.0f) {
            heldAutoTarget_ = autoTarget_;
        }
        if (immediate) {
            autoVoice_.targetPitch = autoTarget_;
            autoVoice_.pitch = autoTarget_;
        }
    }

    void setHardTuneOptions(float retuneSpeedMs, bool formantPreserve) noexcept {
        retuneSpeedMs_ = (retuneSpeedMs >= 0.0f) ? std::clamp(retuneSpeedMs, 0.0f, 80.0f) : -1.0f;
        formantPreserve_ = formantPreserve;
        if (retuneSpeedMs_ >= 0.0f) {
            heldAutoTarget_ = autoTarget_;
        }
    }

    void setAutoChordNotes(const float* notes, int count) noexcept {
        if (notes == nullptr || count <= 1) {
            autoChordCount_ = 1;
            return;
        }
        autoChordCount_ = std::clamp(count, 1, kMaxVoices);
        for (int i = 0; i < autoChordCount_; ++i) {
            autoChordNotes_[static_cast<std::size_t>(i)] = notes[i];
        }
    }

    void setParams(float robot, float resonance, float datarate, float formantSt, float consonant) noexcept {
        robot_ = std::clamp(robot, 0.0f, 1.0f);
        resonance_ = std::clamp(resonance, 3.0f, 18.0f);
        datarate_ = std::clamp(datarate, 10.0f, 200.0f);
        formantSt_ = std::clamp(formantSt, -12.0f, 12.0f);
        consonant_ = std::clamp(consonant, 0.0f, 1.0f);
    }

    void setPitchBendSemitones(float semitones) noexcept { pitchBend_ = std::clamp(semitones, -12.0f, 12.0f); }
    void setVibratoDepth(float depth01) noexcept { vibratoDepth_ = std::clamp(depth01, 0.0f, 1.0f); }

    void noteOn(int note) noexcept {
        for (auto& v : midiVoices_) {
            if (v.active && v.midiNote == note) {
                retriggerVoice(v, note);
                return;
            }
        }
        HarmVoice& slot = allocateMidiSlot();
        resetVoice(slot, static_cast<float>(note), true);
        slot.midiNote = note;
        slot.held = true;
        slot.env = 0.0f;
        slot.age = ++ageCounter_;
    }

    void noteOff(int note) noexcept {
        for (auto& v : midiVoices_) {
            if (v.active && v.midiNote == note) v.held = false;
        }
    }

    void allNotesOff() noexcept {
        for (auto& v : midiVoices_) v.held = false;
    }

    float currentAutoPitch() const noexcept { return autoVoice_.pitch; }

    // Always runs per-sample on time-aligned vocal input so carrier transitions stay click-free.
    void pushInput(float xd, float f0Hz, bool pitchValid, float fricative) noexcept {
        const auto wi = static_cast<std::size_t>(writePos_ & kRingMask);
        ring_[wi] = xd;
        lp1_ += epochLpCoef_ * (xd - lp1_);
        lp2_ += epochLpCoef_ * (lp1_ - lp2_);

        const bool isVoiced = pitchValid && f0Hz >= 55.0f && f0Hz <= 750.0f && fricative < 0.45f;
        if (isVoiced) {
            f0InSmooth_ += f0InSmoothCoef_ * (f0Hz - f0InSmooth_);
        }
        const float targetFade = isVoiced ? 1.0f : 0.0f;
        const float fadeCoef = targetFade > voicedFade_ ? voicedAtkCoef_ : voicedRelCoef_;
        voicedFade_ = targetFade + fadeCoef * (voicedFade_ - targetFade);

        const float tIn = computeInputPeriod();
        const float targetUvd = std::clamp(1.25f * tIn, 32.0f, static_cast<float>(kRingSize) * 0.25f);
        unvoicedDelay_ += 0.002f * (targetUvd - unvoicedDelay_);

        trackEpoch(tIn);

        shPhase_ += datarate_ / fs_;
        if (shPhase_ >= 1.0f) {
            shPhase_ -= std::floor(shPhase_);
            heldAutoTarget_ = autoTarget_;
        }
        lastConsDry_ = consHpf_.highpass(readDelayed(unvoicedDelay_));

        ++writePos_;
        ++sampleClock_;
    }

    float processOutput() noexcept {
        vibPhase_ += 5.5f / fs_;
        vibPhase_ -= vibPhase_ >= 1.0f ? 1.0f : 0.0f;

        const float tIn = computeInputPeriod();
        const float glideCoef = (retuneSpeedMs_ >= 0.0f)
                                    ? (retuneSpeedMs_ <= 0.05f ? 0.0f : std::exp(-1.0f / (0.001f * retuneSpeedMs_ * fs_)))
                                    : computeGlideCoef();
        const float vibSt = 0.28f * vibratoDepth_ * std::sin(2.0f * kPi * vibPhase_);

        float synthOut = 0.0f;
        float envSum = 1.0f;
        if (!manual_) {
            if (autoChordCount_ <= 1) {
                autoVoice_.targetPitch = heldAutoTarget_ + pitchBend_ + vibSt;
                autoVoice_.pitch = autoVoice_.targetPitch + glideCoef * (autoVoice_.pitch - autoVoice_.targetPitch);
                synthOut = tickVoice(autoVoice_, tIn);
            } else {
                float acc = 0.0f;
                for (int i = 0; i < autoChordCount_; ++i) {
                    HarmVoice& hv = midiVoices_[static_cast<std::size_t>(i)];
                    hv.active = true;
                    hv.targetPitch = autoChordNotes_[static_cast<std::size_t>(i)] + pitchBend_ + vibSt;
                    hv.pitch = hv.targetPitch + glideCoef * (hv.pitch - hv.targetPitch);
                    acc += tickVoice(hv, tIn);
                }
                synthOut = acc / std::sqrt(static_cast<float>(autoChordCount_));
            }
        } else {
            envSum = 0.0f;
            float acc = 0.0f;
            for (auto& v : midiVoices_) {
                if (!v.active) continue;
                v.env = v.held ? std::min(1.0f, v.env + voiceAtkStep_) : std::max(0.0f, v.env - voiceRelStep_);
                if (!v.held && v.env <= 0.0f) {
                    v.active = false;
                    continue;
                }
                v.targetPitch = static_cast<float>(v.midiNote) + pitchBend_ + vibSt;
                v.pitch = v.targetPitch + glideCoef * (v.pitch - v.targetPitch);
                acc += v.env * tickVoice(v, tIn);
                envSum += v.env;
            }
            const float norm = 1.0f / std::sqrt(std::max(1.0f, envSum));
            synthOut = acc * norm;
        }

        const float dryAligned = readDelayed(unvoicedDelay_);
        const float consGain = 0.45f + 0.70f * consonant_;
        const float envGate = manual_ ? std::clamp(envSum, 0.0f, 1.0f) : 1.0f;
        const float raw = (voicedFade_ * synthOut + (1.0f - voicedFade_) * dryAligned * consGain) * envGate;
        return shapeEiffelVoicing(raw, envGate);
    }

private:
    struct Grain {
        bool active = false;
        double readPos = 0.0;
        float speed = 1.0f;
        float u = 0.0f;
        float du = 0.01f;
        float gain = 1.0f;
    };

    struct HarmVoice {
        bool active = false;
        bool held = false;
        int midiNote = 58;
        float pitch = 58.0f;
        float targetPitch = 58.0f;
        float env = 1.0f;
        float synthPhase = 0.0f;
        std::uint64_t age = 0;
        std::array<Grain, kGrainsPerVoice> grains{};
    };

    static void resetVoice(HarmVoice& v, float note, bool active) noexcept {
        v.active = active;
        v.held = active;
        v.midiNote = static_cast<int>(std::lround(note));
        v.pitch = v.targetPitch = note;
        v.env = active ? 1.0f : 0.0f;
        v.synthPhase = 0.0f;
        v.age = 0;
        for (auto& g : v.grains) g.active = false;
    }

    void retriggerVoice(HarmVoice& v, int note) noexcept {
        v.held = true;
        v.midiNote = note;
        v.targetPitch = static_cast<float>(note);
        v.age = ++ageCounter_;
    }

    HarmVoice& allocateMidiSlot() noexcept {
        for (auto& v : midiVoices_) {
            if (!v.active) return v;
        }
        HarmVoice* victim = &midiVoices_[0];
        for (std::size_t i = 1; i < midiVoices_.size(); ++i) {
            HarmVoice& cand = midiVoices_[i];
            const bool betterRel = !cand.held && victim->held;
            const bool olderSame = (cand.held == victim->held) && (cand.age < victim->age);
            if (betterRel || olderSame) victim = &cand;
        }
        return *victim;
    }

    float computeInputPeriod() const noexcept {
        const float maxPeriod = static_cast<float>(kRingSize) * 0.22f;
        return std::clamp(fs_ / std::max(f0InSmooth_, 65.0f), 8.0f, maxPeriod);
    }

    float computeGlideCoef() const noexcept {
        if (manual_ || robot_ >= 0.50f) return glideFastCoef_;
        const float t = std::clamp(robot_ / 0.50f, 0.0f, 1.0f);
        return glideSlowCoef_ + t * (glideFastCoef_ - glideSlowCoef_);
    }

    void trackEpoch(float tIn) noexcept {
        const double clk = static_cast<double>(sampleClock_);
        const double pd = static_cast<double>(tIn);
        if (!epochInit_ || (clk - nextPred_) > 2.5 * pd || (nextPred_ - clk) > 2.5 * pd) {
            epochInit_ = true;
            nextPred_ = clk + 0.5 * pd;
            confirmedEpoch_ = clk - 1.5 * pd;
            bestVal_ = -1.0e9f;
            bestIdx_ = nextPred_;
        }
        const double halfWin = 0.18 * pd;
        if (clk >= nextPred_ - halfWin && clk <= nextPred_ + halfWin) {
            if (lp2_ > bestVal_) {
                bestVal_ = lp2_;
                bestIdx_ = clk;
            }
        }
        if (clk >= nextPred_ + halfWin) {
            // Soft PLL pull (0.35) tracks glottal peaks smoothly without cycle-to-cycle pitch jitter.
            confirmedEpoch_ = nextPred_ + 0.35 * (bestIdx_ - nextPred_);
            nextPred_ = confirmedEpoch_ + pd;
            bestVal_ = -1.0e9f;
            bestIdx_ = nextPred_;
        }
    }

    float readDelayed(float delaySamples) const noexcept {
        const float pos = static_cast<float>(writePos_) - delaySamples;
        const int idx = static_cast<int>(std::floor(pos));
        const float frac = pos - static_cast<float>(idx);
        const float s0 = ring_[static_cast<std::size_t>(idx & kRingMask)];
        const float s1 = ring_[static_cast<std::size_t>((idx + 1) & kRingMask)];
        return s0 + frac * (s1 - s0);
    }

    float readRingCubic(double absClockPos) const noexcept {
        const double offsetBack = static_cast<double>(sampleClock_) - absClockPos;
        const double bufPos = static_cast<double>(writePos_) - offsetBack;
        const int i1 = static_cast<int>(std::floor(bufPos));
        const float t = static_cast<float>(bufPos - static_cast<double>(i1));
        const float y0 = ring_[static_cast<std::size_t>((i1 - 1) & kRingMask)];
        const float y1 = ring_[static_cast<std::size_t>(i1 & kRingMask)];
        const float y2 = ring_[static_cast<std::size_t>((i1 + 1) & kRingMask)];
        const float y3 = ring_[static_cast<std::size_t>((i1 + 2) & kRingMask)];
        const float c1 = 0.5f * (y2 - y0);
        const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
        const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * t + c2) * t + c1) * t + y1;
    }

    void spawnGrain(HarmVoice& v, float tIn, float tOut, float speed) noexcept {
        const double clk = static_cast<double>(sampleClock_);
        const double halfIn = static_cast<double>(tIn);
        double center = confirmedEpoch_;
        if (center + halfIn + 4.0 > clk) center -= static_cast<double>(tIn);
        if (center + halfIn + 4.0 > clk) center -= static_cast<double>(tIn);
        if (center - halfIn - 4.0 <= clk - static_cast<double>(kRingSize - 16) || center + halfIn + 4.0 > clk) {
            return;
        }
        std::size_t chosen = 0;
        float maxU = -1.0f;
        for (std::size_t i = 0; i < v.grains.size(); ++i) {
            if (!v.grains[i].active) {
                chosen = i;
                break;
            }
            if (v.grains[i].u > maxU) {
                maxU = v.grains[i].u;
                chosen = i;
            }
        }
        const float lenOut = std::max(16.0f, (2.0f * tIn) / speed);
        const float density = (0.5f * lenOut) / std::max(tOut, 1.0f);
        const float gain = (density >= 1.0f) ? (1.0f / density) : (1.0f / std::sqrt(std::max(density, 0.35f)));
        Grain& g = v.grains[chosen];
        g.active = true;
        g.readPos = center - halfIn;
        g.speed = speed;
        g.u = 0.0f;
        g.du = 1.0f / lenOut;
        g.gain = gain;
    }

    float tickVoice(HarmVoice& v, float tIn) noexcept {
        const float f0Out = std::clamp(midiToHz(v.pitch), 55.0f, 1200.0f);
        const float tOut = std::clamp(fs_ / f0Out, 8.0f, static_cast<float>(kRingSize) * 0.22f);
        v.synthPhase += 1.0f / tOut;
        if (v.synthPhase >= 1.0f) {
            v.synthPhase -= std::floor(v.synthPhase);
            const float ratio = f0Out / std::max(f0InSmooth_, 65.0f);
            // DigiTech/IVL time-domain partial formant coupling (ratio^0.20), or pure formant preservation when enabled
            const float formantCoupling = formantPreserve_ ? 1.0f : std::pow(ratio, 0.20f);
            const float speed = std::clamp(formantCoupling * std::exp2(formantSt_ / 12.0f), 0.55f, 1.85f);
            spawnGrain(v, tIn, tOut, speed);
        }
        float acc = 0.0f;
        for (auto& g : v.grains) {
            if (!g.active) continue;
            const float win = 0.5f - 0.5f * std::cos(2.0f * kPi * g.u);
            acc += readRingCubic(g.readPos) * win * g.gain;
            g.readPos += static_cast<double>(g.speed);
            g.u += g.du;
            if (g.u >= 1.0f) g.active = false;
        }
        return acc;
    }

    float shapeEiffelVoicing(float raw, float envGate) noexcept {
        const float hp = hp2_.highpass(hp1_.highpass(raw));
        const float resNorm = std::clamp((resonance_ - 3.0f) / 15.0f, 0.0f, 1.0f);
        const float nasal = nasalBp_.bandpassNorm(hp) * (0.85f + 1.95f * resNorm);
        const float clarity = clarityBp_.bandpassNorm(hp) * (0.28f + 0.78f * resNorm);
        const float eqVoiced = lpOut_.lowpass(hp + nasal + clarity);
        const float sibAir = (1.0f - voicedFade_) * (0.45f * consonant_) * envGate * lastConsDry_;
        const float sig = eqVoiced + sibAir;

        const float absSig = std::fabs(sig);
        const float coef = (absSig > agcEnv_) ? agcAtkCoef_ : agcRelCoef_;
        agcEnv_ = absSig + coef * (agcEnv_ - absSig);
        const float levelGain = 1.95f / (1.0f + 1.45f * agcEnv_);
        const float out = sig * levelGain;
        return out / (1.0f + 0.20f * std::fabs(out));
    }

    float fs_ = 48000.0f;
    std::array<float, kRingSize> ring_{};
    int writePos_ = 0;
    std::uint64_t sampleClock_ = 0;

    float epochLpCoef_ = 0.04f;
    float lp1_ = 0.0f, lp2_ = 0.0f;
    float f0InSmoothCoef_ = 0.005f;
    float f0InSmooth_ = 140.0f;
    float voicedAtkCoef_ = 0.99f, voicedRelCoef_ = 0.995f, voicedFade_ = 0.0f;
    float unvoicedDelay_ = 384.0f;
    float lastConsDry_ = 0.0f;

    double nextPred_ = 200.0, confirmedEpoch_ = 0.0, bestIdx_ = 0.0;
    float bestVal_ = -1.0e9f;
    bool epochInit_ = false;

    bool manual_ = false;
    float robot_ = 0.88f, resonance_ = 11.5f, datarate_ = 180.0f, formantSt_ = 1.4f, consonant_ = 0.42f;
    float pitchBend_ = 0.0f, vibratoDepth_ = 0.0f, vibPhase_ = 0.0f;
    float autoTarget_ = 58.0f, heldAutoTarget_ = 58.0f, shPhase_ = 1.0f;
    float retuneSpeedMs_ = -1.0f;
    bool formantPreserve_ = false;
    int autoChordCount_ = 1;
    std::array<float, kMaxVoices> autoChordNotes_{{58.0f, 62.0f, 65.0f, 70.0f}};
    float glideFastCoef_ = 0.98f, glideSlowCoef_ = 0.999f;
    float voiceAtkStep_ = 0.008f, voiceRelStep_ = 0.001f;
    float agcAtkCoef_ = 0.99f, agcRelCoef_ = 0.999f, agcEnv_ = 0.0f;
    std::uint64_t ageCounter_ = 0;

    HarmVoice autoVoice_{};
    std::array<HarmVoice, kMaxVoices> midiVoices_{};
    CytomicSVF hp1_, hp2_, nasalBp_, clarityBp_, lpOut_, consHpf_;
};

}  // namespace robovox
