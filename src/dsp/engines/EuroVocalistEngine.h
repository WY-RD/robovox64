// ROBOVOX-64 v2.0 Layer 3 Engine: EuroVocalistEngine (Carrier-less direct 4-voice TD-PSOLA, zero vocoder overhead).
// Pure C++20 header-only, zero heap allocation, no CarrierSynth dependency.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>

#include "../EuroVocalist.h"
#include "../core/PostCharacterChain.h"
#include "../core/VoiceAnalysisBus.h"

namespace robovox {

class EuroVocalistEngine {
public:
    void prepare(float sampleRate, int /*latencySamples*/) noexcept {
        fs_ = std::clamp(sampleRate, 8000.0f, 384000.0f);
        vocalist_.prepare(fs_);
        meterSmooth_.setTime(0.015f, fs_);
    }

    void reset(const RobovoxParams& params, ScaleConfig scaleCfg) noexcept {
        vocalist_.reset();
        meterSmooth_.snap(0.0f);
        octaveShift_ = 0;
        vocalist_.setManual(params.mode == Mode::Manual);
        vocalist_.setParams(params.robot, params.resonance, params.datarate, params.formant, params.consonant);
        updateAutoTarget(params, scaleCfg, VoiceAnalysisBus::kRestNote, VoiceAnalysisBus::kRestNote, true);
    }

    void setAutoChordConfig(AutoChordConfig cfg) noexcept {
        chordCfg_ = cfg;
        if (chordCfg_.mode == AutoChordMode::Off) vocalist_.setAutoChordNotes(nullptr, 1);
    }

    void setHardTuneOptions(float retuneSpeedMs, bool formantPreserve) noexcept {
        vocalist_.setHardTuneOptions(retuneSpeedMs, formantPreserve);
    }

    void setParams(const RobovoxParams& params, ScaleConfig scaleCfg, float pitchMidi, float pitchQuant,
                   std::uint64_t clock) noexcept {
        vocalist_.setManual(params.mode == Mode::Manual);
        vocalist_.setParams(params.robot, params.resonance, params.datarate, params.formant, params.consonant);
        updateAutoTarget(params, scaleCfg, pitchMidi, pitchQuant, clock == 0);
    }

    void onMidiEvent(const VoiceMidiEvent& e) noexcept {
        if (e.kind == VoiceMidiEvent::Kind::On) vocalist_.noteOn(e.note);
        else if (e.kind == VoiceMidiEvent::Kind::Off) vocalist_.noteOff(e.note);
        else if (e.kind == VoiceMidiEvent::Kind::AllOff) vocalist_.allNotesOff();
        else if (e.kind == VoiceMidiEvent::Kind::PitchBend) vocalist_.setPitchBendSemitones(e.value);
        else if (e.kind == VoiceMidiEvent::Kind::ModWheel) vocalist_.setVibratoDepth(e.value);
    }

    EngineOutput tick(const VoiceAnalysisFrame& frame, const RobovoxParams& params, ScaleConfig scaleCfg) noexcept {
        if (frame.pitchFrameUpdated) {
            updateAutoTarget(params, scaleCfg, frame.pitchMidi, frame.pitchQuant, frame.pitchOnset);
        }
        vocalist_.pushInput(frame.drySample, frame.f0Hz, frame.pitchValid, frame.fricative);
        const float vocOut = vocalist_.processOutput();
        const float env = meterSmooth_.tick(std::fabs(vocOut));

        EngineOutput out;
        out.left = vocOut;
        out.right = vocOut;
        out.isStereo = false;
        out.bleedScale = (params.mode == Mode::Manual) ? 0.0f : 0.28f;
        out.activePitchMidi = vocalist_.currentAutoPitch();
        for (int k = 0; k < 16; ++k) {
            const float bell = 1.0f - 0.045f * std::fabs(static_cast<float>(k) - 6.5f);
            out.bandMeters[static_cast<std::size_t>(k)] = std::clamp(env * 2.4f * bell, 0.0f, 1.0f);
        }
        return out;
    }

    void flush() noexcept { vocalist_.flush(); }

private:
    void updateAutoTarget(const RobovoxParams& params, ScaleConfig scaleCfg, float pitchMidi, float pitchQuant,
                          bool immediate) noexcept {
        const float r = params.robot;
        const float snapBlend = std::clamp(r / 0.50f, 0.0f, 1.0f);
        float folded = (scaleCfg.octaveGravity > 0.01f)
                           ? ScaleQuantizer::applyOctaveGravity(pitchQuant, scaleCfg.targetMedianMidi,
                                                                  scaleCfg.octaveGravity, octaveShift_)
                           : pitchQuant;
        if (scaleCfg.octaveGravity <= 0.01f) {
            while (folded < 49.5f) folded += 12.0f;
            while (folded > 69.0f) folded -= 12.0f;
        }
        static constexpr std::array<int, 7> kGMinor{{0, 2, 3, 5, 7, 9, 10}};
        const float snapped = (scaleCfg.scale != ScaleId::AutoLegacy)
                                  ? ScaleQuantizer::snapConfig(folded, scaleCfg)
                                  : ScaleQuantizer::snapToScale(folded, kGMinor.data(), static_cast<int>(kGMinor.size()), 2);
        const float collapse = std::clamp((r - 0.94f) / 0.06f, 0.0f, 1.0f);
        const float target = (1.0f - snapBlend) * pitchMidi + snapBlend * (snapped + collapse * (58.0f - snapped));
        if (chordCfg_.mode != AutoChordMode::Off && params.mode == Mode::Auto) {
            std::array<float, 4> chordNotes{};
            const int n = AutoChordHarmonizer::buildVoicing(target, scaleCfg, chordCfg_, chordNotes);
            vocalist_.setAutoChordNotes(chordNotes.data(), n);
        } else {
            vocalist_.setAutoChordNotes(nullptr, 1);
        }
        vocalist_.setAutoTarget(target, immediate);
    }

    float fs_ = 48000.0f;
    EuroVocalist vocalist_;
    OnePole meterSmooth_;
    AutoChordConfig chordCfg_{};
    int octaveShift_ = 0;
};

}  // namespace robovox
