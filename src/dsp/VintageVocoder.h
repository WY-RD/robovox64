// ROBOVOX-64 — 16-band vintage vocoder with sample-and-hold "data rate" envelopes.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>

#include "CytomicSVF.h"
#include "LpcVocalTract.h"

namespace robovox {

class TalkboxTubeModel {
public:
    static constexpr int kMaxDelay = 4096;

    void prepare(double sampleRate) noexcept {
        fs_ = static_cast<float>(std::max(8000.0, sampleRate));
        // L = 1.6m, c = 343 m/s -> round-trip 2L/c = 9.32945 ms (quarter-wave odd standing waves)
        delaySamplesF_ = std::clamp(0.00932945f * fs_, 8.0f, static_cast<float>(kMaxDelay - 3));
        viscoAlpha_ = 1.0f - std::exp(-2.0f * kPi * 1950.0f / fs_);
        driverHp_.setCoefficients(430.0f, 0.78f, fs_);
        throatRes_.setCoefficients(1950.0f, 1.45f, fs_);
        tubeLp_.setCoefficients(5200.0f, 0.85f, fs_);
        reset();
    }

    void reset() noexcept {
        tubeBuffer_.fill(0.0f);
        writePos_ = 0;
        viscoState_ = 0.0f;
        hornDcIn_ = 0.0f;
        hornDcState_ = 0.0f;
        driverHp_.reset();
        throatRes_.reset();
        tubeLp_.reset();
    }

    void setTalkboxMorph(float morph) noexcept {
        talkboxMorph_ = std::clamp(morph, 0.0f, 1.0f);
    }
    float talkboxMorph() const noexcept { return talkboxMorph_; }

    float process(float x, float mouthOpen = 0.5f) noexcept {
        if (talkboxMorph_ <= 0.0001f) return x;
        const float open = std::clamp(mouthOpen, 0.0f, 1.0f);

        // Mandatory 430 Hz 2-pole protection HPF + EV 1823M phenolic asymmetric compression
        const float hp = driverHp_.highpass(x);
        const float asymGain = (hp >= 0.0f) ? 1.62f : 1.38f;
        const float hornRaw = std::tanh(asymGain * hp + 0.10f * hp * std::fabs(hp));
        const float dcCoef = std::clamp(1.0f - (94.0f / fs_), 0.90f, 0.9998f);
        const float horn = hornRaw - hornDcIn_ + dcCoef * hornDcState_;
        hornDcIn_ = hornRaw;
        hornDcState_ = flushDenormal(horn);

        // Fractional round-trip waveguide delay read (2L/c = 9.32945 ms)
        const float readExact = static_cast<float>(writePos_) - delaySamplesF_;
        const int i0 = static_cast<int>(std::floor(readExact));
        const float frac = readExact - static_cast<float>(i0);
        const float d0 = tubeBuffer_[static_cast<std::size_t>((i0 + kMaxDelay) & (kMaxDelay - 1))];
        const float d1 = tubeBuffer_[static_cast<std::size_t>((i0 + 1 + kMaxDelay) & (kMaxDelay - 1))];
        const float delayed = d0 + frac * (d1 - d0);

        // Wall viscous-thermal sqrt(f) damping shelf inside the 9 mm ID vinyl tube loop
        viscoState_ += viscoAlpha_ * (delayed - viscoState_);
        const float lossWave = 0.54f * delayed + 0.46f * viscoState_;

        // Negative round-trip reflection coupled bidirectionally to mouth opening
        const float rLoop = -(0.44f - 0.24f * open);
        const float tubeWave = horn + rLoop * lossWave;
        tubeBuffer_[static_cast<std::size_t>(writePos_)] = tubeWave;
        writePos_ = (writePos_ + 1) & (kMaxDelay - 1);

        // Throat cavity resonance (1.95 kHz) and EV 1823M / vinyl tube roll-off
        const float throat = throatRes_.bandpassNorm(tubeWave);
        const float shaped = tubeLp_.lowpass(tubeWave + (0.48f + 0.10f * open) * throat);

        return (1.0f - talkboxMorph_) * x + talkboxMorph_ * shaped;
    }

    void flush() noexcept {
        driverHp_.flush();
        throatRes_.flush();
        tubeLp_.flush();
        viscoState_ = flushDenormal(viscoState_);
        hornDcIn_ = flushDenormal(hornDcIn_);
        hornDcState_ = flushDenormal(hornDcState_);
    }

private:
    float fs_ = 48000.0f;
    float delaySamplesF_ = 447.81f;
    float viscoAlpha_ = 0.22f;
    float viscoState_ = 0.0f;
    float hornDcIn_ = 0.0f;
    float hornDcState_ = 0.0f;
    float talkboxMorph_ = 0.0f;
    int writePos_ = 0;
    std::array<float, kMaxDelay> tubeBuffer_{};
    CytomicSVF driverHp_{}, throatRes_{}, tubeLp_{};
};

// KORG PS-3100 Board KLM-62 Triple-Parallel Vactrol Formant Resonator:
// Models three parallel 12 dB/oct LM1458 MFBP resonators (nominal Q ~ 5.3) swept via
// Hamamatsu HTV P873D CdS optocouplers (logarithmic octave sweep + 2-stage photoconductive decay)
// + GEG syllable envelope from closed [o] (~405, 815, 2460 Hz) to open [a] (~805, 1320, 2780 Hz).
class KorgPs3100Resonator {
public:
    void prepare(double sampleRate) noexcept {
        fs_ = static_cast<float>(std::max(8000.0, sampleRate));
        vactrolAtkCoef_ = std::exp(-1.0f / (0.052f * fs_));      // ~52 ms GEG + CdS [o]->[a] illumination rise
        vactrolFastRelCoef_ = std::exp(-1.0f / (0.045f * fs_));  // ~45 ms fast carrier recombination decay
        vactrolDarkRelCoef_ = std::exp(-1.0f / (0.140f * fs_));  // ~140 ms slow dark-resistance tail
        reset();
    }

    void reset() noexcept {
        res1_.reset();
        res2_.reset();
        res3_.reset();
        vactrolFast_ = 0.0f;
        vactrolDark_ = 0.0f;
        vactrolState_ = 0.0f;
        appliedMorph_ = -1.0f;
        appliedShift_ = -99.0f;
        updateFilters(0.0f, 0.0f, true);
    }

    void setAmount(float korg) noexcept { korg_ = std::clamp(korg, 0.0f, 1.0f); }
    float amount() const noexcept { return korg_; }
    float vactrolState() const noexcept { return vactrolState_; }

    float tick(float carrierIn, float openTarget, float formantSt, bool updateCoeffs) noexcept {
        if (korg_ <= 0.0001f) return carrierIn;
        const float clampedTarget = std::clamp(openTarget, 0.0f, 1.0f);
        const float fastCoef = (clampedTarget > vactrolFast_) ? vactrolAtkCoef_ : vactrolFastRelCoef_;
        vactrolFast_ = clampedTarget + fastCoef * (vactrolFast_ - clampedTarget);
        if (clampedTarget >= vactrolDark_) {
            vactrolDark_ = clampedTarget + vactrolAtkCoef_ * (vactrolDark_ - clampedTarget);
        } else {
            vactrolDark_ = vactrolFast_ + vactrolDarkRelCoef_ * (vactrolDark_ - vactrolFast_);
        }
        vactrolState_ = std::clamp(0.72f * vactrolFast_ + 0.28f * vactrolDark_, 0.0f, 1.0f);
        if (updateCoeffs) updateFilters(vactrolState_, formantSt, false);

        const float bp1 = res1_.bandpassNorm(carrierIn);
        const float bp2 = res2_.bandpassNorm(carrierIn);
        const float bp3 = res3_.bandpassNorm(carrierIn);
        const float bpSum = 1.05f * bp1 + 0.96f * bp2 + 0.62f * bp3;
        // LM1458 dual op-amp feedback soft saturation
        const float bpSat = bpSum / (1.0f + 0.14f * std::fabs(bpSum));
        const float klm62 = 0.16f * carrierIn + 1.26f * bpSat;
        return (1.0f - korg_) * carrierIn + korg_ * klm62;
    }

    void flush() noexcept {
        res1_.flush();
        res2_.flush();
        res3_.flush();
        vactrolFast_ = flushDenormal(vactrolFast_);
        vactrolDark_ = flushDenormal(vactrolDark_);
        vactrolState_ = flushDenormal(vactrolState_);
    }

private:
    void updateFilters(float morph, float formantSt, bool force) noexcept {
        if (!force && std::fabs(morph - appliedMorph_) < 5.0e-4f && std::fabs(formantSt - appliedShift_) < 1.0e-3f) {
            return;
        }
        appliedMorph_ = morph;
        appliedShift_ = formantSt;
        const float shift = std::exp2(formantSt / 12.0f);
        // HTV P873D CdS logarithmic octave sweep: [o] -> [a]
        const float f1 = 405.0f * std::exp2(0.9911f * morph) * shift;   // 405 -> 805 Hz
        const float f2 = 815.0f * std::exp2(0.6957f * morph) * shift;   // 815 -> 1320 Hz
        const float f3 = 2460.0f * std::exp2(0.1764f * morph) * shift;  // 2460 -> 2780 Hz
        // LM1458 Multiple-Feedback Bandpass nominal Q ~ 5.3
        const float qBoost = 1.0f + 0.10f * morph;
        res1_.setCoefficients(f1, 5.2f * qBoost, fs_);
        res2_.setCoefficients(f2, 5.4f * qBoost, fs_);
        res3_.setCoefficients(f3, 5.3f * qBoost, fs_);
    }

    float fs_ = 48000.0f;
    float korg_ = 0.0f;
    float vactrolAtkCoef_ = 0.99f, vactrolFastRelCoef_ = 0.99f, vactrolDarkRelCoef_ = 0.999f;
    float vactrolFast_ = 0.0f, vactrolDark_ = 0.0f, vactrolState_ = 0.0f;
    float appliedMorph_ = -1.0f, appliedShift_ = -99.0f;
    CytomicSVF res1_{}, res2_{}, res3_{};
};

class VintageVocoder {
public:
    static constexpr int kBands = 16;
    static constexpr int kControlInterval = 16;
    static constexpr float kAnalysisQ = 4.8f;
    // Calibrated for staggered 4th-order bandpass bank so a -12 dBFS voice peaks near -6 dBFS wet (A3).
    static constexpr float kOutputGain = 7.0f;
    static constexpr float kQCompExponent = 0.22f;

    // Studio Modern VSM 201 / VP-330 voicing: controlled lower-mid clarity with warm F1/F2 vowel core
    // (450 Hz - 3.0 kHz) and tamed top octaves so Modern avoids harsh >3.8 kHz hiss.
    static constexpr std::array<float, kBands> kModernWeights{{
        0.94f, 0.92f, 0.90f, 0.92f, 1.02f, 1.16f, 1.32f, 1.46f,
        1.56f, 1.64f, 1.64f, 1.50f, 1.30f, 1.08f, 0.88f, 0.74f
    }};

    // Karl Bartos "Electronic Apeman" / Electric Cafe midrange-focused formant emphasis:
    // preserves chest fundamental (112-260 Hz) while strongly projecting F1/F2/F3 (500 Hz - 4.8 kHz).
    static constexpr std::array<float, kBands> kRetroWeights{{
        0.60f, 0.68f, 0.78f, 0.92f, 1.18f, 1.65f, 2.25f, 2.85f,
        3.40f, 3.82f, 4.00f, 3.88f, 3.45f, 2.80f, 2.00f, 1.32f
    }};

    // Speak & Spell (TI TMS5100 LPC) / Old Macintosh (MacinTalk alien voice) / Votrax SC-01:
    // tight low-cut below ~220 Hz, sharp nasal/plastic F1-F3 peaks in 350 Hz - 3.8 kHz, steep >4.2 kHz roll-off.
    static constexpr std::array<float, kBands> kSpeechChipWeights{{
        0.08f, 0.14f, 0.35f, 0.85f, 1.65f, 2.85f, 4.15f, 5.10f,
        5.55f, 5.45f, 4.75f, 3.75f, 2.55f, 1.35f, 0.58f, 0.22f
    }};

    // Open Direct Resonance-Free Speech Chip (03: APEMAN OPEN CLASSIC):
    // Eliminates the 600-1800 Hz plastic-tube hump while preserving natural chest & crisp upper formants.
    static constexpr std::array<float, kBands> kOpenChipWeights{{
        1.32f, 1.38f, 0.22f, 0.20f, 0.65f, 2.15f, 0.24f, 0.20f,
        0.23f, 0.45f, 1.90f, 2.40f, 1.90f, 1.05f, 0.60f, 0.35f
    }};

    // Deep-Bass & Cool Mechanical Speech Chip (02: ELECTRONIC APEMAN):
    // Balanced Karl Bartos chest authority + recovered F1/F2 midrange intelligibility (450-1800 Hz)
    // paired with cool 2.2-4.3 kHz articulation and clean low-mid focus.
    static constexpr std::array<float, kBands> kCoolBassChipWeights{{
        1.95f, 2.05f, 0.50f, 0.45f, 1.22f, 1.40f, 0.96f, 0.92f,
        1.05f, 1.28f, 2.85f, 4.45f, 4.95f, 2.95f, 1.55f, 0.90f
    }};

    // Daft Punk "Digital Love" (2001 Discovery) — Glossy French-Touch Diatonic Vocalist + Talkbox-Saw Vocoder:
    static constexpr std::array<float, kBands> kDigitalLoveWeights{{
        1.10f, 1.24f, 1.34f, 1.26f, 1.06f, 0.96f, 1.42f, 1.95f,
        2.42f, 2.78f, 2.92f, 2.76f, 2.38f, 1.92f, 1.45f, 1.02f
    }};

    // Zapp & Roger Troutman "Dance Floor" — EV 1823M Compression Horn + 1.6m Vinyl Tube:
    // Tight low-mid cleanup + strong 1.0-4.2 kHz mouth radiation lift compensating tube acoustic damping.
    static constexpr std::array<float, kBands> kDanceFloorWeights{{
        0.42f, 0.52f, 0.64f, 0.78f, 0.86f, 0.98f, 1.28f, 1.68f,
        2.12f, 2.46f, 2.62f, 2.48f, 2.08f, 1.50f, 0.98f, 0.58f
    }};

    // Kraftwerk / Zapp "Computer Love FM" — Yamaha DX100 4-Op FM Talkbox Saw:
    // Crystalline F2/F3 harmonic articulation (1.2-5.5 kHz) with zero 250-500 Hz FM bass mud.
    static constexpr std::array<float, kBands> kDx100TalkboxWeights{{
        0.34f, 0.44f, 0.56f, 0.70f, 0.80f, 0.94f, 1.24f, 1.66f,
        2.16f, 2.58f, 2.82f, 2.76f, 2.42f, 1.88f, 1.32f, 0.82f
    }};

    // YMO "Rydeen" (1979) — Haruomi Hosono KORG PS-3100 KLM-62 Formant Cry ("Joa!"):
    // Focused vocal-formant window (345 Hz - 3.2 kHz) highlighting [o] -> [a] resonator sweep with smooth top rolloff.
    static constexpr std::array<float, kBands> kKorgRydeenWeights{{
        0.58f, 0.72f, 0.88f, 1.12f, 1.46f, 1.86f, 2.22f, 2.48f,
        2.62f, 2.64f, 2.44f, 2.08f, 1.60f, 1.08f, 0.68f, 0.42f
    }};

    // Daft Punk "Harder, Better, Faster, Stronger" — DigiTech Talker (ADSP-2186 LPC-24 NuVo):
    // Open upper bandwidth up to 14.5 kHz supporting crisp F2-F5 vocal articulation.
    static constexpr std::array<float, kBands> kTalkerWeights{{
        0.72f, 0.84f, 0.94f, 1.02f, 1.12f, 1.24f, 1.42f, 1.62f,
        1.78f, 1.88f, 1.92f, 1.86f, 1.72f, 1.54f, 1.36f, 1.18f
    }};

    static float bandCenter(int k) noexcept {
        return 112.0f * std::pow(7600.0f / 112.0f, static_cast<float>(k) / (kBands - 1));
    }

    void prepare(double sampleRate, int engineLatencySamples = 0) noexcept {
        fs_ = static_cast<float>(sampleRate);
        attackCoef_ = std::exp(-1.0f / (0.0012f * fs_));
        fastAttackCoef_ = std::exp(-1.0f / (0.00055f * fs_));  // 0.55 ms upper-band plosive capture
        releaseCoef_ = std::exp(-1.0f / (0.023f * fs_));
        lowReleaseCoef_ = std::exp(-1.0f / (0.025f * fs_));    // ripple-free glottal tracking within 125 ms silence guard
        retroReleaseCoef_ = std::exp(-1.0f / (0.016f * fs_));
        chipReleaseCoef_ = std::exp(-1.0f / (0.0085f * fs_));
        slewCoef_ = 1.0f - std::exp(-1.0f / (0.0014f * fs_));      // interpolated frame smoother (Modern <195 Hz)
        fastSlewCoef_ = 1.0f - std::exp(-1.0f / (0.00055f * fs_)); // high-speed tracking (>=195 Hz)
        chipSlewCoef_ = 1.0f - std::exp(-1.0f / (0.00035f * fs_));
        coolSlewCoef_ = 1.0f - std::exp(-1.0f / (0.00018f * fs_));
        agcAtkCoef_ = std::exp(-1.0f / (0.0035f * fs_));
        agcRelCoef_ = std::exp(-1.0f / (0.065f * fs_));
        paramCoef_ = 1.0f - std::exp(-static_cast<float>(kControlInterval) / (0.02f * fs_));
        holdSamples_ = static_cast<int>(0.003f * fs_);
        lowHoldSamples_ = static_cast<int>(0.004f * fs_);
        retroHoldSamples_ = static_cast<int>(0.007f * fs_);
        chipHoldSamples_ = static_cast<int>(0.0035f * fs_);
        retroPresence_.setCoefficients(2150.0f, 1.35f, fs_);
        retroLp_.setCoefficients(6800.0f, 0.78f, fs_);
        chipHp_.setCoefficients(210.0f, 0.85f, fs_);
        chipPresence_.setCoefficients(1850.0f, 2.05f, fs_);
        chipLp_.setCoefficients(4300.0f, 0.88f, fs_);
        openHp_.setCoefficients(90.0f, 0.7071f, fs_);
        openLp_.setCoefficients(6200.0f, 0.7071f, fs_);
        subChestBp_.setCoefficients(122.0f, 1.95f, fs_);
        subChestLp_.setCoefficients(195.0f, 1.15f, fs_);
        coolPresence_.setCoefficients(3500.0f, 1.75f, fs_);
        coolLp_.setCoefficients(6800.0f, 0.75f, fs_);
        mouthLp_.setCoefficients(2400.0f, 0.95f, fs_);
        nuvoSibHpf_.setCoefficients(2800.0f, 0.7071f, fs_);
        for (int k = 0; k < kBands; ++k) analysis_[k].setCoefficients(bandCenter(k), kAnalysisQ, fs_);
        tubeModel_.prepare(sampleRate);
        korgRes_.prepare(sampleRate);
        lpcTract_.prepare(sampleRate, engineLatencySamples);
        lpcTract_.setWidebandMode(false);
        talkerTract_.prepare(sampleRate, engineLatencySamples);
        talkerTract_.setWidebandMode(true);
        talkerTract_.setFormantSharpen(0.78f);
        reset();
    }

    void reset() noexcept {
        for (int k = 0; k < kBands; ++k) {
            analysis_[k].reset();
            synthesis_[k].reset();
        }
        retroPresence_.reset();
        retroLp_.reset();
        chipHp_.reset();
        chipPresence_.reset();
        chipLp_.reset();
        openHp_.reset();
        openLp_.reset();
        subChestBp_.reset();
        subChestLp_.reset();
        coolPresence_.reset();
        coolLp_.reset();
        mouthLp_.reset();
        nuvoSibHpf_.reset();
        tubeModel_.reset();
        korgRes_.reset();
        lpcTract_.reset();
        talkerTract_.reset();
        mouthCutSmooth_ = 2400.0f;
        carDiffPrev_ = 0.0f;
        env_.fill(0.0f);
        held_.fill(0.0f);
        smooth_.fill(0.0f);
        smooth2_.fill(0.0f);
        holdCount_.fill(0);
        modLp_ = 0.0f;
        modAgcEnv_ = 0.0f;
        controlCounter_ = 0;
        shPhase_ = 1.0f;
        sampledFrame_ = false;
        qSmooth_ = qTarget_;
        formantSmooth_ = formantTarget_;
        updateSynthesis(true);
    }

    void setParams(float resonance, float dataRateHz, float formantSt) noexcept {
        qTarget_ = std::clamp(resonance, 3.0f, 18.0f);
        dataRate_ = std::clamp(dataRateHz, 10.0f, 200.0f);
        formantTarget_ = std::clamp(formantSt, -12.0f, 12.0f);
    }

    void setRetro(bool retro) noexcept {
        if (retro_ == retro) return;
        retro_ = retro;
        retroPresence_.reset();
        retroLp_.reset();
        chipHp_.reset();
        chipPresence_.reset();
        chipLp_.reset();
        openHp_.reset();
        openLp_.reset();
        subChestBp_.reset();
        subChestLp_.reset();
        coolPresence_.reset();
        coolLp_.reset();
        updateSynthesis(true);
    }

    void setDrySpeechChip(bool chip) noexcept {
        if (drySpeechChip_ == chip) return;
        drySpeechChip_ = chip;
        chipMorph_ = chip ? 1.0f : 0.0f;
        updateSynthesis(true);
    }

    void setChipMorph(float morph) noexcept {
        const float clamped = std::clamp(morph, 0.0f, 1.0f);
        chipMorph_ = clamped;
        if (controlCounter_ == 0 && std::fabs(clamped - morphApplied_) > 1.0e-4f) {
            updateSynthesis(true);
        }
    }

    void setChipGrit(float grit) noexcept { chipGrit_ = std::clamp(grit, 0.0f, 1.0f); }

    void setChipTube(float tube) noexcept {
        const float clamped = std::clamp(tube, 0.0f, 1.0f);
        chipTube_ = clamped;
        if (controlCounter_ == 0 && std::fabs(clamped - tubeApplied_) > 1.0e-4f) {
            updateSynthesis(true);
        }
    }

    void setChipSub(float sub) noexcept {
        const float clamped = std::clamp(sub, 0.0f, 1.0f);
        chipSub_ = clamped;
        if (controlCounter_ == 0 && std::fabs(clamped - subApplied_) > 1.0e-4f) {
            updateSynthesis(true);
        }
    }

    void setDigitalLove(float dl) noexcept { dlMorph_ = std::clamp(dl, 0.0f, 1.0f); }

    void setDanceFloor(float df) noexcept {
        dfMorph_ = std::clamp(df, 0.0f, 1.0f);
        updateTalkboxMorph();
    }

    void setVotraxMorph(float v) noexcept { votraxMorph_ = std::clamp(v, 0.0f, 1.0f); }
    void pushLpcModulator(float rawX) noexcept {
        lpcTract_.pushModulator(rawX);
        talkerTract_.pushModulator(rawX);
    }
    float danceFloor() const noexcept { return dfMorph_; }

    void setDx100Fm(float fm) noexcept {
        fmMorph_ = std::clamp(fm, 0.0f, 1.0f);
        updateTalkboxMorph();
    }
    float dx100Fm() const noexcept { return fmMorph_; }

    void setTalkboxMorph(float morph) noexcept {
        tbMorph_ = std::clamp(morph, 0.0f, 1.0f);
        tubeModel_.setTalkboxMorph(tbMorph_);
    }
    float talkboxMorph() const noexcept { return tbMorph_; }

    void setKorgFormant(float korg) noexcept {
        korgMorph_ = std::clamp(korg, 0.0f, 1.0f);
        korgRes_.setAmount(korgMorph_);
    }
    float korgFormant() const noexcept { return korgMorph_; }

    void setTalkerMorph(float talker) noexcept {
        talkerMorph_ = std::clamp(talker, 0.0f, 1.0f);
    }
    float talkerMorph() const noexcept { return talkerMorph_; }

    void setFormantFreeze(bool freeze) noexcept { freeze_ = freeze; }
    bool isFormantFrozen() const noexcept { return freeze_; }

    bool didSampleFrame() const noexcept { return sampledFrame_; }

    float process(float modulator, float carrierVoiced, float carrierSub = 0.0f,
                  float carrierNoise = 0.0f, float unvoicedMix = 0.0f) noexcept {
        const bool isControlTick = (controlCounter_ == 0);
        if (isControlTick) controlTick();
        controlCounter_ = (controlCounter_ + 1) % kControlInterval;

        const float m = retro_ ? chipMorph_ : 0.0f;
        const float g = chipGrit_;
        const float t = chipTube_;
        const float s = retro_ ? (chipSub_ * (1.0f - t)) : 0.0f;
        const float dl = !retro_ ? dlMorph_ : 0.0f;
        const float korg = !retro_ ? korgMorph_ : 0.0f;
        const float talker = !retro_ ? talkerMorph_ : 0.0f;

        float modLow = 0.0f, modPre = 0.0f;
        preprocessModulator(modulator, m, g, s, dl, modLow, modPre);

        const float tbBright = smooth2_[7] + smooth2_[8] + smooth2_[9] + smooth2_[10];
        const float tbWarm = smooth2_[2] + smooth2_[3] + smooth2_[4] + 1.0e-5f;
        const float mouthOpen = std::clamp(tbBright / (tbBright + tbWarm), 0.0f, 1.0f);
        const float tubeCar = (tbMorph_ > 0.0001f) ? tubeModel_.process(carrierVoiced, mouthOpen) : carrierVoiced;
        const float speechGate = std::clamp((modAgcEnv_ - 0.008f) * 28.0f, 0.0f, 1.0f);
        const float korgCar = (korg > 0.0001f)
                                  ? korgRes_.tick(carrierVoiced, computeKorgOpenTarget(speechGate), formantApplied_, isControlTick)
                                  : carrierVoiced;

        const bool bypassHold = dataRate_ >= 195.0f;
        shPhase_ += dataRate_ / fs_;
        const bool sample = bypassHold || shPhase_ >= 1.0f;
        shPhase_ -= shPhase_ >= 1.0f ? 1.0f : 0.0f;
        sampledFrame_ = sample;

        const float slew1 = computePrimarySlew(bypassHold, m, s);
        const float slew2 = retro_ ? std::min(1.0f, 2.2f * slew1) : slew1;
        const bool chipMode = retro_ && drySpeechChip_;
        const float uv = std::clamp(unvoicedMix, 0.0f, 1.0f);

        float out = 0.0f;
        float envWeightedSum = 0.0f;
        for (int k = 0; k < kBands; ++k) {
            const float modIn = (k < 3) ? modLow : modPre;
            followEnvelope(k, std::fabs(analysis_[k].tick(modIn)));
            if (sample) held_[k] = (chipMode && env_[k] < 0.0012f) ? 0.0f : env_[k];
            smooth_[k] += slew1 * (held_[k] - smooth_[k]);
            smooth2_[k] += slew2 * (smooth_[k] - smooth2_[k]);
        }

        // Lateral peak-contrast sharpens active F1-F3 formants while keeping preserved presets 03/04/05/06 intact.
        const float contrastAmt = !retro_ ? 0.22f
                                          : ((s > 0.0001f || votraxMorph_ > 0.0001f) ? 0.28f : 0.0f);
        for (int k = 0; k < kBands; ++k) {
            float envIn = smooth2_[k];
            if (contrastAmt > 0.0f) {
                const float left = (k > 0) ? smooth2_[k - 1] : envIn;
                const float right = (k + 1 < kBands) ? smooth2_[k + 1] : envIn;
                const float peakLift = std::max(0.0f, envIn - 0.36f * (left + right));
                envIn += contrastAmt * peakLift;
            }
            const float envGain = applyBandCompander(k, envIn, m, g, t, s, dl);
            const float w = computeBandWeight(k, m, t, s, dl, korg);
            const float bandSrc = selectBandCarrier(k, carrierVoiced, tubeCar, korgCar, carrierNoise, uv);
            envWeightedSum += envGain * w;
            out += saturateBand(synthesis_[k].tick(bandSrc) * envGain * w, m, g);
        }

        // Keep narrowband 12th-order Kelly-Lochbaum vocal-tract lattice isolated from wideband Talker state.
        lpcTract_.setParcorCoarseMode(retro_ && votraxMorph_ > 0.5f);
        const bool holdLpc = retro_ && (s > 0.0001f || votraxMorph_ > 0.0001f);
        lpcTract_.setSampleAndHoldRate(holdLpc ? dataRate_ : 0.0f);
        lpcTract_.setFormantSharpen(!retro_ ? (0.58f + 0.14f * tbMorph_) : (0.54f + 0.12f * votraxMorph_));

        const float carDiff = carrierVoiced - 0.85f * carDiffPrev_;
        carDiffPrev_ = carrierVoiced;
        const float sibMod = nuvoSibHpf_.highpass(modulator);
        const float lpcBaseCar = (!retro_ && tbMorph_ > 0.0001f) ? tubeCar : carrierVoiced;
        const float lpcExc = (1.0f - 0.35f * uv) * lpcBaseCar + 0.35f * uv * carrierNoise;
        const float lpcRaw = lpcTract_.processCarrier(lpcExc);
        const float causalGate = speechGate * std::clamp(envWeightedSum * 0.85f, 0.0f, 1.0f);

        float result = out * bandGain_;
        if (!retro_ && korg > 0.0001f) {
            // Parallel KLM-62 direct formant cry blended with 16-band articulated vocoder, gated by voice syllable
            const float vocScaled = 1.52f * result;
            const float syllGain = std::min(1.15f, 0.58f * envWeightedSum) * speechGate;
            const float korgHybrid = 0.58f * vocScaled + 0.46f * korgCar * syllGain;
            const float korgAgc = 1.24f / std::sqrt(1.0f + 0.24f * envWeightedSum * envWeightedSum);
            const float korgOut = (korgHybrid * korgAgc) / std::sqrt(1.0f + 0.16f * korgHybrid * korgHybrid);
            result = (1.0f - korg) * result + korg * korgOut;
        } else if (!retro_ && (dl > 0.0001f || tbMorph_ > 0.0001f)) {
            if (isControlTick) {
                const float ratio = std::clamp(tbBright / (tbBright + tbWarm), 0.15f, 0.90f);
                const float targetCut = std::min(4400.0f, 950.0f + 3350.0f * ratio);
                mouthCutSmooth_ += paramCoef_ * (targetCut - mouthCutSmooth_);
                mouthLp_.setCoefficients(mouthCutSmooth_, 0.95f, fs_);
            }
            const float lpcTb = mouthLp_.lowpass(lpcRaw);
            const float lpcTarget = (1.0f - tbMorph_) * lpcRaw + tbMorph_ * lpcTb;
            const float polish = std::max(dl, 0.85f * tbMorph_);
            const float modAgc = 1.62f / std::sqrt(1.0f + 0.30f * envWeightedSum * envWeightedSum);
            const float modOut = (result * modAgc) / std::sqrt(1.0f + 0.18f * result * result);
            const float lpcBlend = std::clamp(0.32f * dl + 0.42f * tbMorph_, 0.0f, 0.46f);
            const float hybridOut = (1.0f - lpcBlend) * modOut
                                  + lpcBlend * lpcTarget * std::min(1.10f, 0.52f * envWeightedSum) * causalGate;
            result = (1.0f - polish) * result + polish * hybridOut;
        }
        if (!retro_ && talker > 0.0001f) {
            // DigiTech Talker ADSP-2186 LPC-24 + NuVo unvoiced >2.8 kHz sibilant bypass (no 4400 Hz choke)
            const float talkerBaseCar = (1.0f - talker) * carrierVoiced + talker * (0.68f * carDiff);
            const float talkerExc = (1.0f - 0.35f * uv) * talkerBaseCar + 0.35f * uv * carrierNoise;
            const float talkerRaw = talkerTract_.processCarrier(talkerExc);
            const float talkerAgc = 1.48f / std::sqrt(1.0f + 0.28f * envWeightedSum * envWeightedSum);
            const float modSupport = (result * talkerAgc) / std::sqrt(1.0f + 0.16f * result * result);
            const float lpcNorm = talkerRaw * std::min(1.15f, 0.56f * envWeightedSum) * causalGate;
            const float latticeDuck = 1.0f - 0.72f * uv;
            const float nuvoBypass = uv * 1.15f * sibMod;
            const float talkerMix = 0.28f * modSupport + 0.74f * lpcNorm * latticeDuck + nuvoBypass;
            const float talkerOut = talkerMix / std::sqrt(1.0f + 0.14f * talkerMix * talkerMix);
            result = (1.0f - talker) * result + talker * talkerOut;
        }
        if (retro_) {
            const float lpcGain = std::clamp(0.22f * s * m + 0.40f * votraxMorph_ * m, 0.0f, 0.44f);
            const float retroInput = (1.0f - 0.30f * lpcGain) * result * 1.55f
                                   + lpcGain * lpcRaw * std::min(1.05f, 0.48f * envWeightedSum) * causalGate;
            result = postProcessRetro(retroInput, carrierSub, envWeightedSum, m, g, t, s);
        }
        return result;
    }

    float bandEnvelope(int k) const noexcept { return smooth2_[static_cast<std::size_t>(k)]; }

private:
    void preprocessModulator(float modulator, float m, float g, float s, float dl,
                             float& outLow, float& outPre) noexcept {
        // Soft-knee front-end Speech Leveler: strictly 1.0x below -46 dBFS so background silence never rises
        const float absMod = std::fabs(modulator);
        const float agcCoef = (absMod > modAgcEnv_) ? agcAtkCoef_ : agcRelCoef_;
        modAgcEnv_ = absMod + agcCoef * (modAgcEnv_ - absMod);
        float agcGain = 1.0f;
        if (!retro_ && modAgcEnv_ > 0.005f) {
            const float speechKneel = std::clamp((modAgcEnv_ - 0.005f) / 0.015f, 0.0f, 1.0f);
            const float targetGain = std::clamp(0.16f / (modAgcEnv_ + 0.035f), 0.78f, 1.75f);
            agcGain = 1.0f + speechKneel * (targetGain - 1.0f);
        }
        outLow = modulator * agcGain;

        // True 1-pole TPT high-shelf pre-emphasis (~780 Hz corner) in both Modern and Retro modes
        const float preAlpha = std::min(0.5f, 4900.0f / fs_);
        modLp_ += preAlpha * (outLow - modLp_);
        const float modHigh = outLow - modLp_;
        if (!retro_) {
            const float modernShelf = 1.18f + 0.42f * dl + 0.35f * tbMorph_ + 0.30f * korgMorph_ + 0.25f * talkerMorph_;
            outPre = outLow + modernShelf * modHigh;
            return;
        }
        const float chipTilt = (g >= 0.9999f) ? 0.65f : (0.65f * g + (0.48f * s + 0.68f * (1.0f - s)) * (1.0f - g));
        const float retroBoost = (1.0f - m) * 1.95f + m * chipTilt;
        outPre = outLow + retroBoost * modHigh;
    }

    float computeKorgOpenTarget(float speechGate) const noexcept {
        if (speechGate <= 0.001f) return 0.0f;
        const float lowE = smooth2_[0] + smooth2_[1] + smooth2_[2] + smooth2_[3] + 1.0e-5f;
        const float midE = smooth2_[5] + smooth2_[6] + smooth2_[7] + smooth2_[8] + smooth2_[9];
        const float vowelOpen = std::clamp(midE / (1.35f * lowE), 0.0f, 1.0f);
        // GEG sweeps from 0.0 ([o]) toward 0.82..1.0 ([a]) over ~52 ms on every voiced shout
        return speechGate * (0.82f + 0.18f * vowelOpen);
    }

    float computePrimarySlew(bool bypassHold, float m, float s) const noexcept {
        if (!retro_) return bypassHold ? fastSlewCoef_ : slewCoef_;
        const float targetChipSlew = (s <= 0.0001f) ? chipSlewCoef_ : (chipSlewCoef_ + s * (coolSlewCoef_ - chipSlewCoef_));
        return slewCoef_ + m * (targetChipSlew - slewCoef_);
    }

    float applyBandCompander(int k, float envGain, float m, float g, float t, float s, float dl) const noexcept {
        if (envGain <= 1.0e-5f) return envGain;
        if (!retro_) {
            float modEnv = envGain;
            if (k >= 5) {
                // Universal upward formant compander lifts quiet F2/F3 vowels across Modern / Talkbox / Korg / Talker
                const float compAmt = std::max({0.55f, dl, 0.80f * tbMorph_, 0.75f * korgMorph_, 0.85f * talkerMorph_});
                const float comp = (envGain / (1.0f + 2.1f * envGain)) * 1.44f;
                modEnv = (1.0f - compAmt) * envGain + compAmt * comp;
            } else if (dl > 0.0001f && k >= 1) {
                const float vocalFund = std::max({smooth2_[0], smooth2_[1], smooth2_[2], smooth2_[3]});
                modEnv = (1.0f - dl) * envGain + dl * std::max(envGain, 0.72f * vocalFund);
            }
            return modEnv;
        }
        if (k < 3 && m > 0.0001f && t < 0.9999f) {
            const float gate = envGain / (envGain + 0.0018f);
            const float lowDrive = 1.35f + 0.16f * s;
            const float lowComp = 2.6f + 0.40f * s;
            const float openLowGain = gate * (envGain / (1.0f + lowComp * envGain)) * lowDrive;
            const float blendedLow = (1.0f - t) * openLowGain + t * envGain;
            return (m >= 0.9999f) ? blendedLow : ((1.0f - m) * envGain + m * blendedLow);
        }
        if (k < 3) return envGain;
        float effEnv = envGain;
        if (m > 0.0001f && t < 0.9999f) {
            // Speech-LSI fixed resonator floor keeps dark vowels ([o]/[u]) articulate under 24 dB/oct skirts
            const float vowelEnv = std::max({smooth2_[3], smooth2_[4], smooth2_[5], smooth2_[6]});
            if (k == 5 && s < 0.9999f) {
                effEnv = std::max(envGain, 0.56f * (1.0f - s) * (1.0f - t) * vowelEnv);
            } else if (k >= 10 && k <= 13) {
                const float f34Floor = ((k >= 11) ? (0.42f - 0.06f * s) : (0.42f - 0.18f * s)) * (1.0f - t) * vowelEnv;
                effEnv = std::max(envGain, f34Floor);
            }
        }
        const float retroGain = (k >= 4) ? ((effEnv / (1.0f + 2.8f * effEnv)) * 1.45f) : effEnv;
        if (m <= 0.0001f) return retroGain;
        const float gate = effEnv / (effEnv + 0.0018f);
        const float compSlope = (g >= 0.9999f) ? 3.1f : (2.6f + 0.5f * g);
        const float chipGain = gate * (effEnv / (1.0f + compSlope * effEnv)) * 1.65f;
        return (m >= 0.9999f) ? chipGain : ((1.0f - m) * retroGain + m * chipGain);
    }

    float computeBandWeight(int k, float m, float t, float s, float dl, float korg) const noexcept {
        const auto ku = static_cast<std::size_t>(k);
        if (retro_) {
            const float openW = (1.0f - s) * kOpenChipWeights[ku] + s * kCoolBassChipWeights[ku];
            const float chipW = (1.0f - t) * openW + t * kSpeechChipWeights[ku];
            return (1.0f - m) * kRetroWeights[ku] + m * chipW;
        }
        float modW = (1.0f - dl) * kModernWeights[ku] + dl * kDigitalLoveWeights[ku];
        if (tbMorph_ > 0.0001f) {
            const float tbRatio = fmMorph_ / std::max(tbMorph_, 1.0e-5f);
            const float targetTbW = (1.0f - tbRatio) * kDanceFloorWeights[ku] + tbRatio * kDx100TalkboxWeights[ku];
            modW = (1.0f - tbMorph_) * modW + tbMorph_ * targetTbW;
        }
        if (korg > 0.0001f) {
            modW = (1.0f - korg) * modW + korg * kKorgRydeenWeights[ku];
        }
        if (talkerMorph_ > 0.0001f) {
            modW = (1.0f - talkerMorph_) * modW + talkerMorph_ * kTalkerWeights[ku];
        }
        return modW;
    }

    float selectBandCarrier(int k, float carrierVoiced, float tubeCar, float korgCar,
                            float carrierNoise, float uv) const noexcept {
        float voicedSrc = carrierVoiced;
        if (korgMorph_ > 0.0001f && !retro_) {
            voicedSrc = (k < 11) ? korgCar : ((1.0f - 0.35f * korgMorph_) * korgCar + 0.35f * korgMorph_ * carrierVoiced);
        } else if (tbMorph_ > 0.0001f && !retro_) {
            voicedSrc = (k < 11) ? tubeCar : ((1.0f - 0.50f * tbMorph_) * tubeCar + 0.50f * tbMorph_ * carrierVoiced);
        }
        if (uv <= 0.0001f) return voicedSrc;
        // Band-split V/UV excitation: Bands 0..8 preserve voiced F0 lock; Bands 9..15 inject crisp sibilant noise
        if (k < 9) return (1.0f - 0.22f * uv) * voicedSrc + 0.20f * uv * carrierNoise;
        return (1.0f - 0.82f * uv) * voicedSrc + 0.96f * uv * carrierNoise;
    }

    float saturateBand(float band, float m, float g) const noexcept {
        if (tbMorph_ > 0.0001f && !retro_) {
            const float vcaSat = band / (1.0f + 0.36f * std::fabs(band)) * 1.14f;
            return (1.0f - tbMorph_) * band + tbMorph_ * vcaSat;
        }
        if (!retro_) {
            // Subtle Roland BA662A OTA differential-pair soft rounding
            return band / (1.0f + 0.08f * std::fabs(band));
        }
        const float satCoeff = (g >= 0.9999f) ? (0.50f + 0.18f * m) : ((1.0f - m) * 0.50f + m * (0.22f + 0.46f * g));
        return band / (1.0f + satCoeff * std::fabs(band));
    }

    float postProcessRetro(float result, float carrierSub, float envWeightedSum,
                           float m, float g, float t, float s) noexcept {
        // Keep all filter chains warm so automating across chorus=0.01, resonance=11.0, or formant=-0.1 never clicks.
        const float rPres = retroPresence_.bandpassNorm(result);
        const float retroOut = retroLp_.lowpass(result + 0.38f * rPres) * 0.84f;
        const float openFiltered = openLp_.lowpass(openHp_.highpass(result));
        const float subRes = subChestBp_.bandpassNorm(carrierSub) * 1.25f + subChestLp_.lowpass(carrierSub) * 0.95f;
        const float coolEdge = coolPresence_.bandpassNorm(result);
        const float coolTop = coolLp_.lowpass(result + 0.72f * coolEdge);
        const float hp = chipHp_.highpass(result);
        const float cPres = chipPresence_.bandpassNorm(hp);
        if (m <= 0.0001f) {
            (void)chipLp_.lowpass(hp + 0.52f * cPres);
            (void)openFiltered;
            (void)subRes;
            (void)coolTop;
            return retroOut;
        }
        float tubeOut = 0.0f;
        if (g >= 0.9999f) {
            tubeOut = chipLp_.lowpass(hp + 0.52f * cPres) * 0.92f;
        } else {
            const float agc = 1.18f / std::sqrt(1.0f + 0.55f * (1.0f - g) * envWeightedSum * envWeightedSum);
            const float rawChip = chipLp_.lowpass(hp + (0.42f + 0.10f * g) * cPres) * ((1.0f - g) * 0.84f * agc + 0.92f * g);
            tubeOut = rawChip / std::sqrt(1.0f + (0.35f * (1.0f - g)) * rawChip * rawChip);
        }
        if (t >= 0.9999f) {
            return (m >= 0.9999f) ? tubeOut : ((1.0f - m) * retroOut + m * tubeOut);
        }
        float openOut = 0.0f;
        if (s <= 0.0001f) {
            const float openAgc = 1.32f / std::sqrt(1.0f + 0.48f * (1.0f - g) * envWeightedSum * envWeightedSum);
            const float rawOpen = openFiltered * ((1.0f - g) * 0.88f * openAgc + 0.90f * g);
            openOut = rawOpen / std::sqrt(1.0f + (0.30f * (1.0f - g)) * rawOpen * rawOpen);
        } else {
            const float lowEnv = std::max({smooth2_[0], smooth2_[1], 0.82f * smooth2_[2], 0.58f * smooth2_[3]});
            const float lowGate = lowEnv / (lowEnv + 0.0016f);
            const float chestEnv = lowGate * (lowEnv / (1.0f + 4.2f * lowEnv));
            const float subChestOut = subRes * chestEnv * 8.8f;
            const float effEnvSum = envWeightedSum + 1.2f * s * chestEnv;
            const float blendedBody = (1.0f - s) * openFiltered + s * (0.94f * coolTop + subChestOut);
            const float openAgc = (1.32f - 0.10f * s) / std::sqrt(1.0f + (0.48f + 0.18f * s) * (1.0f - g) * effEnvSum * effEnvSum);
            const float rawOpen = blendedBody * ((1.0f - g) * 0.88f * openAgc + 0.90f * g);
            openOut = rawOpen / std::sqrt(1.0f + (0.30f * (1.0f - g)) * rawOpen * rawOpen);
        }
        const float chipOut = (1.0f - t) * openOut + t * tubeOut;
        return (m >= 0.9999f) ? chipOut : ((1.0f - m) * retroOut + m * chipOut);
    }

    void followEnvelope(int k, float rectified) noexcept {
        if (freeze_) return;
        const bool chipMode = retro_ && drySpeechChip_;
        float& e = env_[k];
        if (rectified > e) {
            const float atk = (k >= 10) ? fastAttackCoef_ : attackCoef_;
            e = rectified + atk * (e - rectified);
            const int modernHold = (k < 4) ? lowHoldSamples_ : holdSamples_;
            holdCount_[k] = chipMode ? chipHoldSamples_ : (retro_ ? retroHoldSamples_ : modernHold);
            return;
        }
        if (holdCount_[k] > 0) {
            --holdCount_[k];
            return;
        }
        const float modernRel = (k < 4) ? lowReleaseCoef_ : releaseCoef_;
        const float rel = chipMode ? chipReleaseCoef_ : (retro_ ? retroReleaseCoef_ : modernRel);
        e = rectified + rel * (e - rectified);
        if (chipMode && e < 0.0022f) {
            e *= 0.78f;
        } else if (retro_ && e < 0.0008f) {
            e *= 0.90f;
        } else if (!retro_ && e < 0.0018f) {
            e *= 0.94f;
        }
    }

    void controlTick() noexcept {
        qSmooth_ += paramCoef_ * (qTarget_ - qSmooth_);
        formantSmooth_ += paramCoef_ * (formantTarget_ - formantSmooth_);
        updateSynthesis(false);
        for (int k = 0; k < kBands; ++k) {
            analysis_[k].flush();
            synthesis_[k].flush();
            env_[k] = flushDenormal(env_[k]);
            smooth_[k] = flushDenormal(smooth_[k]);
            smooth2_[k] = flushDenormal(smooth2_[k]);
        }
        modLp_ = flushDenormal(modLp_);
        modAgcEnv_ = flushDenormal(modAgcEnv_);
        retroPresence_.flush();
        retroLp_.flush();
        chipHp_.flush();
        chipPresence_.flush();
        chipLp_.flush();
        openHp_.flush();
        openLp_.flush();
        subChestBp_.flush();
        subChestLp_.flush();
        coolPresence_.flush();
        coolLp_.flush();
        nuvoSibHpf_.flush();
        carDiffPrev_ = flushDenormal(carDiffPrev_);
        tubeModel_.flush();
        korgRes_.flush();
    }

    void updateSynthesis(bool force) noexcept {
        const bool changed = std::fabs(qSmooth_ - qApplied_) > 1.0e-4f ||
                             std::fabs(formantSmooth_ - formantApplied_) > 1.0e-4f ||
                             std::fabs(chipMorph_ - morphApplied_) > 1.0e-4f ||
                             std::fabs(chipTube_ - tubeApplied_) > 1.0e-4f ||
                             std::fabs(chipSub_ - subApplied_) > 1.0e-4f;
        if (!force && !changed) return;
        qApplied_ = qSmooth_;
        formantApplied_ = formantSmooth_;
        morphApplied_ = chipMorph_;
        tubeApplied_ = chipTube_;
        subApplied_ = chipSub_;
        const float shift = std::exp2(formantApplied_ / 12.0f);
        const float tubeScale = 1.22f + 0.13f * morphApplied_;
        const float openScale = (subApplied_ <= 0.0001f) ? 1.0f : (1.0f + 0.12f * subApplied_);
        const float qScale = (tubeApplied_ >= 0.9999f)
                                 ? tubeScale
                                 : ((1.0f - morphApplied_) * 1.15f + morphApplied_ * (openScale + (tubeScale - openScale) * tubeApplied_));
        const float synthQ = retro_ ? std::clamp(qApplied_ * qScale, 3.0f, 22.0f)
                                    : std::clamp(0.76f * qApplied_, 2.4f, 14.5f);
        for (int k = 0; k < kBands; ++k) {
            synthesis_[k].setCoefficients(bandCenter(k) * shift, synthQ, fs_);
        }
        bandGain_ = kOutputGain * std::pow(qApplied_ / 10.0f, kQCompExponent);
    }

    void updateTalkboxMorph() noexcept {
        tbMorph_ = std::max(dfMorph_, fmMorph_);
        tubeModel_.setTalkboxMorph(tbMorph_);
    }

    float fs_ = 48000.0f;
    float attackCoef_ = 0.0f, fastAttackCoef_ = 0.0f, releaseCoef_ = 0.0f, lowReleaseCoef_ = 0.0f;
    float retroReleaseCoef_ = 0.0f, chipReleaseCoef_ = 0.0f;
    float slewCoef_ = 1.0f, fastSlewCoef_ = 1.0f, chipSlewCoef_ = 1.0f, coolSlewCoef_ = 1.0f, paramCoef_ = 1.0f;
    float agcAtkCoef_ = 0.99f, agcRelCoef_ = 0.999f;
    int holdSamples_ = 0, lowHoldSamples_ = 0, retroHoldSamples_ = 0, chipHoldSamples_ = 0;
    float modLp_ = 0.0f, modAgcEnv_ = 0.0f;
    std::array<CascadedBandpass, kBands> analysis_{}, synthesis_{};
    CytomicSVF retroPresence_{}, retroLp_{};
    CytomicSVF chipHp_{}, chipPresence_{}, chipLp_{};
    CytomicSVF openHp_{}, openLp_{};
    CytomicSVF subChestBp_{}, subChestLp_{}, coolPresence_{}, coolLp_{}, mouthLp_{}, nuvoSibHpf_{};
    TalkboxTubeModel tubeModel_{};
    KorgPs3100Resonator korgRes_{};
    LpcVocalTract lpcTract_{};
    LpcVocalTract talkerTract_{};
    bool retro_ = false;
    bool drySpeechChip_ = false;
    float chipMorph_ = 0.0f;
    float chipGrit_ = 1.0f;
    float chipTube_ = 1.0f;
    float chipSub_ = 0.0f;
    float votraxMorph_ = 0.0f;
    float mouthCutSmooth_ = 2400.0f;
    float carDiffPrev_ = 0.0f;
    float dlMorph_ = 0.0f;
    float dfMorph_ = 0.0f;
    float fmMorph_ = 0.0f;
    float tbMorph_ = 0.0f;
    float korgMorph_ = 0.0f;
    float talkerMorph_ = 0.0f;
    bool freeze_ = false;
    bool sampledFrame_ = false;
    std::array<float, kBands> env_{}, held_{}, smooth_{}, smooth2_{};
    std::array<int, kBands> holdCount_{};
    int controlCounter_ = 0;
    float shPhase_ = 1.0f;
    float dataRate_ = 40.0f;
    float qTarget_ = 10.0f, qSmooth_ = 10.0f, qApplied_ = -1.0f;
    float formantTarget_ = 0.0f, formantSmooth_ = 0.0f, formantApplied_ = 99.0f;
    float morphApplied_ = -1.0f, tubeApplied_ = -1.0f, subApplied_ = -1.0f;
    float bandGain_ = kOutputGain;
};

}  // namespace robovox
