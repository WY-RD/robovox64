// ROBOVOX-64 v2.0 — Carrier-Optional 4-Layer Architecture Facade:
// Layer 1 (VoiceAnalysisBus) -> Layer 2 (VoiceEngineRouter) -> Layer 3 (Pluggable Engines) -> Layer 4 (PostCharacterChain).
// Real-time safe: pure C++20, zero heap allocation, locks, or I/O inside process().
#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>

#include "core/PostCharacterChain.h"
#include "core/VoiceAnalysisBus.h"
#include "core/VoiceEngineRouter.h"

namespace robovox {

class RobovoxEngine {
public:
    static constexpr int kBands = VintageVocoder::kBands;
    static constexpr float kRestNote = VoiceAnalysisBus::kRestNote;
    static constexpr int kMedianTaps = VoiceAnalysisBus::kMedianTaps;

    const RobovoxParams& params() const noexcept { return params_; }
    Character character() const noexcept { return params_.character; }
    bool isRetro() const noexcept { return params_.character == Character::Retro; }

    using EngineTargets = LegacyVintageEngine::EngineTargets;

    static float dbToGain(float db) noexcept { return PostCharacterChain::dbToGain(db); }
    static float computeChipGrit(float crush) noexcept { return LegacyVintageEngine::computeChipGrit(crush); }
    static float computeChipTube(float resonance) noexcept { return LegacyVintageEngine::computeChipTube(resonance); }
    static float computeChipSub(float formant, float resonance) noexcept {
        return LegacyVintageEngine::computeChipSub(formant, resonance);
    }
    static float computeVotraxRaw(float datarate, float crush, bool dryChip) noexcept {
        return LegacyVintageEngine::computeVotraxRaw(datarate, crush, dryChip);
    }
    static float computeDigitalLove(float datarate, float formant, float chorus) noexcept {
        return LegacyVintageEngine::computeDigitalLove(datarate, formant, chorus);
    }
    static float computeTalkboxMorph(float resonance, float datarate, float consonant, float chorus) noexcept {
        return LegacyVintageEngine::computeTalkboxMorph(resonance, datarate, consonant, chorus);
    }
    static float computeDx100Split(float resonance, float datarate) noexcept {
        return LegacyVintageEngine::computeDx100Split(resonance, datarate);
    }
    static float computeDanceFloor(float resonance, float datarate, float consonant, float chorus) noexcept {
        return LegacyVintageEngine::computeDanceFloor(resonance, datarate, consonant, chorus);
    }
    static float computeDx100Talkbox(float resonance, float datarate, float consonant, float chorus) noexcept {
        return LegacyVintageEngine::computeDx100Talkbox(resonance, datarate, consonant, chorus);
    }
    static bool containsPitchClass(const int* degs, int count, int pc) noexcept {
        return ScaleQuantizer::containsPitchClass(degs, count, pc);
    }
    static float snapToScale(float midiNote, const int* degs, int count, int maxOffset) noexcept {
        return ScaleQuantizer::snapToScale(midiNote, degs, count, maxOffset);
    }
    static float snapAMajorDiscovery(float midiNote) noexcept { return LegacyVintageEngine::snapAMajorDiscovery(midiNote); }
    static float snapDMinorFunk(float midiNote) noexcept { return LegacyVintageEngine::snapDMinorFunk(midiNote); }
    static float snapRydeenKey(float midiNote) noexcept { return LegacyVintageEngine::snapRydeenKey(midiNote); }
    static float snapGMinorEuro(float midiNote) noexcept { return LegacyVintageEngine::snapGMinorEuro(midiNote); }

    EngineTargets computeEngineTargets() const noexcept { return LegacyVintageEngine::computeEngineTargets(params_); }

    void prepare(double sampleRate, int maxBlockSize) noexcept {
        fs_ = static_cast<float>(std::clamp(sampleRate, 8000.0, 384000.0));
        (void)maxBlockSize;
        analysis_.prepare(fs_);
        router_.prepare(fs_, analysis_.analysisLatencySamples());
        post_.prepare(fs_);
        meterInterval_ = std::max(1, static_cast<int>(fs_ / 60.0f));
        reset();
    }

    void reset() noexcept {
        const float restNote = LegacyVintageEngine::initialRestNote(params_);
        analysis_.reset(restNote);
        post_.reset(params_, loudnessTrimDb_);
        router_.reset(params_, analysis_.scaleOverride(), post_);
        controlCounter_ = meterCounter_ = 0;
        lastOut_ = {};
        publishMeters();
    }

    int getLatencySamples() const noexcept { return analysis_.reportedLatencySamples(); }
    void setLowLatencyMode(bool enabled) noexcept { analysis_.setLowLatencyMode(enabled); }
    bool isLowLatencyMode() const noexcept { return analysis_.isLowLatencyMode(); }

    void setVoiceEngine(VoiceEngineId id) noexcept {
        router_.setEngine(id, params_, analysis_.scaleOverride(), analysis_.clock(), post_);
        applyParams();
    }
    VoiceEngineId voiceEngine() const noexcept { return router_.activeEngineId(); }
    bool isEngineCrossfading() const noexcept { return router_.isCrossfading(); }
    std::uint64_t routerInactiveTicks() const noexcept { return router_.inactiveSlotTicks(); }

    void setHardwareCircuitOptions(HardwareCircuitOptions opts) noexcept {
        hwOpts_.vsm201PauseGate = opts.vsm201PauseGate;
        hwOpts_.heilDriverHpfHz = (opts.heilDriverHpfHz > 20.0f) ? std::clamp(opts.heilDriverHpfHz, 80.0f, 1200.0f) : 0.0f;
        hwOpts_.korgVactrolAsym = opts.korgVactrolAsym;
        router_.setHardwareCircuitOptions(hwOpts_);
    }
    HardwareCircuitOptions hardwareCircuitOptions() const noexcept { return hwOpts_; }

    void setScaleOverride(ScaleConfig cfg) noexcept {
        analysis_.setScaleOverride(cfg);
        router_.setParams(params_, analysis_.scaleOverride(), analysis_.pitchMidi(), analysis_.pitchQuant(),
                          analysis_.clock(), post_);
    }
    ScaleConfig scaleOverride() const noexcept { return analysis_.scaleOverride(); }

    void setLoudnessTrimDb(float db) noexcept {
        loudnessTrimDb_ = std::clamp(db, -18.0f, 18.0f);
        post_.setLoudnessTrimDb(params_, loudnessTrimDb_);
    }
    float loudnessTrimDb() const noexcept { return loudnessTrimDb_; }

    void setResidualEq16(const std::array<float, 16>& gainsDb) noexcept {
        post_.setResidualEq16(gainsDb);
    }
    const std::array<float, 16>& residualEq16() const noexcept { return post_.residualEq16(); }

    void setAutoChordConfig(AutoChordConfig cfg) noexcept {
        chordCfg_ = cfg;
        router_.setAutoChordConfig(cfg);
    }
    AutoChordConfig autoChordConfig() const noexcept { return chordCfg_; }

    void setDualEngineConfig(DualEngineConfig cfg) noexcept {
        dualCfg_ = cfg;
        router_.setDualEngineConfig(cfg, params_, analysis_.scaleOverride(), post_);
    }
    DualEngineConfig dualEngineConfig() const noexcept { return dualCfg_; }

    void setHardTuneOptions(float retuneSpeedMs, bool formantPreserve) noexcept {
        retuneSpeedMs_ = (retuneSpeedMs >= 0.0f) ? std::clamp(retuneSpeedMs, 0.0f, 80.0f) : -1.0f;
        formantPreserve_ = formantPreserve;
        router_.setHardTuneOptions(retuneSpeedMs_, formantPreserve_);
    }
    float retuneSpeedMs() const noexcept { return retuneSpeedMs_; }
    bool formantPreserve() const noexcept { return formantPreserve_; }

    void setParams(const RobovoxParams& p) noexcept {
        params_ = p;
        params_.robot = std::clamp(p.robot, 0.0f, 1.0f);
        params_.resonance = std::clamp(p.resonance, 3.0f, 18.0f);
        params_.datarate = std::clamp(p.datarate, 10.0f, 200.0f);
        params_.formant = std::clamp(p.formant, -12.0f, 12.0f);
        params_.consonant = std::clamp(p.consonant, 0.0f, 1.0f);
        params_.crush = std::clamp(p.crush, 0.0f, 1.0f);
        params_.chorus = std::clamp(p.chorus, 0.0f, 1.0f);
        params_.mix = std::clamp(p.mix, 0.0f, 1.0f);
        params_.output = std::clamp(p.output, -24.0f, 12.0f);
        applyParams();
    }

    void noteOn(int note, float velocity) noexcept {
        analysis_.noteOn(note, velocity, [this](const VoiceMidiEvent& ev) noexcept { router_.onMidiEvent(ev); });
    }
    void noteOff(int note) noexcept {
        analysis_.noteOff(note, [this](const VoiceMidiEvent& ev) noexcept { router_.onMidiEvent(ev); });
    }
    void allNotesOff() noexcept {
        analysis_.allNotesOff([this](const VoiceMidiEvent& ev) noexcept { router_.onMidiEvent(ev); });
    }
    void pitchBend(float semitones) noexcept {
        analysis_.pitchBend(semitones, [this](const VoiceMidiEvent& ev) noexcept { router_.onMidiEvent(ev); });
    }
    void modWheel(float value01) noexcept {
        analysis_.modWheel(value01, [this](const VoiceMidiEvent& ev) noexcept { router_.onMidiEvent(ev); });
    }
    void sustain(bool down) noexcept {
        analysis_.sustain(down, [this](const VoiceMidiEvent& ev) noexcept { router_.onMidiEvent(ev); });
    }

    void process(const float* in, float* outL, float* outR, int numSamples) noexcept {
        if (numSamples <= 0 || in == nullptr || outL == nullptr || outR == nullptr) return;
        ScopedNoDenormals noDenormals;
        for (int i = 0; i < numSamples; ++i) {
            const float x = std::isfinite(in[i]) ? in[i] : 0.0f;
            float l = 0.0f, r = 0.0f;
            tickSample(x, nullptr, l, r);
            outL[i] = l;
            outR[i] = r;
        }
    }

    void processWithSidechain(const float* in, const float* extCarrier, float* outL, float* outR, int numSamples) noexcept {
        if (numSamples <= 0 || in == nullptr || outL == nullptr || outR == nullptr) return;
        ScopedNoDenormals noDenormals;
        for (int i = 0; i < numSamples; ++i) {
            const float x = std::isfinite(in[i]) ? in[i] : 0.0f;
            const float sc = (extCarrier != nullptr && std::isfinite(extCarrier[i])) ? extCarrier[i] : 0.0f;
            float l = 0.0f, r = 0.0f;
            tickSample(x, extCarrier != nullptr ? &sc : nullptr, l, r);
            outL[i] = l;
            outR[i] = r;
        }
    }

    float getBandEnvelope(int band) const noexcept {
        if (band < 0 || band >= kBands) return 0.0f;
        return meterBands_[static_cast<std::size_t>(band)].load(std::memory_order_relaxed);
    }
    float getDetectedPitchHz() const noexcept { return analysis_.getDetectedPitchHz(); }
    float getCarrierPitchNote() const noexcept { return carrierNote_.load(std::memory_order_relaxed); }
    bool isVoiced() const noexcept { return analysis_.isVoiced(); }
    std::uint32_t getActiveNotesWord(int index) const noexcept { return analysis_.getActiveNotesWord(index); }
    const PitchFrame& lastPitchFrame() const noexcept { return analysis_.lastPitchFrame(); }

    CarrierModel getCarrierModel() const noexcept { return params_.carrier; }
    bool isSplitBandActive() const noexcept {
        return (dfMorphTele_.load(std::memory_order_relaxed) + fmMorphTele_.load(std::memory_order_relaxed) +
                korgMorphTele_.load(std::memory_order_relaxed) + talkerMorphTele_.load(std::memory_order_relaxed)) > 0.01f;
    }
    bool isFormantFrozen() const noexcept {
        const auto* leg = router_.activeLegacy();
        return leg != nullptr ? leg->isFormantFrozen() : false;
    }
    float getTalkboxMorph() const noexcept {
        return std::clamp(dfMorphTele_.load(std::memory_order_relaxed) + fmMorphTele_.load(std::memory_order_relaxed), 0.0f, 1.0f);
    }
    float getPitchBendSemitones() const noexcept { return analysis_.getPitchBendSemitones(); }
    float getModWheel() const noexcept { return analysis_.getModWheel(); }
    float getChipMorph() const noexcept { return chipMorphTele_.load(std::memory_order_relaxed); }
    float getDigitalLoveMorph() const noexcept { return dlMorphTele_.load(std::memory_order_relaxed); }
    float getDanceFloorMorph() const noexcept { return dfMorphTele_.load(std::memory_order_relaxed); }
    float getDx100FmMorph() const noexcept { return fmMorphTele_.load(std::memory_order_relaxed); }
    float getKorgMorph() const noexcept { return korgMorphTele_.load(std::memory_order_relaxed); }
    float getTalkerMorph() const noexcept { return talkerMorphTele_.load(std::memory_order_relaxed); }
    float getVocalistMorph() const noexcept { return vocalistMorphTele_.load(std::memory_order_relaxed); }

private:
    void applyParams() noexcept {
        post_.setParams(params_, loudnessTrimDb_);
        router_.setParams(params_, analysis_.scaleOverride(), analysis_.pitchMidi(), analysis_.pitchQuant(),
                          analysis_.clock(), post_);
        if (analysis_.clock() == 0) {
            const auto targets = computeEngineTargets();
            chipMorphTele_.store(targets.chip, std::memory_order_relaxed);
            dlMorphTele_.store(targets.dl, std::memory_order_relaxed);
            dfMorphTele_.store(targets.df, std::memory_order_relaxed);
            fmMorphTele_.store(targets.fm, std::memory_order_relaxed);
            korgMorphTele_.store(targets.korg, std::memory_order_relaxed);
            talkerMorphTele_.store(targets.talker, std::memory_order_relaxed);
            vocalistMorphTele_.store(targets.vocalist, std::memory_order_relaxed);
        }
    }

    void tickSample(float x, const float* extCarrier, float& outL, float& outR) noexcept {
        VoiceAnalysisFrame frame = analysis_.tick(x, [this](const VoiceMidiEvent& ev) noexcept {
            router_.onMidiEvent(ev);
        });
        frame.consParam = post_.tickConsonant(params_.consonant);
        lastOut_ = router_.tick(frame, params_, analysis_.scaleOverride(), extCarrier, post_);
        post_.tick(frame, params_, lastOut_, outL, outR);

        analysis_.advanceClock();
        controlCounter_ = (controlCounter_ + 1) % VintageVocoder::kControlInterval;
        if (controlCounter_ == 0) {
            router_.flush();
            post_.flush();
        }
        if (++meterCounter_ >= meterInterval_) {
            meterCounter_ = 0;
            publishMeters();
        }
    }

    void publishMeters() noexcept {
        analysis_.publishPitchStatus();
        const auto* leg = router_.activeLegacy();
        if (leg != nullptr) {
            for (int k = 0; k < kBands; ++k) {
                meterBands_[static_cast<std::size_t>(k)].store(leg->bandEnvelope(k), std::memory_order_relaxed);
            }
            chipMorphTele_.store(leg->chipMorph(), std::memory_order_relaxed);
            dlMorphTele_.store(leg->dlMorph(), std::memory_order_relaxed);
            dfMorphTele_.store(leg->dfMorph(), std::memory_order_relaxed);
            fmMorphTele_.store(leg->fmMorph(), std::memory_order_relaxed);
            korgMorphTele_.store(leg->korgMorph(), std::memory_order_relaxed);
            talkerMorphTele_.store(leg->talkerMorph(), std::memory_order_relaxed);
            vocalistMorphTele_.store(leg->vocalistMorph(), std::memory_order_relaxed);
        } else {
            for (int k = 0; k < kBands; ++k) {
                meterBands_[static_cast<std::size_t>(k)].store(lastOut_.bandMeters[static_cast<std::size_t>(k)],
                                                               std::memory_order_relaxed);
            }
            const float isVoc = router_.activeEngineId() == VoiceEngineId::EuroVocalistDirect ? 1.0f : 0.0f;
            chipMorphTele_.store(0.0f, std::memory_order_relaxed);
            dlMorphTele_.store(0.0f, std::memory_order_relaxed);
            dfMorphTele_.store(0.0f, std::memory_order_relaxed);
            fmMorphTele_.store(0.0f, std::memory_order_relaxed);
            korgMorphTele_.store(0.0f, std::memory_order_relaxed);
            talkerMorphTele_.store(0.0f, std::memory_order_relaxed);
            vocalistMorphTele_.store(isVoc, std::memory_order_relaxed);
        }
        carrierNote_.store(lastOut_.activePitchMidi, std::memory_order_relaxed);
    }

    RobovoxParams params_{};
    HardwareCircuitOptions hwOpts_{};
    AutoChordConfig chordCfg_{};
    DualEngineConfig dualCfg_{};
    float retuneSpeedMs_ = -1.0f;
    bool formantPreserve_ = false;
    float loudnessTrimDb_ = 0.0f;
    float fs_ = 48000.0f;
    VoiceAnalysisBus analysis_;
    VoiceEngineRouter router_;
    PostCharacterChain post_;
    EngineOutput lastOut_{};
    int controlCounter_ = 0, meterCounter_ = 0, meterInterval_ = 800;

    std::atomic<float> carrierNote_{kRestNote};
    std::atomic<float> chipMorphTele_{0.0f}, dlMorphTele_{0.0f}, dfMorphTele_{0.0f}, fmMorphTele_{0.0f};
    std::atomic<float> korgMorphTele_{0.0f}, talkerMorphTele_{0.0f}, vocalistMorphTele_{0.0f};
    std::array<std::atomic<float>, kBands> meterBands_{};
};

static_assert(sizeof(RobovoxEngine) < 512 * 1024, "RobovoxEngine must stay compact for stack allocation");

}  // namespace robovox
