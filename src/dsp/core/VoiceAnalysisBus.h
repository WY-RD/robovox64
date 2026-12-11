// ROBOVOX-64 v2.0 Layer 1: Shared Voice Analysis Bus (delay alignment, YIN F0, fricative/onset, MIDI queue).
// Pure C++20 header-only, zero heap allocation, real-time safe.
#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>

#include "../Effects.h"
#include "../FricativeDetector.h"
#include "../PitchDetector.h"
#include "AutoChordHarmonizer.h"
#include "ScaleQuantizer.h"

namespace robovox {

enum class Mode : int { Auto = 0, Manual = 1 };
enum class Character : int { Modern = 0, Retro = 1 };

enum class VoiceEngineId : int {
    LegacyAuto = 0,
    EuroVocalistDirect = 1,
    SamplingGlitch = 2,
    MetallicDroid = 3,
    KeroTune97 = 4
};

// Optional hardware-circuit refinements grounded in public vintage schematics
// (Sennheiser VSM-201 B112, Heil Talk Box Project 195 C1, KORG PS-3100 KLM-62 HTV P873DX3).
// All default to disabled so the 16 factory presets remain 100% SHA256 bit-exact.
struct HardwareCircuitOptions {
    bool vsm201PauseGate = false;    // VSM-201 B112 speech-pause threshold gate
    float heilDriverHpfHz = 0.0f;    // Heil Talk Box compression driver protection HPF (0=off, 260 or 400 Hz)
    bool korgVactrolAsym = false;    // KORG KLM-62 HTV P873DX3 asymmetric optocoupler envelope smoothing
};

enum class CarrierModel : int {
    Auto = 0,          // Automatic preset/knob morphing
    Osc3x = 1,         // Engine 4: PolyBLEP 3xOsc / VP-330 Divide-Down Ensemble
    SpeechLsi = 2,     // Engine 3: TI TMS5100 / Votrax SC-01 Speech Chip
    MoogTalk = 3,      // Engine 1: Minimoog Analog VCO + EV 1823M + 1.6m Tube Talkbox
    Dx100Fm = 4,       // Engine 2: Yamaha DX100 4-Op FM + 1.6m Tube Talkbox
    KorgFormant = 5,   // Engine 5: KORG PS-3100 KLM-62 Triple-Parallel Vactrol Formant Resonator
    DigitechTalker = 6,// Engine 6: DigiTech Talker (ADSP-2186 24-Order LPC NuVo)
    EuroVocalist = 7   // Engine 7: Eiffel 65 / DigiTech MIDI Vocalist (IVL TD-PSOLA)
};

struct DualEngineConfig {
    bool enabled = false;
    VoiceEngineId secondaryEngine = VoiceEngineId::LegacyAuto;
    CarrierModel secondaryCarrier = CarrierModel::MoogTalk;
    float blend = 0.0f;  // 0..1 secondary mix
};

struct RobovoxParams {
    Mode mode = Mode::Auto;
    Character character = Character::Modern;
    float robot = 0.8f;       // 0..1
    float resonance = 10.0f;  // 3..18
    float datarate = 40.0f;   // 10..200 Hz
    float formant = 0.0f;     // -12..12 st
    float consonant = 0.25f;  // 0..1
    float crush = 0.5f;       // 0..1
    float chorus = 0.3f;      // 0..1
    float mix = 1.0f;         // 0..1
    float output = 0.0f;      // -24..12 dB
    CarrierModel carrier = CarrierModel::Auto;

    constexpr RobovoxParams() noexcept = default;
    constexpr RobovoxParams(Mode m, Character c, float rb, float res, float dr, float f,
                            float cons, float cr, float cho, float mx, float out,
                            CarrierModel cm = CarrierModel::Auto) noexcept
        : mode(m), character(c), robot(rb), resonance(res), datarate(dr), formant(f),
          consonant(cons), crush(cr), chorus(cho), mix(mx), output(out), carrier(cm) {}
};

struct VoiceMidiEvent {
    enum class Kind : std::uint8_t { On, Off, AllOff, PitchBend, ModWheel, Sustain };
    Kind kind = Kind::On;
    int note = 0;
    float value = 0.0f;
    std::uint64_t due = 0;
};

struct VoiceAnalysisFrame {
    float rawSample = 0.0f;
    float drySample = 0.0f;
    float f0Hz = 0.0f;
    bool pitchValid = false;
    bool voiced = false;
    bool pitchFrameUpdated = false;
    bool pitchOnset = false;
    float pitchMidi = 48.0f;
    float pitchQuant = 48.0f;
    float quantizedMidi = 48.0f;
    float fricative = 0.0f;
    float noiseGateRaw = 0.0f;
    float consGate = 0.0f;
    float consParam = 0.25f;
    float envelope = 0.0f;
    bool syllableOnset = false;
    float speechActive = 0.0f;
};

class VoiceAnalysisBus {
public:
    static constexpr float kRestNote = 48.0f;
    static constexpr int kMedianTaps = 3;
    static constexpr int kQueueSize = 512;

    void prepare(float sampleRate) noexcept {
        fs_ = std::clamp(sampleRate, 8000.0f, 384000.0f);
        pitch_.prepare(fs_);
        fricative_.prepare(fs_);
        latency_ = std::min(pitch_.analysisLatencySamples() + pitch_.hopSamples(), DelayLine::kSize - 1);
        audioDelay_.setDelay(latency_);
        fricativeDelay_.setDelay(latency_ - fricative_.latencySamples());
        noiseGate_.setTime(0.005f, fs_);
        attackGate_ = std::exp(-1.0f / (0.002f * fs_));
        releaseGate_ = std::exp(-1.0f / (0.030f * fs_));
    }

    void reset(float initialRestNote = kRestNote) noexcept {
        pitch_.reset();
        fricative_.reset();
        audioDelay_.reset();
        fricativeDelay_.reset();
        noiseGate_.snap(0.0f);
        consGateUp_ = 0.0f;
        modEnv_ = 0.0f;
        wasSpeechActive_ = false;
        medianFill_ = medianWrite_ = 0;
        octaveShift_ = 0;
        pitchMidi_ = pitchQuant_ = initialRestNote;
        wasVoiced_ = false;
        clock_ = 0;
        queueHead_ = queueSize_ = 0;
        detectedHz_.store(0.0f, std::memory_order_relaxed);
        voiced_.store(false, std::memory_order_relaxed);
        pitchBendSemitones_.store(0.0f, std::memory_order_relaxed);
        modWheel_.store(0.0f, std::memory_order_relaxed);
        sustainDown_.store(false, std::memory_order_relaxed);
    }

    void setLowLatencyMode(bool enabled) noexcept { lowLatencyMode_ = enabled; }
    bool isLowLatencyMode() const noexcept { return lowLatencyMode_; }
    int analysisLatencySamples() const noexcept { return latency_; }
    int reportedLatencySamples() const noexcept { return lowLatencyMode_ ? 0 : latency_; }
    std::uint64_t clock() const noexcept { return clock_; }

    void setScaleOverride(ScaleConfig cfg) noexcept {
        scaleOverride_.scale = cfg.scale;
        scaleOverride_.rootPc = ScaleQuantizer::normalizePc(cfg.rootPc);
        scaleOverride_.customMask12 = static_cast<std::uint16_t>(cfg.customMask12 & 0x0FFFu);
        scaleOverride_.targetMedianMidi = cfg.targetMedianMidi;
        scaleOverride_.octaveGravity = std::clamp(cfg.octaveGravity, 0.0f, 1.0f);
    }
    ScaleConfig scaleOverride() const noexcept { return scaleOverride_; }

    template <typename OverflowFn>
    void noteOn(int note, float velocity, OverflowFn&& onOverflow) noexcept {
        if (note < 0 || note > 127) return;
        if (velocity <= 0.0f) {
            noteOff(note, std::forward<OverflowFn>(onOverflow));
            return;
        }
        enqueue({VoiceMidiEvent::Kind::On, note, 0.0f, 0}, std::forward<OverflowFn>(onOverflow));
        setNoteBit(note, true);
    }

    template <typename OverflowFn>
    void noteOff(int note, OverflowFn&& onOverflow) noexcept {
        if (note < 0 || note > 127) return;
        enqueue({VoiceMidiEvent::Kind::Off, note, 0.0f, 0}, std::forward<OverflowFn>(onOverflow));
        setNoteBit(note, false);
    }

    template <typename OverflowFn>
    void allNotesOff(OverflowFn&& onOverflow) noexcept {
        enqueue({VoiceMidiEvent::Kind::AllOff, 0, 0.0f, 0}, std::forward<OverflowFn>(onOverflow));
        for (auto& word : noteBits_) word.store(0u, std::memory_order_relaxed);
    }

    template <typename OverflowFn>
    void pitchBend(float semitones, OverflowFn&& onOverflow) noexcept {
        enqueue({VoiceMidiEvent::Kind::PitchBend, 0, semitones, 0}, std::forward<OverflowFn>(onOverflow));
        pitchBendSemitones_.store(semitones, std::memory_order_relaxed);
    }

    template <typename OverflowFn>
    void modWheel(float value01, OverflowFn&& onOverflow) noexcept {
        const float val = std::clamp(value01, 0.0f, 1.0f);
        enqueue({VoiceMidiEvent::Kind::ModWheel, 0, val, 0}, std::forward<OverflowFn>(onOverflow));
        modWheel_.store(val, std::memory_order_relaxed);
    }

    template <typename OverflowFn>
    void sustain(bool down, OverflowFn&& onOverflow) noexcept {
        enqueue({VoiceMidiEvent::Kind::Sustain, down ? 1 : 0, down ? 1.0f : 0.0f, 0},
                std::forward<OverflowFn>(onOverflow));
        sustainDown_.store(down, std::memory_order_relaxed);
    }

    template <typename DueFn>
    VoiceAnalysisFrame tick(float x, DueFn&& onDueEvent) noexcept {
        while (queueSize_ > 0 && queue_[static_cast<std::size_t>(queueHead_)].due <= clock_) {
            onDueEvent(queue_[static_cast<std::size_t>(queueHead_)]);
            queueHead_ = (queueHead_ + 1) % kQueueSize;
            --queueSize_;
        }

        VoiceAnalysisFrame frame;
        frame.rawSample = x;
        if (pitch_.push(x)) {
            const PitchFrame& pf = pitch_.frame();
            frame.pitchFrameUpdated = true;
            frame.pitchOnset = pf.pitchValid && !wasVoiced_;
            wasVoiced_ = pf.pitchValid;
            if (pf.pitchValid && pf.f0Hz > 0.0f) {
                medianRing_[static_cast<std::size_t>(medianWrite_)] = 69.0f + 12.0f * std::log2(pf.f0Hz / 440.0f);
                medianWrite_ = (medianWrite_ + 1) % kMedianTaps;
                medianFill_ = std::min(medianFill_ + 1, kMedianTaps);
                pitchMidi_ = median();
                if (std::fabs(pitchMidi_ - pitchQuant_) > 0.6f) pitchQuant_ = std::round(pitchMidi_);
                detectedHz_.store(pf.f0Hz, std::memory_order_relaxed);
            }
        }
        fricative_.push(x);

        const float fricDelayed = fricativeDelay_.process(fricative_.active() ? 1.0f : 0.0f);
        const float audioDelayed = audioDelay_.process(x);
        const float fric = lowLatencyMode_ ? (fricative_.active() ? 1.0f : 0.0f) : fricDelayed;
        const float xd = lowLatencyMode_ ? x : audioDelayed;

        const float absXd = std::fabs(xd);
        const float modCoef = absXd > modEnv_ ? attackGate_ : releaseGate_;
        modEnv_ = absXd + modCoef * (modEnv_ - absXd);
        const bool nowSpeech = modEnv_ > 0.012f;
        const bool onset = nowSpeech && !wasSpeechActive_;
        wasSpeechActive_ = modEnv_ > 0.005f ? wasSpeechActive_ || nowSpeech : false;
        const float speechAct = modEnv_ > 0.010f ? std::min(1.0f, (modEnv_ - 0.010f) * 12.0f) : 0.0f;

        const float noiseRaw = noiseGate_.tick(fric);
        const float gateCoef = fric > consGateUp_ ? attackGate_ : releaseGate_;
        consGateUp_ = fric + gateCoef * (consGateUp_ - fric);

        const PitchFrame& pf = pitch_.frame();
        frame.drySample = xd;
        frame.f0Hz = pf.f0Hz;
        frame.pitchValid = pf.pitchValid;
        frame.voiced = pf.voiced;
        frame.pitchMidi = pitchMidi_;
        frame.pitchQuant = pitchQuant_;
        const float gravMidi = (scaleOverride_.octaveGravity > 0.01f)
                                   ? ScaleQuantizer::applyOctaveGravity(pitchQuant_, scaleOverride_.targetMedianMidi,
                                                                          scaleOverride_.octaveGravity, octaveShift_)
                                   : pitchQuant_;
        frame.quantizedMidi = (scaleOverride_.scale != ScaleId::AutoLegacy)
                                  ? ScaleQuantizer::snapConfig(gravMidi, scaleOverride_)
                                  : gravMidi;
        frame.fricative = fric;
        frame.noiseGateRaw = noiseRaw;
        frame.consGate = consGateUp_;
        frame.envelope = modEnv_;
        frame.syllableOnset = onset;
        frame.speechActive = speechAct;
        return frame;
    }

    void advanceClock() noexcept { ++clock_; }

    void publishPitchStatus() noexcept {
        voiced_.store(pitch_.frame().voiced, std::memory_order_relaxed);
    }

    float pitchMidi() const noexcept { return pitchMidi_; }
    float pitchQuant() const noexcept { return pitchQuant_; }
    const PitchFrame& lastPitchFrame() const noexcept { return pitch_.frame(); }
    float getDetectedPitchHz() const noexcept { return detectedHz_.load(std::memory_order_relaxed); }
    bool isVoiced() const noexcept { return voiced_.load(std::memory_order_relaxed); }
    float getPitchBendSemitones() const noexcept { return pitchBendSemitones_.load(std::memory_order_relaxed); }
    float getModWheel() const noexcept { return modWheel_.load(std::memory_order_relaxed); }
    std::uint32_t getActiveNotesWord(int index) const noexcept {
        if (index < 0 || index > 3) return 0u;
        return noteBits_[static_cast<std::size_t>(index)].load(std::memory_order_relaxed);
    }
    void clearNoteTelemetryBits() noexcept {
        for (auto& word : noteBits_) word.store(0u, std::memory_order_relaxed);
    }

private:
    template <typename OverflowFn>
    void enqueue(VoiceMidiEvent e, OverflowFn&& onOverflow) noexcept {
        if (queueSize_ == kQueueSize) {
            onOverflow(e);
            return;
        }
        e.due = clock_ + static_cast<std::uint64_t>(lowLatencyMode_ ? 0 : latency_);
        queue_[static_cast<std::size_t>((queueHead_ + queueSize_) % kQueueSize)] = e;
        ++queueSize_;
    }

    void setNoteBit(int note, bool on) noexcept {
        auto& word = noteBits_[static_cast<std::size_t>(note >> 5)];
        const std::uint32_t bit = 1u << (note & 31);
        if (on) {
            word.fetch_or(bit, std::memory_order_relaxed);
            return;
        }
        word.fetch_and(~bit, std::memory_order_relaxed);
    }

    float median() const noexcept {
        std::array<float, kMedianTaps> v{};
        for (int i = 0; i < medianFill_; ++i) v[static_cast<std::size_t>(i)] = medianRing_[static_cast<std::size_t>(i)];
        std::sort(v.begin(), v.begin() + medianFill_);
        return v[static_cast<std::size_t>(medianFill_ / 2)];
    }

    float fs_ = 48000.0f;
    int latency_ = 0;
    bool lowLatencyMode_ = false;
    ScaleConfig scaleOverride_{};
    PitchDetector pitch_;
    FricativeDetector fricative_;
    DelayLine audioDelay_, fricativeDelay_;
    OnePole noiseGate_;
    float attackGate_ = 0.0f, releaseGate_ = 0.0f;
    float modEnv_ = 0.0f, consGateUp_ = 0.0f;
    bool wasSpeechActive_ = false;
    std::array<float, kMedianTaps> medianRing_{};
    int medianWrite_ = 0, medianFill_ = 0;
    int octaveShift_ = 0;
    float pitchMidi_ = kRestNote, pitchQuant_ = kRestNote;
    bool wasVoiced_ = false;
    std::uint64_t clock_ = 0;
    std::array<VoiceMidiEvent, kQueueSize> queue_{};
    int queueHead_ = 0, queueSize_ = 0;

    std::atomic<float> detectedHz_{0.0f};
    std::atomic<bool> voiced_{false};
    std::atomic<float> pitchBendSemitones_{0.0f};
    std::atomic<float> modWheel_{0.0f};
    std::atomic<bool> sustainDown_{false};
    std::array<std::atomic<std::uint32_t>, 4> noteBits_{};
};

}  // namespace robovox
