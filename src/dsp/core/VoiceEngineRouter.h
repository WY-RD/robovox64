// ROBOVOX-64 v2.0 Layer 2: VoiceEngineRouter (std::variant static dispatch + 10ms click-free crossfade).
// Pure C++20 header-only, zero heap allocation, executes ONLY active engine in steady state (0% idle CPU).
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <variant>

#include "../engines/EuroVocalistEngine.h"
#include "../engines/KeroTune97Engine.h"
#include "../engines/LegacyVintageEngine.h"
#include "../engines/MetallicDroidEngine.h"
#include "../engines/SamplingGlitchEngine.h"
#include "PostCharacterChain.h"
#include "VoiceAnalysisBus.h"

namespace robovox {

using VoiceEngineVariant =
    std::variant<LegacyVintageEngine, EuroVocalistEngine, SamplingGlitchEngine, MetallicDroidEngine, KeroTune97Engine>;

class VoiceEngineRouter {
public:
    void prepare(float sampleRate, int latencySamples) noexcept {
        fs_ = std::clamp(sampleRate, 8000.0f, 384000.0f);
        latencySamples_ = latencySamples;
        xfadeLen_ = std::max(1, static_cast<int>(0.010f * fs_));
        xfadePos_ = xfadeLen_;
        inactiveTicks_ = 0;
        emplaceEngine(slots_[static_cast<std::size_t>(activeSlot_)], activeId_);
        prepareSlot(slots_[static_cast<std::size_t>(activeSlot_)]);
        if (dualCfg_.enabled) {
            auto& secSlot = slots_[static_cast<std::size_t>(1 - activeSlot_)];
            emplaceEngine(secSlot, dualCfg_.secondaryEngine);
            prepareSlot(secSlot);
        }
    }

    void reset(const RobovoxParams& params, ScaleConfig scaleCfg, PostCharacterChain& post) noexcept {
        xfadePos_ = xfadeLen_;
        inactiveTicks_ = 0;
        heldNotes_.fill(0u);
        pitchBend_ = 0.0f;
        modWheel_ = 0.0f;
        sustain_ = false;
        resetSlot(slots_[static_cast<std::size_t>(activeSlot_)], params, scaleCfg, post);
        if (dualCfg_.enabled && dualCfg_.blend > 1.0e-4f) {
            RobovoxParams secParams = params;
            secParams.carrier = dualCfg_.secondaryCarrier;
            resetSlot(slots_[static_cast<std::size_t>(1 - activeSlot_)], secParams, scaleCfg, post);
        }
    }

    void setHardwareCircuitOptions(HardwareCircuitOptions opts) noexcept {
        hwOpts_ = opts;
        if (auto* leg = std::get_if<LegacyVintageEngine>(&slots_[static_cast<std::size_t>(activeSlot_)])) {
            leg->setHardwareCircuitOptions(opts);
        }
        if (isCrossfading() || dualCfg_.enabled) {
            if (auto* leg = std::get_if<LegacyVintageEngine>(&slots_[static_cast<std::size_t>(1 - activeSlot_)])) {
                leg->setHardwareCircuitOptions(opts);
            }
        }
    }

    void setAutoChordConfig(AutoChordConfig cfg) noexcept {
        chordCfg_ = cfg;
        applyExtrasSlot(slots_[static_cast<std::size_t>(activeSlot_)]);
        if (isCrossfading() || dualCfg_.enabled) applyExtrasSlot(slots_[static_cast<std::size_t>(1 - activeSlot_)]);
    }

    void setHardTuneOptions(float retuneSpeedMs, bool formantPreserve) noexcept {
        retuneSpeedMs_ = retuneSpeedMs;
        formantPreserve_ = formantPreserve;
        applyExtrasSlot(slots_[static_cast<std::size_t>(activeSlot_)]);
        if (isCrossfading() || dualCfg_.enabled) applyExtrasSlot(slots_[static_cast<std::size_t>(1 - activeSlot_)]);
    }

    void setDualEngineConfig(DualEngineConfig cfg, const RobovoxParams& params, ScaleConfig scaleCfg,
                             PostCharacterChain& post) noexcept {
        cfg.blend = std::clamp(cfg.blend, 0.0f, 1.0f);
        const bool needReemplace = cfg.enabled && !isCrossfading() &&
                                   (cfg.secondaryEngine != dualCfg_.secondaryEngine || !dualCfg_.enabled);
        dualCfg_ = cfg;
        if (needReemplace) {
            auto& secSlot = slots_[static_cast<std::size_t>(1 - activeSlot_)];
            emplaceEngine(secSlot, dualCfg_.secondaryEngine);
            prepareSlot(secSlot);
            RobovoxParams secParams = params;
            secParams.carrier = dualCfg_.secondaryCarrier;
            resetSlot(secSlot, secParams, scaleCfg, post);
            applyExtrasSlot(secSlot);
            replayMidiState(secSlot);
        }
    }

    void setEngine(VoiceEngineId newId, const RobovoxParams& params, ScaleConfig scaleCfg,
                   std::uint64_t clock, PostCharacterChain& post) noexcept {
        if (newId == activeId_) return;
        if (clock == 0) {
            activeId_ = newId;
            xfadePos_ = xfadeLen_;
            auto& slot = slots_[static_cast<std::size_t>(activeSlot_)];
            emplaceEngine(slot, newId);
            prepareSlot(slot);
            resetSlot(slot, params, scaleCfg, post);
            replayMidiState(slot);
            return;
        }
        prevSlot_ = activeSlot_;
        activeSlot_ = 1 - activeSlot_;
        activeId_ = newId;
        xfadePos_ = 0;
        auto& nextSlot = slots_[static_cast<std::size_t>(activeSlot_)];
        emplaceEngine(nextSlot, newId);
        prepareSlot(nextSlot);
        resetSlot(nextSlot, params, scaleCfg, post);
        replayMidiState(nextSlot);
    }

    VoiceEngineId activeEngineId() const noexcept { return activeId_; }
    bool isCrossfading() const noexcept { return xfadePos_ < xfadeLen_; }
    std::uint64_t inactiveSlotTicks() const noexcept { return inactiveTicks_; }

    void setParams(const RobovoxParams& params, ScaleConfig scaleCfg, float pitchMidi, float pitchQuant,
                   std::uint64_t clock, PostCharacterChain& post) noexcept {
        setParamsSlot(slots_[static_cast<std::size_t>(activeSlot_)], params, scaleCfg, pitchMidi, pitchQuant, clock, post);
        if (isCrossfading()) {
            setParamsSlot(slots_[static_cast<std::size_t>(prevSlot_)], params, scaleCfg, pitchMidi, pitchQuant, clock, post);
        } else if (dualCfg_.enabled && dualCfg_.blend > 1.0e-4f) {
            RobovoxParams secParams = params;
            secParams.carrier = dualCfg_.secondaryCarrier;
            setParamsSlot(slots_[static_cast<std::size_t>(1 - activeSlot_)], secParams, scaleCfg, pitchMidi, pitchQuant, clock, post);
        }
    }

    void onMidiEvent(const VoiceMidiEvent& e) noexcept {
        recordMidiShadow(e);
        dispatchMidiSlot(slots_[static_cast<std::size_t>(activeSlot_)], e);
        if (isCrossfading()) {
            dispatchMidiSlot(slots_[static_cast<std::size_t>(prevSlot_)], e);
        } else if (dualCfg_.enabled && dualCfg_.blend > 1.0e-4f) {
            dispatchMidiSlot(slots_[static_cast<std::size_t>(1 - activeSlot_)], e);
        }
    }

    EngineOutput tick(const VoiceAnalysisFrame& frame, const RobovoxParams& params, ScaleConfig scaleCfg,
                      const float* extCarrier, PostCharacterChain& post) noexcept {
        if (!isCrossfading()) {
            const EngineOutput prim = tickSlot(slots_[static_cast<std::size_t>(activeSlot_)], frame, params, scaleCfg, extCarrier, post, true);
            if (!dualCfg_.enabled || dualCfg_.blend <= 1.0e-4f) return prim;
            RobovoxParams secParams = params;
            secParams.carrier = dualCfg_.secondaryCarrier;
            const EngineOutput sec = tickSlot(slots_[static_cast<std::size_t>(1 - activeSlot_)], frame, secParams, scaleCfg, extCarrier, post, false);
            const float angle = 0.5f * kPi * std::clamp(dualCfg_.blend, 0.0f, 1.0f);
            const float g1 = std::cos(angle);
            const float g2 = std::sin(angle);
            EngineOutput mixed = prim;
            mixed.left = g1 * prim.left + g2 * sec.left;
            mixed.right = g1 * prim.right + g2 * sec.right;
            mixed.isStereo = prim.isStereo || sec.isStereo;
            mixed.bleedScale = g1 * prim.bleedScale + g2 * sec.bleedScale;
            mixed.chipMorphForBleed = g1 * prim.chipMorphForBleed + g2 * sec.chipMorphForBleed;
            return mixed;
        }
        const EngineOutput prevOut = tickSlot(slots_[static_cast<std::size_t>(prevSlot_)], frame, params, scaleCfg, extCarrier, post, false);
        const EngineOutput nextOut = tickSlot(slots_[static_cast<std::size_t>(activeSlot_)], frame, params, scaleCfg, extCarrier, post, true);
        ++inactiveTicks_;
        ++xfadePos_;
        const float t = static_cast<float>(xfadePos_) / static_cast<float>(xfadeLen_);
        const float alpha = 0.5f - 0.5f * std::cos(kPi * std::clamp(t, 0.0f, 1.0f));
        const float invAlpha = 1.0f - alpha;

        EngineOutput blended = nextOut;
        blended.left = invAlpha * prevOut.left + alpha * nextOut.left;
        blended.right = invAlpha * prevOut.right + alpha * nextOut.right;
        blended.isStereo = prevOut.isStereo || nextOut.isStereo;
        blended.bleedScale = invAlpha * prevOut.bleedScale + alpha * nextOut.bleedScale;
        blended.chipMorphForBleed = invAlpha * prevOut.chipMorphForBleed + alpha * nextOut.chipMorphForBleed;
        return blended;
    }

    void flush() noexcept {
        std::visit([](auto& eng) noexcept { eng.flush(); }, slots_[static_cast<std::size_t>(activeSlot_)]);
    }

    const LegacyVintageEngine* activeLegacy() const noexcept {
        return std::get_if<LegacyVintageEngine>(&slots_[static_cast<std::size_t>(activeSlot_)]);
    }

private:
    static void emplaceEngine(VoiceEngineVariant& slot, VoiceEngineId id) noexcept {
        switch (id) {
            case VoiceEngineId::EuroVocalistDirect: slot.emplace<EuroVocalistEngine>(); break;
            case VoiceEngineId::SamplingGlitch: slot.emplace<SamplingGlitchEngine>(); break;
            case VoiceEngineId::MetallicDroid: slot.emplace<MetallicDroidEngine>(); break;
            case VoiceEngineId::KeroTune97: slot.emplace<KeroTune97Engine>(); break;
            case VoiceEngineId::LegacyAuto:
            default: slot.emplace<LegacyVintageEngine>(); break;
        }
    }

    void prepareSlot(VoiceEngineVariant& slot) noexcept {
        std::visit([&](auto& eng) noexcept {
            eng.prepare(fs_, latencySamples_);
            if constexpr (std::is_same_v<std::decay_t<decltype(eng)>, LegacyVintageEngine>) {
                eng.setHardwareCircuitOptions(hwOpts_);
            }
        }, slot);
        applyExtrasSlot(slot);
    }

    void applyExtrasSlot(VoiceEngineVariant& slot) noexcept {
        std::visit([&](auto& eng) noexcept {
            using T = std::decay_t<decltype(eng)>;
            if constexpr (std::is_same_v<T, LegacyVintageEngine> || std::is_same_v<T, EuroVocalistEngine>) {
                eng.setAutoChordConfig(chordCfg_);
                eng.setHardTuneOptions(retuneSpeedMs_, formantPreserve_);
            } else if constexpr (std::is_same_v<T, KeroTune97Engine>) {
                eng.setHardTuneOptions(retuneSpeedMs_, formantPreserve_);
            }
        }, slot);
    }

    static void resetSlot(VoiceEngineVariant& slot, const RobovoxParams& params, ScaleConfig scaleCfg,
                          PostCharacterChain& post) noexcept {
        std::visit([&](auto& eng) noexcept {
            if constexpr (std::is_same_v<std::decay_t<decltype(eng)>, LegacyVintageEngine>) {
                eng.reset(params, scaleCfg, post);
            } else {
                post.configureDirectMode(params.character == Character::Retro);
                eng.reset(params, scaleCfg);
            }
        }, slot);
    }

    static void setParamsSlot(VoiceEngineVariant& slot, const RobovoxParams& params, ScaleConfig scaleCfg,
                              float pitchMidi, float pitchQuant, std::uint64_t clock, PostCharacterChain& post) noexcept {
        std::visit([&](auto& eng) noexcept {
            if constexpr (std::is_same_v<std::decay_t<decltype(eng)>, LegacyVintageEngine>) {
                eng.setParams(params, scaleCfg, pitchMidi, pitchQuant, clock, post);
            } else {
                post.configureDirectMode(params.character == Character::Retro);
                eng.setParams(params, scaleCfg, pitchMidi, pitchQuant, clock);
            }
        }, slot);
    }

    static void dispatchMidiSlot(VoiceEngineVariant& slot, const VoiceMidiEvent& e) noexcept {
        std::visit([&](auto& eng) noexcept { eng.onMidiEvent(e); }, slot);
    }

    static EngineOutput tickSlot(VoiceEngineVariant& slot, const VoiceAnalysisFrame& frame, const RobovoxParams& params,
                                 ScaleConfig scaleCfg, const float* extCarrier, PostCharacterChain& post,
                                 bool syncPost) noexcept {
        return std::visit([&](auto& eng) noexcept -> EngineOutput {
            if constexpr (std::is_same_v<std::decay_t<decltype(eng)>, LegacyVintageEngine>) {
                return eng.tick(frame, params, scaleCfg, extCarrier, post, syncPost);
            } else {
                (void)extCarrier;
                (void)post;
                (void)syncPost;
                return eng.tick(frame, params, scaleCfg);
            }
        }, slot);
    }

    void recordMidiShadow(const VoiceMidiEvent& e) noexcept {
        if (e.kind == VoiceMidiEvent::Kind::On && e.note >= 0 && e.note <= 127) {
            heldNotes_[static_cast<std::size_t>(e.note >> 5)] |= (1u << (e.note & 31));
        } else if (e.kind == VoiceMidiEvent::Kind::Off && e.note >= 0 && e.note <= 127) {
            heldNotes_[static_cast<std::size_t>(e.note >> 5)] &= ~(1u << (e.note & 31));
        } else if (e.kind == VoiceMidiEvent::Kind::AllOff) {
            heldNotes_.fill(0u);
        } else if (e.kind == VoiceMidiEvent::Kind::PitchBend) {
            pitchBend_ = e.value;
        } else if (e.kind == VoiceMidiEvent::Kind::ModWheel) {
            modWheel_ = e.value;
        } else if (e.kind == VoiceMidiEvent::Kind::Sustain) {
            sustain_ = (e.note != 0);
        }
    }

    void replayMidiState(VoiceEngineVariant& slot) const noexcept {
        for (int w = 0; w < 4; ++w) {
            const std::uint32_t word = heldNotes_[static_cast<std::size_t>(w)];
            if (word == 0u) continue;
            for (int b = 0; b < 32; ++b) {
                if ((word & (1u << b)) != 0u) {
                    dispatchMidiSlot(slot, {VoiceMidiEvent::Kind::On, (w << 5) + b, 1.0f, 0});
                }
            }
        }
        if (std::fabs(pitchBend_) > 1e-4f) dispatchMidiSlot(slot, {VoiceMidiEvent::Kind::PitchBend, 0, pitchBend_, 0});
        if (modWheel_ > 1e-4f) dispatchMidiSlot(slot, {VoiceMidiEvent::Kind::ModWheel, 0, modWheel_, 0});
        if (sustain_) dispatchMidiSlot(slot, {VoiceMidiEvent::Kind::Sustain, 1, 1.0f, 0});
    }

    float fs_ = 48000.0f;
    int latencySamples_ = 0;
    HardwareCircuitOptions hwOpts_{};
    AutoChordConfig chordCfg_{};
    DualEngineConfig dualCfg_{};
    float retuneSpeedMs_ = -1.0f;
    bool formantPreserve_ = false;
    std::array<VoiceEngineVariant, 2> slots_{};
    int activeSlot_ = 0;
    int prevSlot_ = 1;
    VoiceEngineId activeId_ = VoiceEngineId::LegacyAuto;
    int xfadeLen_ = 480;
    int xfadePos_ = 480;
    std::uint64_t inactiveTicks_ = 0;
    std::array<std::uint32_t, 4> heldNotes_{};
    float pitchBend_ = 0.0f;
    float modWheel_ = 0.0f;
    bool sustain_ = false;
};

}  // namespace robovox
