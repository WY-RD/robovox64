// ROBOVOX-64 v2.0 Layer 4: Shared Post-Character Chain (Consonant Bleed -> DAC Crush -> BBD Chorus -> Gain/Clip).
// Pure C++20 header-only, zero heap allocation, bit-exact compatible with v1.1.0/v1.2.0 mono path.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>

#include "ResidualMatchFilter16.h"
#include "VoiceAnalysisBus.h"

namespace robovox {

struct EngineOutput {
    float left = 0.0f;
    float right = 0.0f;
    bool isStereo = false;
    float bleedScale = 1.0f;
    float chipMorphForBleed = 0.0f;
    bool bypassPostCrush = false;
    float activePitchMidi = 48.0f;
    std::array<float, 16> bandMeters{};
};

class PostCharacterChain {
public:
    static float dbToGain(float db) noexcept { return std::pow(10.0f, db / 20.0f); }

    void prepare(float sampleRate) noexcept {
        const float fs = std::clamp(sampleRate, 8000.0f, 384000.0f);
        consonantHpf_.prepare(fs);
        crusher_.prepare(fs);
        chorus_.prepare(fs);
        residualEq_.prepare(fs);
        mixSmooth_.setTime(0.01f, fs);
        gainSmooth_.setTime(0.01f, fs);
        consonantSmooth_.setTime(0.01f, fs);
    }

    void reset(const RobovoxParams& params, float loudnessTrimDb) noexcept {
        consonantHpf_.reset();
        crusher_.reset();
        chorus_.reset();
        residualEq_.reset();
        mixSmooth_.snap(params.mix);
        gainTarget_ = dbToGain(params.output + loudnessTrimDb);
        gainSmooth_.snap(gainTarget_);
        consonantSmooth_.snap(params.consonant);
    }

    void setResidualEq16(const std::array<float, 16>& gainsDb) noexcept {
        residualEq_.setGainsDb(gainsDb);
    }
    const std::array<float, 16>& residualEq16() const noexcept { return residualEq_.gainsDb(); }

    void setParams(const RobovoxParams& params, float loudnessTrimDb) noexcept {
        crusher_.setAmount(params.crush);
        chorus_.setAmount(params.chorus);
        gainTarget_ = dbToGain(params.output + loudnessTrimDb);
    }

    void setLoudnessTrimDb(const RobovoxParams& params, float loudnessTrimDb) noexcept {
        gainTarget_ = dbToGain(params.output + loudnessTrimDb);
    }

    void configureLegacyMorphs(float chip, float grit, float sub, float dl, float tb,
                               float korg, float talker, float vocalist, bool retro, bool drySpeechChip) noexcept {
        crusher_.setRetro(retro);
        crusher_.setDrySpeechChip(drySpeechChip);
        crusher_.setChipMorph(chip);
        crusher_.setChipGrit(grit);
        crusher_.setChipSub(sub);
        crusher_.setDigitalLove(dl);
        crusher_.setTalkboxMorph(tb);
        crusher_.setKorgMorph(korg);
        chorus_.setKorgMorph(korg);
        crusher_.setTalkerMorph(talker);
        crusher_.setVocalistMorph(vocalist);
    }

    void configureDirectMode(bool retro) noexcept {
        crusher_.setRetro(retro);
        crusher_.setDrySpeechChip(false);
        crusher_.setChipMorph(0.0f);
        crusher_.setChipGrit(0.0f);
        crusher_.setChipSub(0.0f);
        crusher_.setDigitalLove(0.0f);
        crusher_.setTalkboxMorph(0.0f);
        crusher_.setKorgMorph(0.0f);
        chorus_.setKorgMorph(0.0f);
        crusher_.setTalkerMorph(0.0f);
        crusher_.setVocalistMorph(0.0f);
    }

    float tickConsonant(float targetConsonant) noexcept {
        return consonantSmooth_.tick(targetConsonant);
    }

    void tick(const VoiceAnalysisFrame& frame, const RobovoxParams& params, const EngineOutput& engOut,
              float& outL, float& outR) noexcept {
        const float hpCons = consonantHpf_.tick(frame.drySample);
        const float rawBleed = hpCons * frame.consGate * frame.consParam * engOut.bleedScale;
        const float bleed = rawBleed / (1.0f + 2.2f * std::fabs(rawBleed));

        const float mix = mixSmooth_.tick(params.mix);
        const float postBleedRatio = 0.5f * (1.0f - engOut.chipMorphForBleed);
        const float preBleedRatio = 1.0f - postBleedRatio;

        float l = 0.0f;
        float r = 0.0f;
        if (!engOut.isStereo) {
            const float preCrush = (engOut.left + preBleedRatio * bleed) * mix + frame.drySample * (1.0f - mix);
            const float crushed = engOut.bypassPostCrush ? preCrush : crusher_.tick(preCrush);
            const float postCrush = crushed + postBleedRatio * bleed * mix;
            chorus_.tick(postCrush, l, r);
        } else {
            const float monoMid = 0.5f * (engOut.left + engOut.right);
            const float sideDiff = 0.5f * (engOut.left - engOut.right);
            const float preCrush = (monoMid + preBleedRatio * bleed) * mix + frame.drySample * (1.0f - mix);
            const float crushed = engOut.bypassPostCrush ? preCrush : crusher_.tick(preCrush);
            const float postCrush = crushed + postBleedRatio * bleed * mix;
            chorus_.tick(postCrush, l, r);
            l += sideDiff * mix;
            r -= sideDiff * mix;
        }

        residualEq_.tickStereo(l, r);

        const float gain = gainSmooth_.tick(gainTarget_);
        outL = std::isfinite(l) ? std::tanh(l * gain) : 0.0f;
        outR = std::isfinite(r) ? std::tanh(r * gain) : 0.0f;
    }

    void flush() noexcept {
        consonantHpf_.flush();
        crusher_.flush();
        chorus_.flush();
        residualEq_.flush();
    }

private:
    ConsonantFilter consonantHpf_;
    BitCrusher crusher_;
    StereoChorus chorus_;
    ResidualMatchFilter16 residualEq_;
    OnePole mixSmooth_, gainSmooth_, consonantSmooth_;
    float gainTarget_ = 1.0f;
};

}  // namespace robovox
