// ROBOVOX-64 v3.1 Layer 3 Engine: KeroTune97Engine (Early 1997-2001 Antares Auto-Tune / ATR-1 "Kero Voice").
// Features: raw normalized autocorrelation F0 (no 3-tap median, no 0.6-st hysteresis),
// ratio^1.0 formant-coupled resampling, 0 ms instant snap retuning, zero forced octave folding, clean vocal pass.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

#include "../KeroTune97.h"
#include "../core/PostCharacterChain.h"
#include "../core/VoiceAnalysisBus.h"

namespace robovox {

class KeroTune97Engine {
public:
    void prepare(float sampleRate, int /*latencySamples*/) noexcept {
        fs_ = std::clamp(sampleRate, 8000.0f, 384000.0f);
        tracker_.prepare(fs_);
        shifter_.prepare(fs_);
        meterSmooth_.setTime(0.015f, fs_);
        resetState();
    }

    void reset(const RobovoxParams& params, ScaleConfig scaleCfg) noexcept {
        resetState();
        scaleCfg_ = scaleCfg;
        applyParams(params);
    }

    void setHardTuneOptions(float retuneSpeedMs, bool formantPreserve) noexcept {
        retuneOverrideMs_ = (retuneSpeedMs >= 0.0f) ? std::clamp(retuneSpeedMs, 0.0f, 80.0f) : -1.0f;
        formantPreserve_ = formantPreserve;
    }

    void setParams(const RobovoxParams& params, ScaleConfig scaleCfg, float /*pitchMidi*/, float /*pitchQuant*/,
                   std::uint64_t /*clock*/) noexcept {
        scaleCfg_ = scaleCfg;
        applyParams(params);
    }

    void onMidiEvent(const VoiceMidiEvent& e) noexcept {
        if (e.kind == VoiceMidiEvent::Kind::On && e.note >= 0 && e.note <= 127) {
            heldNotes_[static_cast<std::size_t>(e.note >> 5)] |= (1u << (e.note & 31));
            lastMidiNote_ = static_cast<float>(e.note);
            hasHeldMidi_ = true;
        } else if (e.kind == VoiceMidiEvent::Kind::Off && e.note >= 0 && e.note <= 127) {
            heldNotes_[static_cast<std::size_t>(e.note >> 5)] &= ~(1u << (e.note & 31));
            refreshHeldMidiFlag();
        } else if (e.kind == VoiceMidiEvent::Kind::AllOff) {
            heldNotes_.fill(0u);
            hasHeldMidi_ = false;
        } else if (e.kind == VoiceMidiEvent::Kind::PitchBend) {
            pitchBendSemitones_ = e.value;
        }
    }

    EngineOutput tick(const VoiceAnalysisFrame& frame, const RobovoxParams& params, ScaleConfig scaleCfg) noexcept {
        scaleCfg_ = scaleCfg;
        applyParams(params);

        const float tracking01 = std::clamp((params.datarate - 10.0f) / 190.0f, 0.0f, 1.0f);
        if (tracker_.push(frame.drySample, tracking01)) {
            updateQuantizedTarget(params);
        }

        const float retuneMs = computeRetuneMs(params);
        const float res01 = std::clamp((params.resonance - 3.0f) / 11.0f, 0.0f, 1.0f);
        const float formantAlpha = formantPreserve_ ? 0.0f : std::clamp(0.60f + 0.40f * res01, 0.60f, 1.0f);
        const float spliceBite01 = std::clamp((params.resonance - 3.0f) / 15.0f, 0.0f, 1.0f);

        float activeMidi = targetMidi_;
        const float shifted = shifter_.processSample(
            frame.drySample,
            tracker_.f0Hz(),
            tracker_.isVoiced(),
            frame.fricative,
            targetMidi_ + pitchBendSemitones_,
            retuneMs,
            formantAlpha,
            params.formant,
            spliceBite01,
            params.consonant,
            activeMidi);

        const float env = meterSmooth_.tick(std::fabs(shifted));
        EngineOutput out;
        out.left = shifted;
        out.right = shifted;
        out.isStereo = false;
        out.bleedScale = params.consonant * 0.18f;
        out.activePitchMidi = activeMidi;
        for (int k = 0; k < 16; ++k) {
            const float tilt = 1.0f - 0.035f * std::fabs(static_cast<float>(k) - 7.5f);
            out.bandMeters[static_cast<std::size_t>(k)] = std::clamp(env * 2.6f * tilt, 0.0f, 1.0f);
        }
        return out;
    }

    void flush() noexcept {}

private:
    void resetState() noexcept {
        tracker_.reset();
        shifter_.reset();
        meterSmooth_.snap(0.0f);
        heldNotes_.fill(0u);
        hasHeldMidi_ = false;
        lastMidiNote_ = 60.0f;
        pitchBendSemitones_ = 0.0f;
        octaveShift_ = 0;
        targetMidi_ = 60.0f;
    }

    void applyParams(const RobovoxParams& params) noexcept {
        if (params.mode == Mode::Manual && hasHeldMidi_) {
            targetMidi_ = lastMidiNote_;
        }
    }

    float computeRetuneMs(const RobovoxParams& params) const noexcept {
        if (retuneOverrideMs_ >= 0.0f) return retuneOverrideMs_;
        if (params.robot >= 0.92f) return 0.0f;
        const float norm = 1.0f - std::clamp(params.robot / 0.92f, 0.0f, 1.0f);
        return 80.0f * std::pow(norm, 2.2f);
    }

    void updateQuantizedTarget(const RobovoxParams& params) noexcept {
        if (params.mode == Mode::Manual && hasHeldMidi_) {
            targetMidi_ = lastMidiNote_;
            return;
        }
        if (!tracker_.isVoiced() || tracker_.f0Hz() <= 50.0f) return;

        const float rawMidi = 69.0f + 12.0f * std::log2(tracker_.f0Hz() / 440.0f);
        ScaleConfig effScale = scaleCfg_;
        if (effScale.scale == ScaleId::AutoLegacy) effScale.scale = ScaleId::Chromatic;

        const float gravMidi = (effScale.octaveGravity > 0.01f)
                                   ? ScaleQuantizer::applyOctaveGravity(rawMidi, effScale.targetMedianMidi,
                                                                          effScale.octaveGravity, octaveShift_)
                                   : rawMidi;
        const float snapped = ScaleQuantizer::snapConfig(gravMidi, effScale);
        const float quantBlend = std::clamp(params.robot / 0.35f, 0.0f, 1.0f);
        targetMidi_ = rawMidi + quantBlend * (snapped - rawMidi);
    }

    void refreshHeldMidiFlag() noexcept {
        for (int w = 3; w >= 0; --w) {
            const std::uint32_t bits = heldNotes_[static_cast<std::size_t>(w)];
            if (bits == 0u) continue;
            for (int b = 31; b >= 0; --b) {
                if ((bits & (1u << b)) != 0u) {
                    lastMidiNote_ = static_cast<float>((w << 5) + b);
                    hasHeldMidi_ = true;
                    return;
                }
            }
        }
        hasHeldMidi_ = false;
    }

    float fs_ = 48000.0f;
    KeroAutoCorrTracker tracker_;
    KeroPitchShifter shifter_;
    OnePole meterSmooth_;
    ScaleConfig scaleCfg_{};
    float retuneOverrideMs_ = -1.0f;
    bool formantPreserve_ = false;
    std::array<std::uint32_t, 4> heldNotes_{};
    bool hasHeldMidi_ = false;
    float lastMidiNote_ = 60.0f;
    float pitchBendSemitones_ = 0.0f;
    int octaveShift_ = 0;
    float targetMidi_ = 60.0f;
};

}  // namespace robovox
