// ROBOVOX-64 v2.0 Layer 3 Engine: SamplingGlitchEngine (Carrier-less micro-loop, freeze & Euclidean stutter).
// Pure C++20 header-only, zero heap allocation, no CarrierSynth dependency.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

#include "../CytomicSVF.h"
#include "../core/PostCharacterChain.h"
#include "../core/VoiceAnalysisBus.h"

namespace robovox {

class SamplingGlitchEngine {
public:
    static constexpr int kBufSize = 16384;  // ~341 ms @ 48 kHz
    static constexpr int kBufMask = kBufSize - 1;
    static constexpr int kMaxMidiVoices = 4;

    void prepare(float sampleRate, int /*latencySamples*/) noexcept {
        fs_ = std::clamp(sampleRate, 8000.0f, 384000.0f);
        formantBp_.setCoefficients(1200.0f, 2.2f, fs_);
        gateSmooth_.setTime(0.004f, fs_);
        meterSmooth_.setTime(0.015f, fs_);
        pitchSmooth_.setTime(0.006f, fs_);
        resetState();
    }

    void reset(const RobovoxParams& params, ScaleConfig scaleCfg) noexcept {
        resetState();
        updateTargets(params, scaleCfg, VoiceAnalysisBus::kRestNote, VoiceAnalysisBus::kRestNote, true);
    }

    void setParams(const RobovoxParams& params, ScaleConfig scaleCfg, float pitchMidi, float pitchQuant,
                   std::uint64_t clock) noexcept {
        updateTargets(params, scaleCfg, pitchMidi, pitchQuant, clock == 0);
    }

    void onMidiEvent(const VoiceMidiEvent& e) noexcept {
        if (e.kind == VoiceMidiEvent::Kind::On) {
            addMidiNote(e.note);
        } else if (e.kind == VoiceMidiEvent::Kind::Off) {
            removeMidiNote(e.note);
        } else if (e.kind == VoiceMidiEvent::Kind::AllOff) {
            for (auto& v : midiVoices_) v.active = false;
        } else if (e.kind == VoiceMidiEvent::Kind::PitchBend) {
            pitchBend_ = std::clamp(e.value, -12.0f, 12.0f);
        } else if (e.kind == VoiceMidiEvent::Kind::ModWheel) {
            vibratoDepth_ = std::clamp(e.value, 0.0f, 1.0f);
        } else if (e.kind == VoiceMidiEvent::Kind::Sustain) {
            freeze_ = (e.note != 0);
        }
    }

    EngineOutput tick(const VoiceAnalysisFrame& frame, const RobovoxParams& params, ScaleConfig scaleCfg) noexcept {
        if (frame.pitchFrameUpdated) {
            updateTargets(params, scaleCfg, frame.pitchMidi, frame.pitchQuant, frame.pitchOnset);
        }
        if (!freeze_) {
            ring_[static_cast<std::size_t>(writePos_ & kBufMask)] = frame.drySample;
            ++writePos_;
        }

        if (frame.syllableOnset) {
            stepPhase_ = 0.0f;
            euclidStep_ = 0;
        }

        // STEP RATE (10..200 Hz) drives Euclidean rhythmic stutter clock (2.5 Hz .. 28 Hz).
        const float rateNorm = std::clamp((params.datarate - 10.0f) / 190.0f, 0.0f, 1.0f);
        const float stutterHz = 2.5f + 25.5f * rateNorm;
        stepPhase_ += stutterHz / fs_;
        if (stepPhase_ >= 1.0f) {
            stepPhase_ -= std::floor(stepPhase_);
            euclidStep_ = (euclidStep_ + 1) & 7;
            retriggerGrain();
        }

        const float vibSt = 0.25f * vibratoDepth_ * std::sin(2.0f * kPi * vibPhase_);
        vibPhase_ += 5.8f / fs_;
        if (vibPhase_ >= 1.0f) vibPhase_ -= 1.0f;

        const float grainSpeed = std::clamp(std::exp2(params.formant / 12.0f), 0.5f, 2.0f);
        const float edgeNorm = std::clamp((params.resonance - 3.0f) / 15.0f, 0.0f, 1.0f);
        const float bpFreq = std::clamp(780.0f * grainSpeed + 950.0f * edgeNorm, 240.0f, 0.42f * fs_);
        formantBp_.setCoefficients(bpFreq, 1.2f + 2.8f * edgeNorm, fs_);

        const bool manual = (params.mode == Mode::Manual);
        float wet = 0.0f;
        float activeMidi = autoPitch_;
        if (!manual) {
            const float targetMidi = pitchSmooth_.tick(autoPitch_) + pitchBend_ + vibSt;
            activeMidi = targetMidi;
            wet = renderVoiceGrains(autoGrain_, targetMidi, grainSpeed);
        } else {
            int activeCount = 0;
            float sum = 0.0f;
            for (auto& mv : midiVoices_) {
                if (!mv.active) continue;
                ++activeCount;
                const float noteMidi = static_cast<float>(mv.note) + pitchBend_ + vibSt;
                sum += renderVoiceGrains(mv.grain, noteMidi, grainSpeed);
                activeMidi = noteMidi;
            }
            wet = activeCount > 0 ? (sum / std::sqrt(static_cast<float>(activeCount))) : 0.0f;
        }

        const bool euclidHit = (params.robot > 0.85f) ? true : kEuclid58[static_cast<std::size_t>(euclidStep_)];
        const float stutterMask = (params.datarate >= 190.0f || euclidHit) ? 1.0f : (0.18f * (1.0f - params.robot));
        const float gate = gateSmooth_.tick(stutterMask);
        const float shaped = (0.58f * wet + 0.55f * edgeNorm * formantBp_.bandpassNorm(wet)) * gate;
        const float outSample = std::tanh(shaped * 1.35f);
        const float env = meterSmooth_.tick(std::fabs(outSample));

        EngineOutput out;
        out.left = outSample;
        out.right = outSample;
        out.isStereo = false;
        out.bleedScale = 0.55f;
        out.activePitchMidi = activeMidi;
        for (int k = 0; k < 16; ++k) {
            const float stepHighlight = (k == euclidStep_ * 2) ? 1.25f : 0.80f;
            out.bandMeters[static_cast<std::size_t>(k)] = std::clamp(env * 2.5f * stepHighlight, 0.0f, 1.0f);
        }
        return out;
    }

    void flush() noexcept { formantBp_.flush(); }

private:
    struct GrainState {
        float phaseA = 0.0f;
        float phaseB = 0.5f;
        int anchorWrite = 0;
    };

    struct MidiVoice {
        bool active = false;
        int note = 60;
        std::uint64_t age = 0;
        GrainState grain{};
    };

    static constexpr std::array<bool, 8> kEuclid58{{true, false, true, true, false, true, true, false}};

    void resetState() noexcept {
        ring_.fill(0.0f);
        writePos_ = 0;
        stepPhase_ = 0.0f;
        euclidStep_ = 0;
        vibPhase_ = 0.0f;
        pitchBend_ = 0.0f;
        vibratoDepth_ = 0.0f;
        freeze_ = false;
        autoGrain_ = {};
        for (auto& mv : midiVoices_) mv = {};
        ageCounter_ = 0;
        formantBp_.reset();
        gateSmooth_.snap(1.0f);
        meterSmooth_.snap(0.0f);
        pitchSmooth_.snap(VoiceAnalysisBus::kRestNote);
    }

    void retriggerGrain() noexcept {
        const int anchor = writePos_ - 64;
        autoGrain_.anchorWrite = anchor;
        for (auto& mv : midiVoices_) {
            if (mv.active) mv.grain.anchorWrite = anchor;
        }
    }

    void addMidiNote(int note) noexcept {
        for (auto& v : midiVoices_) {
            if (v.active && v.note == note) {
                v.age = ++ageCounter_;
                return;
            }
        }
        MidiVoice* slot = &midiVoices_[0];
        for (auto& v : midiVoices_) {
            if (!v.active) {
                slot = &v;
                break;
            }
            if (v.age < slot->age) slot = &v;
        }
        slot->active = true;
        slot->note = note;
        slot->age = ++ageCounter_;
        slot->grain = {0.0f, 0.5f, writePos_ - 64};
    }

    void removeMidiNote(int note) noexcept {
        for (auto& v : midiVoices_) {
            if (v.active && v.note == note) v.active = false;
        }
    }

    void updateTargets(const RobovoxParams& params, ScaleConfig scaleCfg, float pitchMidi, float pitchQuant,
                       bool immediate) noexcept {
        const float snapBlend = std::clamp(params.robot / 0.50f, 0.0f, 1.0f);
        const float snapped = (scaleCfg.scale != ScaleId::AutoLegacy)
                                  ? ScaleQuantizer::snap(pitchQuant, scaleCfg.scale, scaleCfg.rootPc)
                                  : pitchQuant;
        autoPitch_ = (1.0f - snapBlend) * pitchMidi + snapBlend * snapped;
        if (params.robot > 0.88f) {
            const float lockAlpha = (params.robot - 0.88f) / 0.12f;
            autoPitch_ += lockAlpha * (VoiceAnalysisBus::kRestNote - autoPitch_);
        }
        if (immediate) pitchSmooth_.snap(autoPitch_);
    }

    float readRingLinear(float pos) const noexcept {
        const int i0 = static_cast<int>(std::floor(pos));
        const float frac = pos - static_cast<float>(i0);
        const float s0 = ring_[static_cast<std::size_t>(i0 & kBufMask)];
        const float s1 = ring_[static_cast<std::size_t>((i0 + 1) & kBufMask)];
        return s0 + frac * (s1 - s0);
    }

    float renderVoiceGrains(GrainState& g, float midiNote, float speed) const noexcept {
        const float hz = std::clamp(midiToHz(midiNote), 55.0f, 880.0f);
        const float loopLen = std::clamp(fs_ / hz, 32.0f, 2048.0f);
        const float inc = speed / loopLen;
        g.phaseA += inc;
        if (g.phaseA >= 1.0f) g.phaseA -= std::floor(g.phaseA);
        g.phaseB += inc;
        if (g.phaseB >= 1.0f) g.phaseB -= std::floor(g.phaseB);

        const float base = static_cast<float>(g.anchorWrite) - loopLen;
        const float winA = 0.5f - 0.5f * std::cos(2.0f * kPi * g.phaseA);
        const float winB = 0.5f - 0.5f * std::cos(2.0f * kPi * g.phaseB);
        const float sA = readRingLinear(base + g.phaseA * loopLen);
        const float sB = readRingLinear(base + g.phaseB * loopLen);
        return sA * winA + sB * winB;
    }

    float fs_ = 48000.0f;
    std::array<float, kBufSize> ring_{};
    int writePos_ = 0;
    float stepPhase_ = 0.0f;
    int euclidStep_ = 0;
    float vibPhase_ = 0.0f;
    float pitchBend_ = 0.0f;
    float vibratoDepth_ = 0.0f;
    bool freeze_ = false;
    float autoPitch_ = VoiceAnalysisBus::kRestNote;
    std::uint64_t ageCounter_ = 0;
    GrainState autoGrain_{};
    std::array<MidiVoice, kMaxMidiVoices> midiVoices_{};
    CytomicSVF formantBp_;
    OnePole gateSmooth_, meterSmooth_, pitchSmooth_;
};

}  // namespace robovox
