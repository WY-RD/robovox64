// ROBOVOX-64 v2.0 Layer 3 Engine: LegacyVintageEngine (100% SHA256 bit-exact v1.1.0/v1.2.0 7-carrier path).
// Pure C++20 header-only, zero heap allocation.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>

#include "../CarrierSynth.h"
#include "../EuroVocalist.h"
#include "../VintageVocoder.h"
#include "../core/PostCharacterChain.h"
#include "../core/VoiceAnalysisBus.h"

namespace robovox {

class LegacyVintageEngine {
public:
    static constexpr int kBands = VintageVocoder::kBands;

    struct EngineTargets {
        bool effRetro = false;
        bool drySpeechChip = false;
        float chip = 0.0f;
        float dl = 0.0f;
        float df = 0.0f;
        float fm = 0.0f;
        float korg = 0.0f;
        float votrax = 0.0f;
        float talker = 0.0f;
        float vocalist = 0.0f;
    };

    static float computeChipGrit(float crush) noexcept { return std::clamp((crush - 0.25f) / 0.20f, 0.0f, 1.0f); }
    static float computeChipTube(float resonance) noexcept { return std::clamp((resonance - 9.0f) / 2.0f, 0.0f, 1.0f); }
    static float computeChipSub(float formant, float resonance) noexcept {
        const float fFactor = std::clamp((-0.1f - formant) / 0.5f, 0.0f, 1.0f);
        const float rFactor = 1.0f - computeChipTube(resonance);
        return fFactor * rFactor;
    }
    static float computeVotraxRaw(float datarate, float crush, bool dryChip) noexcept {
        if (!dryChip) return 0.0f;
        const float dFactor = std::clamp((32.0f - datarate) / 4.0f, 0.0f, 1.0f);
        const float cFactor = std::clamp((crush - 0.64f) / 0.04f, 0.0f, 1.0f);
        return dFactor * cFactor;
    }
    static float computeDigitalLove(float datarate, float formant, float chorus) noexcept {
        const float dFactor = std::clamp((datarate - 135.0f) / 25.0f, 0.0f, 1.0f);
        const float fFactor = std::clamp((formant - 0.3f) / 0.5f, 0.0f, 1.0f);
        const float cFactor = std::clamp((chorus - 0.20f) / 0.15f, 0.0f, 1.0f);
        return dFactor * fFactor * cFactor;
    }
    static float computeTalkboxMorph(float resonance, float datarate, float consonant, float chorus) noexcept {
        const float rFactor = std::clamp((resonance - 10.5f) / 1.0f, 0.0f, 1.0f);
        const float dFactor = std::clamp((datarate - 75.0f) / 25.0f, 0.0f, 1.0f);
        const float consFactor = std::clamp((consonant - 0.35f) / 0.10f, 0.0f, 1.0f);
        const float chorFactor = std::clamp((0.24f - chorus) / 0.05f, 0.0f, 1.0f);
        return rFactor * dFactor * consFactor * chorFactor;
    }
    static float computeDx100Split(float resonance, float datarate) noexcept {
        const float rSplit = std::clamp((resonance - 12.2f) / 1.0f, 0.0f, 1.0f);
        const float dSplit = std::clamp((datarate - 125.0f) / 20.0f, 0.0f, 1.0f);
        return rSplit * dSplit;
    }
    static float computeDanceFloor(float resonance, float datarate, float consonant, float chorus) noexcept {
        const float tb = computeTalkboxMorph(resonance, datarate, consonant, chorus);
        return tb * (1.0f - computeDx100Split(resonance, datarate));
    }
    static float computeDx100Talkbox(float resonance, float datarate, float consonant, float chorus) noexcept {
        const float tb = computeTalkboxMorph(resonance, datarate, consonant, chorus);
        return tb * computeDx100Split(resonance, datarate);
    }
    static float snapAMajorDiscovery(float midiNote) noexcept {
        static constexpr std::array<int, 7> kAMajor{{1, 2, 4, 6, 8, 9, 11}};
        return ScaleQuantizer::snapToScale(midiNote, kAMajor.data(), static_cast<int>(kAMajor.size()), 2);
    }
    static float snapDMinorFunk(float midiNote) noexcept {
        static constexpr std::array<int, 5> kDMinorPentatonic{{0, 2, 5, 7, 9}};
        return ScaleQuantizer::snapToScale(midiNote, kDMinorPentatonic.data(), static_cast<int>(kDMinorPentatonic.size()), 3);
    }
    static float snapRydeenKey(float midiNote) noexcept {
        static constexpr std::array<int, 7> kFmajDmin{{0, 2, 4, 5, 7, 9, 10}};
        return ScaleQuantizer::snapToScale(midiNote, kFmajDmin.data(), static_cast<int>(kFmajDmin.size()), 2);
    }
    static float snapGMinorEuro(float midiNote) noexcept {
        static constexpr std::array<int, 7> kGMinor{{0, 2, 3, 5, 7, 9, 10}};
        return ScaleQuantizer::snapToScale(midiNote, kGMinor.data(), static_cast<int>(kGMinor.size()), 2);
    }

    static EngineTargets computeEngineTargets(const RobovoxParams& params) noexcept {
        const bool retro = params.character == Character::Retro;
        switch (params.carrier) {
            case CarrierModel::Osc3x:
                return {retro, false, 0.0f,
                        !retro ? computeDigitalLove(params.datarate, params.formant, params.chorus) : 0.0f,
                        0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f};
            case CarrierModel::SpeechLsi:
                return {true, true, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                        computeVotraxRaw(params.datarate, params.crush, true), 0.0f, 0.0f};
            case CarrierModel::MoogTalk:
                return {false, false, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f};
            case CarrierModel::Dx100Fm:
                return {false, false, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f};
            case CarrierModel::KorgFormant:
                return {false, false, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f};
            case CarrierModel::DigitechTalker:
                return {false, false, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f};
            case CarrierModel::EuroVocalist:
                return {false, false, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f};
            case CarrierModel::Auto:
            default: {
                const bool dryChip = retro && (params.chorus <= 0.01f);
                const float dl = !retro ? computeDigitalLove(params.datarate, params.formant, params.chorus) : 0.0f;
                const float df = !retro ? computeDanceFloor(params.resonance, params.datarate, params.consonant, params.chorus) : 0.0f;
                const float fm = !retro ? computeDx100Talkbox(params.resonance, params.datarate, params.consonant, params.chorus) : 0.0f;
                const float votrax = computeVotraxRaw(params.datarate, params.crush, dryChip);
                return {retro, dryChip, dryChip ? 1.0f : 0.0f, dl, df, fm, 0.0f, votrax, 0.0f, 0.0f};
            }
        }
    }

    static float initialRestNote(const RobovoxParams& params) noexcept {
        const auto targets = computeEngineTargets(params);
        const float subInit = computeChipSub(params.formant, params.resonance);
        return (targets.drySpeechChip && subInit > 0.5f) ? (VoiceAnalysisBus::kRestNote - 1.0f) : VoiceAnalysisBus::kRestNote;
    }

    void prepare(float sampleRate, int latencySamples) noexcept {
        fs_ = std::clamp(sampleRate, 8000.0f, 384000.0f);
        carrier_.prepare(fs_);
        vocalist_.prepare(fs_);
        vocoder_.prepare(fs_, latencySamples);
        heilHpf_.reset();
        updateHeilHpf();
        vactrolEnv_ = 0.0f;
        vactrolAtk_ = std::exp(-1.0f / (0.003f * fs_));
        vactrolRel_ = std::exp(-1.0f / (0.065f * fs_));
        vsmPauseGain_ = 1.0f;
        attackGate_ = std::exp(-1.0f / (0.002f * fs_));
        releaseGate_ = std::exp(-1.0f / (0.030f * fs_));
        chipSmooth_.setTime(0.008f, fs_);
        gritSmooth_.setTime(0.008f, fs_);
        tubeSmooth_.setTime(0.008f, fs_);
        subSmooth_.setTime(0.008f, fs_);
        dlSmooth_.setTime(0.008f, fs_);
        dfSmooth_.setTime(0.008f, fs_);
        fmSmooth_.setTime(0.008f, fs_);
        korgSmooth_.setTime(0.008f, fs_);
        votraxSmooth_.setTime(0.008f, fs_);
        talkerSmooth_.setTime(0.008f, fs_);
        vocalistSmooth_.setTime(0.008f, fs_);
    }

    void reset(const RobovoxParams& params, ScaleConfig scaleCfg, PostCharacterChain& post) noexcept {
        carrier_.reset();
        vocalist_.reset();
        vocoder_.reset();
        heilHpf_.reset();
        vactrolEnv_ = 0.0f;
        vsmPauseGain_ = 1.0f;
        octaveShift_ = 0;

        const auto targets = computeEngineTargets(params);
        const float subInit = computeChipSub(params.formant, params.resonance);
        chipSmooth_.snap(targets.chip);
        gritSmooth_.snap(computeChipGrit(params.crush));
        tubeSmooth_.snap(computeChipTube(params.resonance));
        subSmooth_.snap(subInit);
        dlSmooth_.snap(targets.dl);
        dfSmooth_.snap(targets.df);
        fmSmooth_.snap(targets.fm);
        korgSmooth_.snap(targets.korg);
        votraxSmooth_.snap(targets.votrax);
        talkerSmooth_.snap(targets.talker);
        vocalistSmooth_.snap(targets.vocalist);

        pushMorphsToDsp(params, chipSmooth_.value(), gritSmooth_.value(), tubeSmooth_.value(), subSmooth_.value(),
                        dlSmooth_.value(), dfSmooth_.value(), fmSmooth_.value(), korgSmooth_.value(),
                        votraxSmooth_.value(), talkerSmooth_.value(), vocalistSmooth_.value(), !targets.effRetro,
                        targets.drySpeechChip, post);
        const float restNote = initialRestNote(params);
        updateAutoTarget(params, scaleCfg, restNote, restNote, true);
    }

    void setHardwareCircuitOptions(HardwareCircuitOptions opts) noexcept {
        hwOpts_.vsm201PauseGate = opts.vsm201PauseGate;
        hwOpts_.heilDriverHpfHz = (opts.heilDriverHpfHz > 20.0f) ? std::clamp(opts.heilDriverHpfHz, 80.0f, 1200.0f) : 0.0f;
        hwOpts_.korgVactrolAsym = opts.korgVactrolAsym;
        updateHeilHpf();
    }

    void setAutoChordConfig(AutoChordConfig cfg) noexcept {
        chordCfg_ = cfg;
        if (chordCfg_.mode == AutoChordMode::Off) {
            carrier_.setAutoChordNotes(nullptr, 1);
            vocalist_.setAutoChordNotes(nullptr, 1);
        }
    }

    void setHardTuneOptions(float retuneSpeedMs, bool formantPreserve) noexcept {
        vocalist_.setHardTuneOptions(retuneSpeedMs, formantPreserve);
    }

    void setParams(const RobovoxParams& params, ScaleConfig scaleCfg, float pitchMidi, float pitchQuant,
                   std::uint64_t clock, PostCharacterChain& post) noexcept {
        const auto targets = computeEngineTargets(params);
        const float gritTarget = computeChipGrit(params.crush);
        const float tubeTarget = computeChipTube(params.resonance);
        const float subTarget = computeChipSub(params.formant, params.resonance);
        carrier_.setManual(params.mode == Mode::Manual);
        vocalist_.setManual(params.mode == Mode::Manual);
        vocalist_.setParams(params.robot, params.resonance, params.datarate, params.formant, params.consonant);
        carrier_.setRetro(targets.effRetro);
        vocoder_.setRetro(targets.effRetro);
        vocoder_.setParams(params.resonance, params.datarate, params.formant);
        carrier_.setDrySpeechChip(targets.drySpeechChip);
        vocoder_.setDrySpeechChip(targets.drySpeechChip);
        if (clock == 0) {
            chipSmooth_.snap(targets.chip);
            gritSmooth_.snap(gritTarget);
            tubeSmooth_.snap(tubeTarget);
            subSmooth_.snap(subTarget);
            dlSmooth_.snap(targets.dl);
            dfSmooth_.snap(targets.df);
            fmSmooth_.snap(targets.fm);
            korgSmooth_.snap(targets.korg);
            votraxSmooth_.snap(targets.votrax);
            talkerSmooth_.snap(targets.talker);
            vocalistSmooth_.snap(targets.vocalist);
            pushMorphsToDsp(params, targets.chip, gritTarget, tubeTarget, subTarget,
                            targets.dl, targets.df, targets.fm, targets.korg, targets.votrax, targets.talker,
                            targets.vocalist, !targets.effRetro, targets.drySpeechChip, post);
        } else {
            pushMorphsToDsp(params, chipSmooth_.value(), gritSmooth_.value(), tubeSmooth_.value(), subSmooth_.value(),
                            dlSmooth_.value(), dfSmooth_.value(), fmSmooth_.value(), korgSmooth_.value(),
                            votraxSmooth_.value(), talkerSmooth_.value(), vocalistSmooth_.value(), !targets.effRetro,
                            targets.drySpeechChip, post);
        }
        updateAutoTarget(params, scaleCfg, pitchMidi, pitchQuant, clock == 0);
    }

    void onMidiEvent(const VoiceMidiEvent& e) noexcept {
        if (e.kind == VoiceMidiEvent::Kind::On) {
            carrier_.noteOn(e.note);
            vocalist_.noteOn(e.note);
        } else if (e.kind == VoiceMidiEvent::Kind::Off) {
            carrier_.noteOff(e.note);
            vocalist_.noteOff(e.note);
        } else if (e.kind == VoiceMidiEvent::Kind::AllOff) {
            carrier_.allNotesOff();
            vocalist_.allNotesOff();
        } else if (e.kind == VoiceMidiEvent::Kind::PitchBend) {
            carrier_.setPitchBendSemitones(e.value);
            vocalist_.setPitchBendSemitones(e.value);
        } else if (e.kind == VoiceMidiEvent::Kind::ModWheel) {
            carrier_.setVibratoDepth(e.value);
            vocalist_.setVibratoDepth(e.value);
        } else if (e.kind == VoiceMidiEvent::Kind::Sustain) {
            vocoder_.setFormantFreeze(e.note != 0);
        }
    }

    void updateAutoTarget(const RobovoxParams& params, ScaleConfig scaleCfg, float pitchMidi, float pitchQuant,
                          bool immediate) noexcept {
        const float r = params.robot;
        const auto targets = computeEngineTargets(params);
        const float chipSub = computeChipSub(params.formant, params.resonance);
        float target = (1.0f - 2.0f * r) * pitchMidi + 2.0f * r * pitchQuant;
        const float snapBlend = std::clamp(r / 0.50f, 0.0f, 1.0f);
        if (scaleCfg.scale != ScaleId::AutoLegacy || scaleCfg.octaveGravity > 0.01f) {
            const float gravMidi = (scaleCfg.octaveGravity > 0.01f)
                                       ? ScaleQuantizer::applyOctaveGravity(pitchQuant, scaleCfg.targetMedianMidi,
                                                                              scaleCfg.octaveGravity, octaveShift_)
                                       : pitchQuant;
            const float snapped = (scaleCfg.scale != ScaleId::AutoLegacy)
                                      ? ScaleQuantizer::snapConfig(gravMidi, scaleCfg)
                                      : gravMidi;
            target = (1.0f - snapBlend) * pitchMidi + snapBlend * snapped;
        } else if (targets.dl > 0.5f) {
            const float lifted = std::clamp(57.0f + 0.75f * (pitchQuant - 51.0f), 52.0f, 64.0f);
            target = (1.0f - snapBlend) * pitchMidi + snapBlend * snapAMajorDiscovery(lifted);
        } else if (targets.korg > 0.5f) {
            const float lifted = std::clamp(53.0f + 0.72f * (pitchQuant - 51.0f), 50.0f, 62.0f);
            target = (1.0f - snapBlend) * pitchMidi + snapBlend * snapRydeenKey(lifted);
        } else if (targets.df > 0.5f || targets.fm > 0.5f) {
            const float lifted = std::clamp(50.0f + 0.85f * (pitchQuant - 50.0f), 38.0f, 62.0f);
            target = (1.0f - snapBlend) * pitchMidi + snapBlend * snapDMinorFunk(lifted);
        } else if (targets.talker > 0.5f) {
            const float lifted = std::clamp(50.0f + 0.75f * (pitchQuant - 51.0f), 45.0f, 61.0f);
            const float snapped = snapAMajorDiscovery(lifted);
            const float collapse = std::clamp((r - 0.94f) / 0.06f, 0.0f, 1.0f);
            target = (1.0f - snapBlend) * pitchMidi + snapBlend * (snapped + collapse * (49.0f - snapped));
        } else if (targets.vocalist > 0.5f) {
            float folded = pitchQuant;
            while (folded < 49.5f) folded += 12.0f;
            while (folded > 69.0f) folded -= 12.0f;
            const float snapped = snapGMinorEuro(folded);
            const float collapse = std::clamp((r - 0.94f) / 0.06f, 0.0f, 1.0f);
            target = (1.0f - snapBlend) * pitchMidi + snapBlend * (snapped + collapse * (58.0f - snapped));
        } else if (r > 0.5f) {
            const float alpha = 2.0f * (r - 0.5f);
            const float span = (targets.drySpeechChip && r < 0.995f) ? std::max(1.0f - alpha, 0.22f) : (1.0f - alpha);
            const float baseNote = (targets.drySpeechChip && chipSub > 0.5f)
                                       ? (VoiceAnalysisBus::kRestNote - 1.0f)
                                       : VoiceAnalysisBus::kRestNote;
            target = std::round(baseNote + span * (pitchQuant - baseNote));
        }
        pendingAutoTarget_ = target;
        if (chordCfg_.mode != AutoChordMode::Off && params.mode == Mode::Auto) {
            std::array<float, 4> chordNotes{};
            const int n = AutoChordHarmonizer::buildVoicing(pendingAutoTarget_, scaleCfg, chordCfg_, chordNotes);
            carrier_.setAutoChordNotes(chordNotes.data(), n);
            vocalist_.setAutoChordNotes(chordNotes.data(), n);
        } else {
            carrier_.setAutoChordNotes(nullptr, 1);
            vocalist_.setAutoChordNotes(nullptr, 1);
        }
        vocalist_.setAutoTarget(pendingAutoTarget_, immediate);
        if (!targets.drySpeechChip || immediate) {
            carrier_.setAutoTarget(pendingAutoTarget_);
        }
    }

    EngineOutput tick(const VoiceAnalysisFrame& frame, const RobovoxParams& params, ScaleConfig scaleCfg,
                      const float* extCarrier, PostCharacterChain& post, bool syncPostMorphs) noexcept {
        if (frame.pitchFrameUpdated) {
            updateAutoTarget(params, scaleCfg, frame.pitchMidi, frame.pitchQuant, frame.pitchOnset);
        }
        vocoder_.pushLpcModulator(frame.rawSample);

        const auto targets = computeEngineTargets(params);
        const float chipMorph = chipSmooth_.tick(targets.chip);
        const float chipGrit = gritSmooth_.tick(computeChipGrit(params.crush));
        const float chipTube = tubeSmooth_.tick(computeChipTube(params.resonance));
        const float chipSub = subSmooth_.tick(computeChipSub(params.formant, params.resonance));
        const float dlMorph = dlSmooth_.tick(targets.dl);
        const float dfMorph = dfSmooth_.tick(targets.df);
        const float fmMorph = fmSmooth_.tick(targets.fm);
        const float korgMorph = korgSmooth_.tick(targets.korg);
        const float votraxMorph = votraxSmooth_.tick(targets.votrax);
        const float talkerMorph = talkerSmooth_.tick(targets.talker);
        const float vocalistMorph = vocalistSmooth_.tick(targets.vocalist);

        const float ens = (!targets.effRetro && params.mode == Mode::Manual)
                              ? std::clamp((params.chorus - 0.30f) / 0.30f, 0.0f, 1.0f)
                              : 0.0f;
        carrier_.setStringEnsemble(ens);
        carrier_.setChipMorph(chipMorph);
        vocoder_.setChipMorph(chipMorph);
        carrier_.setChipGrit(chipGrit);
        vocoder_.setChipGrit(chipGrit);
        carrier_.setChipTube(chipTube);
        vocoder_.setChipTube(chipTube);
        carrier_.setChipSub(chipSub);
        vocoder_.setChipSub(chipSub);
        carrier_.setDigitalLove(dlMorph);
        vocoder_.setDigitalLove(dlMorph);
        carrier_.setDanceFloor(dfMorph);
        vocoder_.setDanceFloor(dfMorph);
        carrier_.setDx100Fm(fmMorph);
        vocoder_.setDx100Fm(fmMorph);
        carrier_.setKorgFormant(korgMorph);
        vocoder_.setKorgFormant(korgMorph);
        carrier_.setVotraxMorph(votraxMorph);
        vocoder_.setVotraxMorph(votraxMorph);
        carrier_.setTalkerMorph(talkerMorph);
        vocoder_.setTalkerMorph(talkerMorph);

        if (syncPostMorphs) {
            post.configureLegacyMorphs(chipMorph, chipGrit, chipSub, dlMorph,
                                       std::clamp(dfMorph + fmMorph, 0.0f, 1.0f),
                                       korgMorph, talkerMorph, vocalistMorph,
                                       targets.effRetro, targets.drySpeechChip);
        }

        if (frame.syllableOnset) carrier_.triggerOnsetScoop();

        const float speechNoise = (targets.effRetro ? 0.032f : 0.018f) * frame.speechActive * frame.consParam;
        const float noiseAmt = frame.noiseGateRaw * (targets.effRetro ? 0.65f : 1.0f);
        const float fullCar = carrier_.tick(noiseAmt, speechNoise);
        const bool useSplitVuv = !targets.drySpeechChip || chipSub > 0.5f || votraxMorph > 0.5f;

        float wet = 0.0f;
        if (extCarrier != nullptr) {
            const float scSample = hwOpts_.heilDriverHpfHz > 20.0f ? heilHpf_.highpass(*extCarrier) : *extCarrier;
            wet = vocoder_.process(frame.drySample, scSample, 0.0f);
        } else {
            wet = !useSplitVuv
                      ? vocoder_.process(frame.drySample, fullCar, carrier_.lastSubChest())
                      : vocoder_.process(frame.drySample, carrier_.lastVoicedSample(), carrier_.lastSubChest(),
                                         carrier_.lastNoiseSample(), noiseAmt);
            vocalist_.pushInput(frame.drySample, frame.f0Hz, frame.pitchValid, frame.fricative);
            if (vocalistMorph > 0.0001f) {
                const float vocOut = vocalist_.processOutput();
                wet = (1.0f - vocalistMorph) * wet + vocalistMorph * vocOut;
            }
            if (hwOpts_.heilDriverHpfHz > 20.0f) {
                wet = heilHpf_.highpass(wet);
            }
        }
        if (hwOpts_.korgVactrolAsym) {
            const float absW = std::fabs(wet);
            const float coef = absW > vactrolEnv_ ? vactrolAtk_ : vactrolRel_;
            vactrolEnv_ = absW + coef * (vactrolEnv_ - absW);
            const float vactrolScale = 0.72f + 0.45f * std::clamp(vactrolEnv_ * 2.2f, 0.0f, 1.0f);
            wet *= vactrolScale;
        }
        if (hwOpts_.vsm201PauseGate) {
            const float targetGate = (frame.envelope > 0.015f) ? 1.0f : 0.0f;
            const float gCoef = targetGate > vsmPauseGain_ ? attackGate_ : releaseGate_;
            vsmPauseGain_ = targetGate + gCoef * (vsmPauseGain_ - targetGate);
            wet *= vsmPauseGain_;
        }
        if (targets.drySpeechChip && vocoder_.didSampleFrame()) {
            carrier_.setAutoTarget(pendingAutoTarget_);
        }

        float bleedScale = !targets.effRetro
                               ? std::max(0.28f, 1.12f - 0.28f * dlMorph - 0.34f * korgMorph - 0.48f * talkerMorph)
                               : (chipGrit >= 0.9999f ? (3.0f - 0.7f * chipMorph)
                                                      : (3.0f - (1.0f - 0.35f * chipSub - 0.3f * chipGrit) * chipMorph));
        if (vocalistMorph > 0.0001f) {
            const float vocBleedAtten = (params.mode == Mode::Manual) ? 1.0f : 0.72f;
            bleedScale *= (1.0f - vocBleedAtten * vocalistMorph);
        }

        EngineOutput out;
        out.left = wet;
        out.right = wet;
        out.isStereo = false;
        out.bleedScale = bleedScale;
        out.chipMorphForBleed = chipMorph;
        out.activePitchMidi = (vocalistMorph > 0.5f) ? vocalist_.currentAutoPitch() : carrier_.currentAutoPitch();
        return out;
    }

    void flush() noexcept { vocalist_.flush(); }

    float bandEnvelope(int band) const noexcept { return vocoder_.bandEnvelope(band); }
    bool isFormantFrozen() const noexcept { return vocoder_.isFormantFrozen(); }
    float chipMorph() const noexcept { return chipSmooth_.value(); }
    float dlMorph() const noexcept { return dlSmooth_.value(); }
    float dfMorph() const noexcept { return dfSmooth_.value(); }
    float fmMorph() const noexcept { return fmSmooth_.value(); }
    float korgMorph() const noexcept { return korgSmooth_.value(); }
    float talkerMorph() const noexcept { return talkerSmooth_.value(); }
    float vocalistMorph() const noexcept { return vocalistSmooth_.value(); }

private:
    void pushMorphsToDsp(const RobovoxParams& params, float chip, float grit, float tube, float sub,
                         float dl, float df, float fm, float korg, float votrax, float talker,
                         float vocalist, bool modernChar, bool drySpeechChip, PostCharacterChain& post) noexcept {
        const float ens = (modernChar && params.mode == Mode::Manual)
                              ? std::clamp((params.chorus - 0.30f) / 0.30f, 0.0f, 1.0f)
                              : 0.0f;
        carrier_.setStringEnsemble(ens);
        carrier_.setChipMorph(chip);
        vocoder_.setChipMorph(chip);
        carrier_.setChipGrit(grit);
        vocoder_.setChipGrit(grit);
        carrier_.setChipTube(tube);
        vocoder_.setChipTube(tube);
        carrier_.setChipSub(sub);
        vocoder_.setChipSub(sub);
        carrier_.setDigitalLove(dl);
        vocoder_.setDigitalLove(dl);
        carrier_.setDanceFloor(df);
        vocoder_.setDanceFloor(df);
        carrier_.setDx100Fm(fm);
        vocoder_.setDx100Fm(fm);
        carrier_.setKorgFormant(korg);
        vocoder_.setKorgFormant(korg);
        carrier_.setVotraxMorph(votrax);
        vocoder_.setVotraxMorph(votrax);
        carrier_.setTalkerMorph(talker);
        vocoder_.setTalkerMorph(talker);
        post.configureLegacyMorphs(chip, grit, sub, dl, std::clamp(df + fm, 0.0f, 1.0f),
                                   korg, talker, vocalist, !modernChar, drySpeechChip);
    }

    void updateHeilHpf() noexcept {
        if (hwOpts_.heilDriverHpfHz > 20.0f) {
            heilHpf_.setCoefficients(hwOpts_.heilDriverHpfHz, 0.7071f, fs_);
        }
    }

    float fs_ = 48000.0f;
    CarrierSynth carrier_;
    EuroVocalist vocalist_;
    VintageVocoder vocoder_;
    CytomicSVF heilHpf_;
    HardwareCircuitOptions hwOpts_{};
    AutoChordConfig chordCfg_{};
    int octaveShift_ = 0;
    OnePole chipSmooth_, gritSmooth_, tubeSmooth_, subSmooth_, dlSmooth_, dfSmooth_, fmSmooth_, korgSmooth_, votraxSmooth_, talkerSmooth_, vocalistSmooth_;
    float pendingAutoTarget_ = VoiceAnalysisBus::kRestNote;
    float vactrolEnv_ = 0.0f, vactrolAtk_ = 0.99f, vactrolRel_ = 0.999f;
    float vsmPauseGain_ = 1.0f, attackGate_ = 0.99f, releaseGate_ = 0.999f;
};

}  // namespace robovox
