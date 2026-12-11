// ROBOVOX-64 v2.0 Layer 3 Engine: MetallicDroidEngine (Carrier-less diode ring-mod, comb resonator & radio band).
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

class MetallicDroidEngine {
public:
    static constexpr int kCombSize = 4096;
    static constexpr int kCombMask = kCombSize - 1;
    static constexpr int kMaxMidiVoices = 4;

    void prepare(float sampleRate, int /*latencySamples*/) noexcept {
        fs_ = std::clamp(sampleRate, 8000.0f, 384000.0f);
        radioHp_.setCoefficients(std::min(340.0f, 0.35f * fs_), 0.7071f, fs_);
        radioLp_.setCoefficients(std::min(4100.0f, 0.42f * fs_), 0.85f, fs_);
        meterSmooth_.setTime(0.015f, fs_);
        pitchSmooth_.setTime(0.005f, fs_);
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
        if (e.kind == VoiceMidiEvent::Kind::On) addMidiNote(e.note);
        else if (e.kind == VoiceMidiEvent::Kind::Off) removeMidiNote(e.note);
        else if (e.kind == VoiceMidiEvent::Kind::AllOff) midiVoices_.fill({false, 60, 0, 0.0f});
        else if (e.kind == VoiceMidiEvent::Kind::PitchBend) pitchBend_ = std::clamp(e.value, -12.0f, 12.0f);
        else if (e.kind == VoiceMidiEvent::Kind::ModWheel) vibratoDepth_ = std::clamp(e.value, 0.0f, 1.0f);
        else if (e.kind == VoiceMidiEvent::Kind::Sustain) freeze_ = (e.note != 0);
    }

    EngineOutput tick(const VoiceAnalysisFrame& frame, const RobovoxParams& params, ScaleConfig scaleCfg) noexcept {
        if (frame.pitchFrameUpdated) {
            updateTargets(params, scaleCfg, frame.pitchMidi, frame.pitchQuant, frame.pitchOnset);
        }

        // STEP RATE drives S&H telemetry pitch chatter (smooth when >= 140 Hz).
        shPhase_ += params.datarate / fs_;
        if (shPhase_ >= 1.0f) {
            shPhase_ -= std::floor(shPhase_);
            lfsr_ ^= (lfsr_ << 13);
            lfsr_ ^= (lfsr_ >> 17);
            lfsr_ ^= (lfsr_ << 5);
            const float normRand = static_cast<float>(lfsr_ & 0xFFFFu) / 32768.0f - 1.0f;
            const float chatterAmt = std::clamp((140.0f - params.datarate) / 130.0f, 0.0f, 1.0f);
            shOffsetSt_ = normRand * (2.4f * chatterAmt);
        }

        const float vibSt = 0.25f * vibratoDepth_ * std::sin(2.0f * kPi * vibPhase_);
        vibPhase_ += 5.5f / fs_;
        if (vibPhase_ >= 1.0f) vibPhase_ -= 1.0f;

        const bool manual = (params.mode == Mode::Manual);
        float modSignal = 0.0f;
        float activeMidi = autoPitch_;
        if (!manual) {
            const float targetMidi = pitchSmooth_.tick(autoPitch_) + pitchBend_ + vibSt + shOffsetSt_;
            activeMidi = targetMidi;
            const float modHz = std::clamp(midiToHz(targetMidi) * 1.5f, 40.0f, 0.40f * fs_);
            autoModPhase_ += modHz / fs_;
            if (autoModPhase_ >= 1.0f) autoModPhase_ -= std::floor(autoModPhase_);
            modSignal = std::sin(2.0f * kPi * autoModPhase_);
        } else {
            int activeCount = 0;
            float sum = 0.0f;
            for (auto& mv : midiVoices_) {
                if (!mv.active) continue;
                ++activeCount;
                const float noteMidi = static_cast<float>(mv.note) + pitchBend_ + vibSt + shOffsetSt_;
                const float modHz = std::clamp(midiToHz(noteMidi), 40.0f, 0.40f * fs_);
                mv.phase += modHz / fs_;
                if (mv.phase >= 1.0f) mv.phase -= std::floor(mv.phase);
                sum += std::sin(2.0f * kPi * mv.phase);
                activeMidi = noteMidi;
            }
            modSignal = activeCount > 0 ? (sum / std::sqrt(static_cast<float>(activeCount))) : 0.0f;
        }

        const float inputDrive = (manual && !hasActiveMidi()) ? 0.0f : frame.drySample;
        const float ringOut = std::tanh(1.8f * inputDrive * modSignal);
        const float ringBlend = std::clamp(0.35f + 0.65f * params.robot, 0.0f, 1.0f);
        const float excited = freeze_ ? 0.0f : ((1.0f - ringBlend) * inputDrive + ringBlend * ringOut);

        const float combMidi = activeMidi + params.formant;
        const float combHz = std::clamp(midiToHz(combMidi), 45.0f, 1200.0f);
        const float combDelay = std::clamp(fs_ / combHz, 8.0f, static_cast<float>(kCombSize - 4));
        const float delayed = readCombLinear(combDelay);
        combLpState_ += 0.42f * (delayed - combLpState_);

        const float edgeNorm = std::clamp((params.resonance - 3.0f) / 15.0f, 0.0f, 1.0f);
        const float feedback = freeze_ ? 0.94f : (0.38f + 0.48f * edgeNorm);
        const float combWrite = excited + feedback * combLpState_;
        combLine_[static_cast<std::size_t>(combWrite_ & kCombMask)] = std::tanh(combWrite);
        ++combWrite_;

        const float radioCut = std::clamp(3200.0f * std::exp2(params.formant / 24.0f), 1100.0f, 0.42f * fs_);
        radioLp_.setCoefficients(radioCut, 0.85f + 0.65f * edgeNorm, fs_);
        const float droidOut = std::tanh(radioLp_.lowpass(radioHp_.highpass(0.55f * excited + 0.72f * combLpState_)));
        const float env = meterSmooth_.tick(std::fabs(droidOut));

        EngineOutput out;
        out.left = droidOut;
        out.right = droidOut;
        out.isStereo = false;
        out.bleedScale = 0.65f;
        out.activePitchMidi = activeMidi;
        for (int k = 0; k < 16; ++k) {
            const float metallicRipple = (k % 2 == 0) ? 1.15f : 0.75f;
            out.bandMeters[static_cast<std::size_t>(k)] = std::clamp(env * 2.6f * metallicRipple, 0.0f, 1.0f);
        }
        return out;
    }

    void flush() noexcept {
        combLpState_ = flushDenormal(combLpState_);
        radioHp_.flush();
        radioLp_.flush();
    }

private:
    struct MidiVoice {
        bool active = false;
        int note = 60;
        std::uint64_t age = 0;
        float phase = 0.0f;
    };

    void resetState() noexcept {
        combLine_.fill(0.0f);
        combWrite_ = 0;
        combLpState_ = 0.0f;
        autoModPhase_ = 0.0f;
        shPhase_ = 1.0f;
        shOffsetSt_ = 0.0f;
        lfsr_ = 0xACE1u;
        vibPhase_ = 0.0f;
        pitchBend_ = 0.0f;
        vibratoDepth_ = 0.0f;
        freeze_ = false;
        midiVoices_.fill({false, 60, 0, 0.0f});
        ageCounter_ = 0;
        radioHp_.reset();
        radioLp_.reset();
        meterSmooth_.snap(0.0f);
        pitchSmooth_.snap(VoiceAnalysisBus::kRestNote);
    }

    bool hasActiveMidi() const noexcept {
        for (const auto& v : midiVoices_) {
            if (v.active) return true;
        }
        return false;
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
        slot->phase = 0.0f;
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
        if (immediate) pitchSmooth_.snap(autoPitch_);
    }

    float readCombLinear(float delaySamples) const noexcept {
        const float pos = static_cast<float>(combWrite_) - delaySamples;
        const int i0 = static_cast<int>(std::floor(pos));
        const float frac = pos - static_cast<float>(i0);
        const float s0 = combLine_[static_cast<std::size_t>(i0 & kCombMask)];
        const float s1 = combLine_[static_cast<std::size_t>((i0 + 1) & kCombMask)];
        return s0 + frac * (s1 - s0);
    }

    float fs_ = 48000.0f;
    std::array<float, kCombSize> combLine_{};
    int combWrite_ = 0;
    float combLpState_ = 0.0f;
    float autoModPhase_ = 0.0f;
    float shPhase_ = 1.0f;
    float shOffsetSt_ = 0.0f;
    std::uint32_t lfsr_ = 0xACE1u;
    float vibPhase_ = 0.0f;
    float pitchBend_ = 0.0f;
    float vibratoDepth_ = 0.0f;
    bool freeze_ = false;
    float autoPitch_ = VoiceAnalysisBus::kRestNote;
    std::uint64_t ageCounter_ = 0;
    std::array<MidiVoice, kMaxMidiVoices> midiVoices_{};
    CytomicSVF radioHp_, radioLp_;
    OnePole meterSmooth_, pitchSmooth_;
};

}  // namespace robovox
