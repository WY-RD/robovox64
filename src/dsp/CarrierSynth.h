// ROBOVOX-64 — carrier: PolyBLEP narrow pulse + saw voices and LFSR noise.
#pragma once

#include "LpcVocalTract.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace robovox {

class PolyBlepOsc {
public:
    static constexpr float kDefaultPulseWidth = 0.15f;

    void setFrequency(float hz, float sampleRate) noexcept {
        inc_ = std::clamp(hz / sampleRate, 0.0f, 0.45f);
    }
    void reset() noexcept { phase_ = 0.0f; }
    float phase() const noexcept { return phase_; }

    float tick(float pulseWidth = kDefaultPulseWidth, float pulseMix = 0.65f) noexcept {
        const float dt = inc_;
        const float saw = 2.0f * phase_ - 1.0f - blep(phase_, dt);
        float fall = phase_ + 1.0f - pulseWidth;
        fall -= fall >= 1.0f ? 1.0f : 0.0f;
        float pulse = (phase_ < pulseWidth ? 1.0f : -1.0f) + blep(phase_, dt) - blep(fall, dt);
        pulse -= 2.0f * pulseWidth - 1.0f;  // remove DC
        phase_ += inc_;
        phase_ -= phase_ >= 1.0f ? 1.0f : 0.0f;
        return pulseMix * pulse + (1.0f - pulseMix) * saw;
    }

    static float polyBlep(float t, float dt) noexcept { return blep(t, dt); }

    static float evalSaw(float phase01, float dt) noexcept {
        return 2.0f * phase01 - 1.0f - blep(phase01, dt);
    }

    static float evalPulse(float phase01, float dt, float pulseWidth) noexcept {
        float fall = phase01 + 1.0f - pulseWidth;
        fall -= fall >= 1.0f ? 1.0f : 0.0f;
        float pulse = (phase01 < pulseWidth ? 1.0f : -1.0f) + blep(phase01, dt) - blep(fall, dt);
        return pulse - (2.0f * pulseWidth - 1.0f);
    }

    // Passive RC charge/discharge exponential-curvature ramp (Roland VP-330 KLM-151 divider shaper).
    // Preserves the PolyBLEP wrap discontinuity at p=0 (where 1 - saw^2 == 0) with zero DC bias.
    static float evalRcRamp(float phase01, float dt, float curvature = 0.34f) noexcept {
        const float saw = evalSaw(phase01, dt);
        return saw + curvature * ((1.0f - saw * saw) - (2.0f / 3.0f));
    }

private:
    static float blep(float t, float dt) noexcept {
        if (dt <= 0.0f) return 0.0f;
        if (t < dt) {
            t /= dt;
            return t + t - t * t - 1.0f;
        }
        if (t > 1.0f - dt) {
            t = (t - 1.0f) / dt;
            return t * t + t + t + 1.0f;
        }
        return 0.0f;
    }

    float phase_ = 0.0f;
    float inc_ = 0.0f;
};

class CarrierSynth {
public:
    static constexpr int kVoices = 8;
    // +12 cents detune ratio (2^(12/1200)) for Karl Bartos / 3x Osc analog chorus beating.
    static constexpr float kDetuneRetro = 1.0069555f;
    static constexpr float kDetuneModern = 1.0034717f;  // +6 cents

    void prepare(double sampleRate) noexcept {
        fs_ = static_cast<float>(sampleRate);
        glideCoef_ = std::exp(-1.0f / (0.0030f * fs_));      // crisp ~3 ms electro / MIDI glide
        glideSingCoef_ = std::exp(-1.0f / (0.0240f * fs_));  // expressive ~24 ms talkbox / Vocalist portamento
        scoopDecayCoef_ = std::exp(-1.0f / (0.0280f * fs_)); // KORG PS-3100 GEG ~28 ms pitch scoop decay
        attackStep_ = 1.0f / (0.002f * fs_);
        releaseStep_ = 1.0f / (0.025f * fs_);
        reset();
    }

    void reset() noexcept {
        for (auto& v : voices_) v = Voice{};
        lfsr_ = 0xACE1u;
        rngState_ = 0x6D2B79F5u;
        ageCounter_ = 0;
        roundRobin_ = 0;
        autoTarget_ = 48.0f;
        autoChordCount_ = 1;
        autoChordNotes_.fill(48.0f);
        lastSubChest_ = 0.0f;
        lastVoicedOsc_ = 0.0f;
        lastGatedVoiced_ = 0.0f;
        lastGatedNoise_ = 0.0f;
        onsetScoopEnv_ = 0.0f;
        vibPhase_ = 0.0f;
        voices_[0].pitch = voices_[0].target = autoTarget_;
        voices_[0].cachedPitch = -1.0f;
    }

    void setManual(bool manual) noexcept {
        if (manual == manual_) return;
        manual_ = manual;
        reset();
    }
    bool isManual() const noexcept { return manual_; }

    void setRetro(bool retro) noexcept {
        if (retro_ == retro) return;
        retro_ = retro;
        for (auto& v : voices_) v.cachedPitch = -1.0f;
    }
    bool isRetro() const noexcept { return retro_; }

    // Bone-dry speech chip mode (Speak & Spell TMS5100 LPC / MacinTalk "Zarvox" / Votrax SC-01):
    // disables Osc2 detune beating and sub-octave wash so the carrier is a pure, phase-locked
    // single-oscillator glottal pulse train with zero ensemble/reverb-like phase smearing.
    void setDrySpeechChip(bool chip) noexcept {
        drySpeechChip_ = chip;
        chipMorph_ = chip ? 1.0f : 0.0f;
    }
    bool isDrySpeechChip() const noexcept { return drySpeechChip_; }
    void setChipMorph(float morph) noexcept { chipMorph_ = std::clamp(morph, 0.0f, 1.0f); }
    float chipMorph() const noexcept { return chipMorph_; }
    void setChipGrit(float grit) noexcept { chipGrit_ = std::clamp(grit, 0.0f, 1.0f); }
    float chipGrit() const noexcept { return chipGrit_; }
    void setChipTube(float tube) noexcept { chipTube_ = std::clamp(tube, 0.0f, 1.0f); }
    float chipTube() const noexcept { return chipTube_; }
    void setChipSub(float sub) noexcept { chipSub_ = std::clamp(sub, 0.0f, 1.0f); }
    float chipSub() const noexcept { return chipSub_; }
    void setVotraxMorph(float m) noexcept { votraxMorph_ = std::clamp(m, 0.0f, 1.0f); }
    float votraxMorph() const noexcept { return votraxMorph_; }
    void setDigitalLove(float dl) noexcept { dlMorph_ = std::clamp(dl, 0.0f, 1.0f); }
    float digitalLove() const noexcept { return dlMorph_; }
    void setDanceFloor(float df) noexcept { dfMorph_ = std::clamp(df, 0.0f, 1.0f); }
    float danceFloor() const noexcept { return dfMorph_; }
    void setDx100Fm(float fm) noexcept { fmMorph_ = std::clamp(fm, 0.0f, 1.0f); }
    float dx100Fm() const noexcept { return fmMorph_; }
    void setKorgFormant(float korg) noexcept { korgMorph_ = std::clamp(korg, 0.0f, 1.0f); }
    float korgFormant() const noexcept { return korgMorph_; }
    void setTalkerMorph(float talker) noexcept { talkerMorph_ = std::clamp(talker, 0.0f, 1.0f); }
    float talkerMorph() const noexcept { return talkerMorph_; }
    void setStringEnsemble(float ens) noexcept { ensMorph_ = std::clamp(ens, 0.0f, 1.0f); }

    // Yamaha YM3014B floating-point DAC quantization (10-bit mantissa + 3-bit exponent)
    static float ym3014Quantize(float x) noexcept {
        int exp = 0;
        const float mant = std::frexp(std::clamp(x, -1.0f, 1.0f), &exp);
        if (exp < -7) return 0.0f;
        const float qMant = std::round(mant * 512.0f) * (1.0f / 512.0f);
        return std::ldexp(qMant, exp);
    }
    float stringEnsemble() const noexcept { return ensMorph_; }
    void triggerOnsetScoop() noexcept { onsetScoopEnv_ = 1.0f; }
    void setPitchBendSemitones(float st) noexcept { pitchBend_ = st; }
    float pitchBendSemitones() const noexcept { return pitchBend_; }
    void setVibratoDepth(float d) noexcept { vibratoDepth_ = d; }
    float vibratoDepth() const noexcept { return vibratoDepth_; }
    float lastSubChest() const noexcept { return lastSubChest_; }
    float lastVoicedOsc() const noexcept { return lastVoicedOsc_; }
    float lastVoicedSample() const noexcept { return lastGatedVoiced_; }
    float lastNoiseSample() const noexcept { return lastGatedNoise_; }

    void setAutoTarget(float note) noexcept { autoTarget_ = note; }
    void setAutoChordNotes(const float* notes, int count) noexcept {
        if (notes == nullptr || count <= 1) {
            autoChordCount_ = 1;
            return;
        }
        autoChordCount_ = std::clamp(count, 1, 4);
        for (int i = 0; i < autoChordCount_; ++i) {
            autoChordNotes_[static_cast<std::size_t>(i)] = notes[i];
        }
    }
    float currentAutoPitch() const noexcept { return voices_[0].pitch; }

    void noteOn(int note) noexcept {
        Voice* v = findVoice(note);
        const bool sounding = v->env > 0.0f;
        v->note = note;
        v->held = true;
        v->age = ++ageCounter_;
        v->target = static_cast<float>(note);
        if (!sounding) v->pitch = v->target;
    }

    void noteOff(int note) noexcept {
        for (auto& v : voices_) {
            if (v.held && v.note == note) v.held = false;
        }
    }

    void allNotesOff() noexcept {
        for (auto& v : voices_) v.held = false;
    }

    // noiseAmount: 0 = voiced oscillator (+ subtle carrier noise floor when speechNoise > 0), 1 = unvoiced fricative noise.
    // Also populates lastVoicedSample() and lastNoiseSample() (both Manual-gated) for band-split V/UV synthesis.
    float tick(float noiseAmount, float speechNoise = 0.0f) noexcept {
        onsetScoopEnv_ *= scoopDecayCoef_;
        vibPhase_ += 5.5f / fs_;
        if (vibPhase_ >= 1.0f) vibPhase_ -= 1.0f;

        const float noise = nextNoise();
        const float effNoise = std::clamp(noiseAmount + (1.0f - noiseAmount) * speechNoise, 0.0f, 1.0f);
        if (!manual_) {
            if (autoChordCount_ <= 1) {
                Voice& v = voices_[0];
                v.target = autoTarget_;
                const float osc = renderVoice(v);
                v.lastVoicedOsc = osc;
                lastVoicedOsc_ = osc;
                lastGatedVoiced_ = (1.0f - 0.12f * effNoise) * osc + speechNoise * 0.45f * noise;
                lastGatedNoise_ = noise;
                lastSubChest_ *= (1.0f - 0.35f * effNoise);
                return (1.0f - effNoise) * osc + effNoise * 0.85f * noise;
            }
            float sum = 0.0f;
            float subSum = 0.0f;
            for (int i = 0; i < autoChordCount_; ++i) {
                Voice& v = voices_[static_cast<std::size_t>(i)];
                v.target = autoChordNotes_[static_cast<std::size_t>(i)];
                const float voiceOsc = renderVoice(v);
                v.lastVoicedOsc = voiceOsc;
                sum += voiceOsc;
                subSum += lastSubChest_;
            }
            const float norm = 1.0f / std::sqrt(static_cast<float>(autoChordCount_));
            const float osc = sum * norm;
            lastVoicedOsc_ = osc;
            lastGatedVoiced_ = (1.0f - 0.12f * effNoise) * osc + speechNoise * 0.45f * noise;
            lastGatedNoise_ = noise;
            lastSubChest_ = (subSum * norm) * (1.0f - 0.35f * effNoise);
            return (1.0f - effNoise) * osc + effNoise * 0.85f * noise;
        }
        float sum = 0.0f, envSum = 0.0f;
        lastSubChest_ = 0.0f;
        for (auto& v : voices_) {
            advanceEnvelope(v);
            if (v.env <= 0.0f) continue;
            const float voiceOsc = renderVoice(v);
            v.lastVoicedOsc = voiceOsc;
            sum += voiceOsc * v.env;
            envSum += v.env;
        }
        const float osc = sum / std::sqrt(std::max(1.0f, envSum));
        lastVoicedOsc_ = osc;
        const float gate = std::min(1.0f, envSum);
        lastGatedVoiced_ = ((1.0f - 0.12f * effNoise) * osc + speechNoise * 0.45f * noise) * gate;
        lastGatedNoise_ = noise * gate;
        return ((1.0f - effNoise) * osc + effNoise * 0.85f * noise) * gate;
    }

    int heldCount() const noexcept {
        int n = 0;
        for (const auto& v : voices_) n += v.held ? 1 : 0;
        return n;
    }

private:
    struct Voice {
        PolyBlepOsc osc1;
        PolyBlepOsc osc2;
        PolyBlepOsc subOsc;
        float pitch = 48.0f;
        float target = 48.0f;
        float cachedPitch = -1.0f;
        float prevOsc = 0.0f;
        float prevChipOsc = 0.0f;
        float lpState = 0.0f;
        float chipLpState = 0.0f;
        float subLpState = 0.0f;
        float fmHpLp = 0.0f;
        float env = 0.0f;
        int note = -1;
        bool held = false;
        std::uint64_t age = 0;
        float lastVoicedOsc = 0.0f;
        float driftPhase = 0.0f;
        float moogRampDc = 0.0f;
        float prevP1 = 0.0f;
        bool korgHalfFlip = false;
        float fmPhase[4] = {0.0f, 0.0f, 0.0f, 0.0f};
        float op4Feedback = 0.0f;
        float op4Prev = 0.0f;
        TmsChirpExciter chirp{};
    };

    Voice* findVoice(int note) noexcept {
        if ((talkerMorph_ > 0.5f || dfMorph_ > 0.5f || fmMorph_ > 0.5f || korgMorph_ > 0.5f) && heldCount() == 0) {
            return &voices_[0];
        }
        for (auto& v : voices_) {
            if (v.note == note && (v.held || v.env > 0.0f)) return &v;
        }
        for (int i = 0; i < kVoices; ++i) {
            Voice& v = voices_[(roundRobin_ + i) % kVoices];
            if (v.held || v.env > 0.0f) continue;
            roundRobin_ = (roundRobin_ + i + 1) % kVoices;
            return &v;
        }
        Voice* oldest = &voices_[0];
        for (auto& v : voices_) {
            if (v.age < oldest->age) oldest = &v;
        }
        return oldest;
    }

    void advanceEnvelope(Voice& v) const noexcept {
        if (v.held) {
            v.env = std::min(1.0f, v.env + attackStep_);
            return;
        }
        v.env = std::max(0.0f, v.env - releaseStep_);
    }

    float computeGlideCoef() const noexcept {
        if (retro_ && drySpeechChip_) return 0.0f;
        if (manual_) return glideCoef_;
        const float expressive = std::clamp(std::max({dfMorph_, fmMorph_, 0.65f * korgMorph_}), 0.0f, 1.0f);
        return glideCoef_ + expressive * (glideSingCoef_ - glideCoef_);
    }

    void renderTalkboxEngines(Voice& v, float dt, float f0, float o1, float hfO1, float& outMoog, float& outFm) noexcept {
        v.subOsc.setFrequency(0.5f * f0, fs_);
        const float sub = v.subOsc.tick(0.26f, 0.22f);

        // Minimoog Model D VCO (Dance Floor): 304-041 coupling-C ramp tilt (~28 Hz HPF) + CA3046 asymmetric saturation
        v.driftPhase += 0.35f / fs_;
        if (v.driftPhase >= 1.0f) v.driftPhase -= 1.0f;
        constexpr float kTwoPi = 6.283185307f;
        const float drift = 0.0014f * std::sin(kTwoPi * v.driftPhase);
        v.osc2.setFrequency(f0 * (1.0016f + drift), fs_);
        const float o2 = v.osc2.tick(0.18f, 0.28f);
        const float rawMoog = 0.62f * o1 + 0.50f * o2 + 0.14f * sub + 0.22f * hfO1;
        const float rampAlpha = std::min(0.25f, (kTwoPi * 28.0f) / fs_);
        v.moogRampDc += rampAlpha * (rawMoog - v.moogRampDc);
        const float tiltedMoog = rawMoog - v.moogRampDc;
        const float moogSat = std::tanh(1.68f * tiltedMoog + 0.24f * tiltedMoog * tiltedMoog);
        const float alpha = std::min(0.5f, 4800.0f / fs_);
        v.lpState += alpha * (moogSat - v.lpState);
        outMoog = 0.64f * moogSat + 1.56f * (moogSat - v.lpState);

        // Yamaha DX100 "Solid Bass" #01: YM2164 Algorithm 2 parallel 2-stack
        // Stack A: OP2(0.50, Lv67) -> OP1(0.50, Lv99) | Stack B: OP4(1.00, FB=7, Lv70) -> OP3(1.00, Det -3, Lv64)
        // + 10-bit ROM phase rounding + YM3014B 10m+3e floating DAC quantization
        v.fmPhase[0] += dt * 0.50f;
        if (v.fmPhase[0] >= 1.0f) v.fmPhase[0] -= 1.0f;
        v.fmPhase[1] += dt * 0.50f;
        if (v.fmPhase[1] >= 1.0f) v.fmPhase[1] -= 1.0f;
        v.fmPhase[2] += dt * 0.9975f;
        if (v.fmPhase[2] >= 1.0f) v.fmPhase[2] -= 1.0f;
        v.fmPhase[3] += dt * 1.00f;
        if (v.fmPhase[3] >= 1.0f) v.fmPhase[3] -= 1.0f;

        auto q10 = [](float ph) noexcept {
            return std::floor(ph * 1024.0f) * (1.0f / 1024.0f);
        };
        const float fb = 0.5f * (v.op4Feedback + v.op4Prev);
        const float op4 = std::sin(kTwoPi * q10(v.fmPhase[3]) + 2.45f * fb);
        v.op4Prev = v.op4Feedback;
        v.op4Feedback = op4;

        const float op3 = std::sin(kTwoPi * q10(v.fmPhase[2]) + 2.65f * op4);
        const float op2 = std::sin(kTwoPi * q10(v.fmPhase[1]));
        const float op1 = std::sin(kTwoPi * q10(v.fmPhase[0]) + 2.35f * op2);

        const float dacOut = ym3014Quantize(0.60f * op1 + 0.38f * op3);
        const float rawFm = 1.12f * dacOut + 0.14f * hfO1;
        const float hpAlpha = std::min(0.45f, 1250.0f / fs_);  // ~195 Hz low-cut tightens FM bass articulation
        v.fmHpLp += hpAlpha * (rawFm - v.fmHpLp);
        outFm = 0.36f * rawFm + 1.02f * (rawFm - v.fmHpLp);
    }

    float renderKorgVoice(Voice& v, float f0, float o1, float hfO1, float p1) noexcept {
        // KORG PS-3100 12 independent top-octave LC oscillators (micro cent detune) + 1/2 divide-down phase lock
        static constexpr std::array<float, 12> kPs3100NoteDetuneCents{{
            -1.8f, +2.4f, -0.9f, +3.1f, -2.2f, +1.5f,
            -2.7f, +0.8f, +2.9f, -1.4f, +2.1f, -3.0f
        }};
        const int pc = ((static_cast<int>(std::lround(v.pitch)) % 12) + 12) % 12;
        const float masterDetune = std::exp2(kPs3100NoteDetuneCents[static_cast<std::size_t>(pc)] / 1200.0f);
        v.osc2.setFrequency(f0 * 1.0042f * masterDetune, fs_);
        const float o2 = v.osc2.tick(0.22f, 0.30f);
        const float pSub = 0.5f * (p1 + (v.korgHalfFlip ? 1.0f : 0.0f));
        const float dtSub = std::clamp(0.5f * f0 / fs_, 0.0f, 0.45f);
        const float sub = 0.80f * PolyBlepOsc::evalSaw(pSub, dtSub)
                        + 0.20f * PolyBlepOsc::evalPulse(pSub, dtSub, 0.25f);
        const float rawKorg = 0.56f * o1 + 0.38f * o2 + 0.16f * sub;
        const float alpha = std::min(0.5f, 4400.0f / fs_);
        v.lpState += alpha * (rawKorg - v.lpState);
        const float midHigh = rawKorg - v.lpState;
        return 0.78f * rawKorg + 1.28f * midHigh + 0.10f * hfO1;
    }

    float renderChipVoice(Voice& v, float f0) noexcept {
        if (chipTube_ >= 0.9999f) {
            lastSubChest_ = 0.0f;
            const float g = chipGrit_;
            const float duty = (g >= 0.9999f) ? 0.085f : (0.110f - 0.025f * g);
            const float pMix = (g >= 0.9999f) ? 0.86f : (0.80f + 0.06f * g);
            const float chirpPhase = v.osc1.phase();
            const float chipOsc = v.osc1.tick(duty, pMix);
            const float edge = chipOsc - v.prevChipOsc;
            v.prevChipOsc = chipOsc;
            v.prevOsc = chipOsc;
            const float alpha = std::min(0.5f, 3800.0f / fs_);
            v.chipLpState += alpha * (chipOsc - v.chipLpState);
            v.lpState = v.chipLpState;
            const float midHighImpulse = chipOsc - v.chipLpState;
            const float rawVotrax = 0.58f * chipOsc
                + (1.16f + 0.32f * g) * midHighImpulse
                + (0.06f + 0.22f * g) * edge;
            if (votraxMorph_ <= 0.0001f) {
                return rawVotrax;
            }
            v.chirp.setLsiSteppedAmount(votraxMorph_);
            const float chirpSig = v.chirp.tickAtPhase(chirpPhase, f0, fs_);
            return (1.0f - 0.42f * votraxMorph_) * rawVotrax + 0.48f * votraxMorph_ * chirpSig;
        }
        const float g = chipGrit_;
        const float t = chipTube_;
        const float s = chipSub_ * (1.0f - t);
        if (s <= 0.0001f) {
            lastSubChest_ = 0.0f;
            const float duty = (0.135f - 0.020f * g) + t * ((0.110f - 0.025f * g) - (0.135f - 0.020f * g));
            const float pMix = (0.72f + 0.06f * g) + t * ((0.80f + 0.06f * g) - (0.72f + 0.06f * g));
            const float chipOsc = v.osc1.tick(duty, pMix);
            const float edge = chipOsc - v.prevChipOsc;
            v.prevChipOsc = chipOsc;
            v.prevOsc = chipOsc;
            const float alpha = std::min(0.5f, 3800.0f / fs_);
            v.chipLpState += alpha * (chipOsc - v.chipLpState);
            v.lpState = v.chipLpState;
            const float midHighImpulse = chipOsc - v.chipLpState;
            const float bodyGain = 0.84f + t * (0.58f - 0.84f);
            const float midGain = (0.68f + 0.24f * g) + t * ((1.16f + 0.32f * g) - (0.68f + 0.24f * g));
            const float edgeGain = (0.07f + 0.12f * g) + t * ((0.06f + 0.22f * g) - (0.07f + 0.12f * g));
            return bodyGain * chipOsc + midGain * midHighImpulse + edgeGain * edge;
        }
        const float openDuty = (0.135f - 0.032f * s) - 0.020f * g;
        const float openPMix = (0.72f + 0.14f * s) + 0.06f * g;
        const float duty = openDuty + t * ((0.110f - 0.025f * g) - openDuty);
        const float pMix = openPMix + t * ((0.80f + 0.06f * g) - openPMix);
        const float chirpPhase = v.osc1.phase();
        const float chipOsc = v.osc1.tick(duty, pMix);
        v.chirp.setLsiSteppedAmount(0.0f);
        const float chirpSig = v.chirp.tickAtPhase(chirpPhase, f0, fs_);
        const float subRaw = v.subOsc.tick(0.22f, 0.52f);
        const float edge = chipOsc - v.prevChipOsc;
        v.prevChipOsc = chipOsc;
        v.prevOsc = chipOsc;
        const float alpha = std::min(0.5f, 3800.0f / fs_);
        v.chipLpState += alpha * (chipOsc - v.chipLpState);
        v.lpState = v.chipLpState;
        const float subAlpha = std::min(0.5f, 1450.0f / fs_);
        v.subLpState += subAlpha * ((0.48f * subRaw + 0.52f * v.chipLpState) - v.subLpState);
        const float curSub = s * v.subLpState;
        lastSubChest_ = manual_ ? (lastSubChest_ + curSub * v.env) : curSub;
        const float midHighImpulse = chipOsc - v.chipLpState;
        const float bodyGain = (0.84f - 0.06f * s) + t * (0.58f - (0.84f - 0.06f * s));
        const float midGain = (0.68f + 0.18f * s + 0.24f * g) + t * ((1.16f + 0.32f * g) - (0.68f + 0.18f * s + 0.24f * g));
        const float edgeGain = (0.07f + 0.16f * s + 0.12f * g) + t * ((0.06f + 0.22f * g) - (0.07f + 0.16f * s + 0.12f * g));
        return bodyGain * (chipOsc + 0.38f * s * chirpSig)
             + 0.24f * lastSubChest_
             + midGain * midHighImpulse
             + edgeGain * edge;
    }

    float renderModernVoice(Voice& v, float f0, float o1, float hfO1, float p1) noexcept {
        // Symmetric 3xOsc VSM 201 ensemble in AUTO mode (preserves exact f0 fundamental period for YIN),
        // and Roland VP-330 AY-3-0214 / TC4520/4013 phase-locked 8'+4' RC ramp strings in MANUAL mode.
        const bool strings4ft = manual_ && (talkerMorph_ <= 0.5f && dfMorph_ <= 0.5f && fmMorph_ <= 0.5f && korgMorph_ <= 0.5f);
        v.osc2.setFrequency(f0 * kDetuneModern, fs_);
        const float o2 = v.osc2.tick(0.22f, 0.34f);
        float o1Used = o1;
        float o3 = 0.0f;
        if (strings4ft) {
            const float dt1 = std::clamp(f0 / fs_, 0.0f, 0.45f);
            const float dt4 = std::clamp((2.0f * f0) / fs_, 0.0f, 0.45f);
            const float p4 = 2.0f * p1 - std::floor(2.0f * p1);
            const float rc8 = PolyBlepOsc::evalRcRamp(p1, dt1, 0.34f);
            const float rc4 = PolyBlepOsc::evalRcRamp(p4, dt4, 0.36f);
            o1Used = 0.55f * o1 + 0.45f * rc8;
            o3 = 0.75f * rc4 + 0.25f * PolyBlepOsc::evalPulse(p4, dt4, 0.24f);
        } else {
            v.subOsc.setFrequency(f0 / kDetuneModern, fs_);
            o3 = v.subOsc.tick(0.24f, 0.34f);
        }
        const float rawVsm = strings4ft ? (0.62f * o1Used + 0.34f * o2 + (0.10f + 0.14f * ensMorph_) * o3)
                                        : (0.64f * o1 + 0.22f * o2 + 0.22f * o3);
        const float vsmAlpha = std::min(0.5f, 4600.0f / fs_);
        v.chipLpState += vsmAlpha * (rawVsm - v.chipLpState);
        const float baseMod = 0.78f * rawVsm + 0.92f * (rawVsm - v.chipLpState) + 0.10f * hfO1;

        float targetVoice = baseMod;
        if (korgMorph_ > 0.0001f) {
            const float korgOut = renderKorgVoice(v, f0, o1, hfO1, p1);
            targetVoice = (1.0f - korgMorph_) * baseMod + korgMorph_ * korgOut;
        } else if (std::max(dfMorph_, fmMorph_) > 0.0001f) {
            const float tbMorph = std::max(dfMorph_, fmMorph_);
            float outMoog = 0.0f, outFm = 0.0f;
            const float dt = std::clamp(f0 / fs_, 0.0f, 0.45f);
            renderTalkboxEngines(v, dt, f0, o1, hfO1, outMoog, outFm);
            const float fmRatio = fmMorph_ / std::max(tbMorph, 1.0e-5f);
            const float tbVoice = (1.0f - fmRatio) * outMoog + fmRatio * outFm;
            targetVoice = (1.0f - tbMorph) * baseMod + tbMorph * tbVoice;
        } else if (dlMorph_ > 0.0001f) {
            v.osc2.setFrequency(f0 * 1.00463f, fs_);
            v.subOsc.setFrequency(0.5f * f0, fs_);
            const float dlO2 = v.osc2.tick(0.24f, 0.22f);
            const float dlSub = v.subOsc.tick(0.32f, 0.25f);
            const float rawDl = 0.62f * o1 + 0.44f * dlO2 + 0.36f * dlSub;
            const float alpha = std::min(0.5f, 4200.0f / fs_);
            v.lpState += alpha * (rawDl - v.lpState);
            const float lowBody = 0.72f * o1 + 0.28f * dlO2 + 0.44f * dlSub;
            const float midHigh = rawDl - v.lpState;
            const float dlVoice = 0.90f * lowBody + 1.38f * midHigh + 0.08f * hfO1;
            targetVoice = (1.0f - dlMorph_) * baseMod + dlMorph_ * dlVoice;
        } else {
            v.lpState = o1;
        }

        if (talkerMorph_ > 0.0001f) {
            // Broadband crisp French-Touch saw (+ sub carrier in Auto mode) for DigiTech Talker LPC-24
            const float dtSub = std::clamp(0.5f * f0 / fs_, 0.0f, 0.45f);
            const float pSub = 0.5f * (p1 + (v.korgHalfFlip ? 1.0f : 0.0f));
            const float tSub = PolyBlepOsc::evalSaw(pSub, dtSub);
            const float o1Gain = manual_ ? 0.86f : 0.68f;
            const float subGain = manual_ ? 0.0f : 0.26f;
            const float tRaw = o1Gain * o1 + 0.24f * o2 + subGain * tSub;
            const float talkerVoice = 0.74f * tRaw + 0.16f * hfO1;
            targetVoice = (1.0f - talkerMorph_) * targetVoice + talkerMorph_ * talkerVoice;
        }
        v.lastVoicedOsc = targetVoice;
        return targetVoice;
    }

    float renderVoice(Voice& v) noexcept {
        constexpr float kTwoPi = 6.283185307f;
        const float glide = computeGlideCoef();
        const float vibSt = 0.35f * vibratoDepth_ * std::sin(kTwoPi * vibPhase_);
        const float scoopSt = !manual_ ? (3.2f * korgMorph_ * onsetScoopEnv_) : 0.0f;
        const float targetPitch = v.target + pitchBend_ + vibSt + scoopSt;
        v.pitch = targetPitch + glide * (v.pitch - targetPitch);
        const float f0 = midiToHz(v.pitch);
        if (std::fabs(v.pitch - v.cachedPitch) > 1.0e-4f) {
            v.cachedPitch = v.pitch;
            v.osc1.setFrequency(f0, fs_);
            v.osc2.setFrequency(f0 * (retro_ ? kDetuneRetro : kDetuneModern), fs_);
            v.subOsc.setFrequency(0.5f * f0, fs_);
        }
        if (retro_ && chipMorph_ >= 0.9999f) {
            const float chipOut = renderChipVoice(v, f0);
            v.lastVoicedOsc = chipOut;
            return chipOut;
        }
        lastSubChest_ = 0.0f;
        const bool morphingChip = retro_ && chipMorph_ > 0.0001f;
        const float g = chipGrit_;
        const float t = chipTube_;
        const float s = chipSub_ * (1.0f - t);
        const float chipDuty = ((0.135f - 0.032f * s) - 0.020f * g) + t * ((0.110f - 0.025f * g) - ((0.135f - 0.032f * s) - 0.020f * g));
        const float chipPMix = ((0.72f + 0.14f * s) + 0.06f * g) + t * ((0.80f + 0.06f * g) - ((0.72f + 0.14f * s) + 0.06f * g));
        const float modShape = std::max(dlMorph_, korgMorph_);
        const float modPw = (modShape <= 0.0001f) ? 0.18f : (0.18f + modShape * (0.24f - 0.18f));
        const float modPm = (modShape <= 0.0001f) ? 0.45f : (0.45f + modShape * (0.30f - 0.45f));
        const float pw = !retro_ ? modPw : (!morphingChip ? 0.14f : (0.14f + chipMorph_ * (chipDuty - 0.14f)));
        const float pm = !retro_ ? modPm : (!morphingChip ? 0.65f : (0.65f + chipMorph_ * (chipPMix - 0.65f)));
        const float chirpPhase = v.osc1.phase();
        if (chirpPhase < v.prevP1) v.korgHalfFlip = !v.korgHalfFlip;
        v.prevP1 = chirpPhase;
        const float o1 = v.osc1.tick(pw, pm);
        const float hfO1 = o1 - v.prevOsc;
        v.prevOsc = o1;
        if (!retro_) {
            return renderModernVoice(v, f0, o1, hfO1, chirpPhase);
        }
        const float o2 = v.osc2.tick(0.25f, 0.72f);
        const float sub = v.subOsc.tick(0.18f, 0.28f);
        const float rawMix = 0.66f * o1 + 0.38f * o2 + 0.24f * sub;
        const float alpha = std::min(0.5f, 4800.0f / fs_);
        v.lpState += alpha * (rawMix - v.lpState);
        const float lowBody = 0.86f * o1 + 0.16f * sub;
        const float midHighBuzz = rawMix - v.lpState;
        const float retro3x = 0.74f * lowBody + 1.52f * midHighBuzz;
        if (chipMorph_ <= 0.0001f) {
            v.prevChipOsc = o1;
            v.chipLpState = v.lpState;
            v.lastVoicedOsc = retro3x;
            return retro3x;
        }
        const float edge = o1 - v.prevChipOsc;
        v.prevChipOsc = o1;
        const float chipAlpha = std::min(0.5f, 3800.0f / fs_);
        v.chipLpState += chipAlpha * (o1 - v.chipLpState);
        const float subAlpha = std::min(0.5f, 1150.0f / fs_);
        v.subLpState += subAlpha * ((0.62f * sub + 0.38f * v.chipLpState) - v.subLpState);
        const float curSub = chipMorph_ * s * v.subLpState;
        lastSubChest_ = manual_ ? (lastSubChest_ + curSub * v.env) : curSub;
        const float bodyGain = (0.84f - 0.06f * s) + t * (0.58f - (0.84f - 0.06f * s));
        const float midGain = (0.68f + 0.18f * s + 0.24f * g) + t * ((1.16f + 0.32f * g) - (0.68f + 0.18f * s + 0.24f * g));
        const float edgeGain = (0.07f + 0.16f * s + 0.12f * g) + t * ((0.06f + 0.22f * g) - (0.07f + 0.16f * s + 0.12f * g));
        v.chirp.setLsiSteppedAmount(0.0f);
        const float chirpSig = v.chirp.tickAtPhase(chirpPhase, f0, fs_);
        const float chip1x = bodyGain * (o1 + 0.38f * s * chirpSig)
                           + 0.24f * s * v.subLpState
                           + midGain * (o1 - v.chipLpState)
                           + edgeGain * edge;
        const float finalVoice = (1.0f - chipMorph_) * retro3x + chipMorph_ * chip1x;
        v.lastVoicedOsc = finalVoice;
        return finalVoice;
    }

    float nextNoise() noexcept {
        // Hybrid 32-bit Xorshift white noise + 16-bit LFSR crunch (zero short-period metallic whine)
        rngState_ ^= rngState_ << 13;
        rngState_ ^= rngState_ >> 17;
        rngState_ ^= rngState_ << 5;
        const float white = static_cast<float>(static_cast<std::int32_t>(rngState_)) * (1.0f / 2147483648.0f);
        const unsigned lsb = lfsr_ & 1u;
        lfsr_ = static_cast<std::uint16_t>(lfsr_ >> 1);
        if (lsb != 0u) lfsr_ ^= 0xB400u;
        const float bin = lsb != 0u ? 1.0f : -1.0f;
        return retro_ ? (0.45f * bin + 0.55f * white) : (0.15f * bin + 0.85f * white);
    }

    std::array<Voice, kVoices> voices_{};
    float fs_ = 48000.0f;
    float glideCoef_ = 0.0f, glideSingCoef_ = 0.0f, scoopDecayCoef_ = 0.0f;
    float attackStep_ = 0.0f, releaseStep_ = 0.0f;
    float autoTarget_ = 48.0f;
    int autoChordCount_ = 1;
    std::array<float, 4> autoChordNotes_{{48.0f, 52.0f, 55.0f, 60.0f}};
    float lastSubChest_ = 0.0f;
    float lastVoicedOsc_ = 0.0f;
    float lastGatedVoiced_ = 0.0f;
    float lastGatedNoise_ = 0.0f;
    float onsetScoopEnv_ = 0.0f;
    float vibPhase_ = 0.0f;
    std::uint16_t lfsr_ = 0xACE1u;
    std::uint32_t rngState_ = 0x6D2B79F5u;
    std::uint64_t ageCounter_ = 0;
    int roundRobin_ = 0;
    bool manual_ = false;
    bool retro_ = false;
    bool drySpeechChip_ = false;
    float chipMorph_ = 0.0f;
    float chipGrit_ = 1.0f;
    float chipTube_ = 1.0f;
    float chipSub_ = 0.0f;
    float votraxMorph_ = 0.0f;
    float dlMorph_ = 0.0f;
    float dfMorph_ = 0.0f;
    float fmMorph_ = 0.0f;
    float korgMorph_ = 0.0f;
    float talkerMorph_ = 0.0f;
    float ensMorph_ = 0.0f;
    float pitchBend_ = 0.0f;
    float vibratoDepth_ = 0.0f;
};

}  // namespace robovox
