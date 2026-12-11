// ROBOVOX-64 — plugin-layer tests (no host): bus layouts, state round-trip, oversized blocks, MIDI slicing.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

#include <juce_audio_processors/juce_audio_processors.h>

#include "PluginEditor.h"
#include "PluginProcessor.h"

namespace {

int failures = 0;

void check(bool ok, const char* what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) ++failures;
}

bool allFinite(const juce::AudioBuffer<float>& b) {
    for (int ch = 0; ch < b.getNumChannels(); ++ch) {
        for (int i = 0; i < b.getNumSamples(); ++i) {
            if (!std::isfinite(b.getSample(ch, i))) return false;
        }
    }
    return true;
}

void fillSaw(juce::AudioBuffer<float>& b, float hz, double fs) {
    for (int i = 0; i < b.getNumSamples(); ++i) {
        const auto phase = static_cast<float>(std::fmod(static_cast<double>(i) * hz / fs, 1.0));
        for (int ch = 0; ch < b.getNumChannels(); ++ch) b.setSample(ch, i, 0.25f * (2.0f * phase - 1.0f));
    }
}

void testBuses() {
    RobovoxAudioProcessor p;
    using Set = juce::AudioChannelSet;
    auto layout = [](Set in, Set out, Set sc = Set::disabled()) {
        juce::AudioProcessor::BusesLayout l;
        l.inputBuses.add(in);
        l.inputBuses.add(sc);
        l.outputBuses.add(out);
        return l;
    };
    check(p.checkBusesLayoutSupported(layout(Set::mono(), Set::mono())), "bus mono->mono");
    check(p.checkBusesLayoutSupported(layout(Set::mono(), Set::stereo())), "bus mono->stereo");
    check(p.checkBusesLayoutSupported(layout(Set::stereo(), Set::stereo())), "bus stereo->stereo");
    check(!p.checkBusesLayoutSupported(layout(Set::stereo(), Set::mono())), "bus stereo->mono rejected");
    check(p.checkBusesLayoutSupported(layout(Set::stereo(), Set::stereo(), Set::stereo())), "bus stereo+sidechain->stereo");
    check(p.checkBusesLayoutSupported(layout(Set::mono(), Set::stereo(), Set::mono())), "bus mono+monoSidechain->stereo");
}

void testStateRoundTrip() {
    RobovoxAudioProcessor a;
    a.state().getParameter(robovox::param::kMode)->setValueNotifyingHost(1.0f);
    a.state().getParameter(robovox::param::kCharacter)->setValueNotifyingHost(1.0f);
    a.state().getParameter(robovox::param::kResonance)->setValueNotifyingHost(0.25f);
    juce::MemoryBlock blob;
    a.getStateInformation(blob);

    RobovoxAudioProcessor b;
    b.setStateInformation(blob.getData(), static_cast<int>(blob.getSize()));
    const float mode = b.state().getRawParameterValue(robovox::param::kMode)->load();
    const float character = b.state().getRawParameterValue(robovox::param::kCharacter)->load();
    const float res = b.state().getRawParameterValue(robovox::param::kResonance)->load();
    check(mode == 1.0f, "state restores mode=MANUAL");
    check(character == 1.0f, "state restores character=RETRO");
    check(std::abs(res - (3.0f + 0.25f * 15.0f)) < 1e-3f, "state restores resonance");
}

void testOversizedAndEmptyBlocks() {
    RobovoxAudioProcessor p;
    p.prepareToPlay(48000.0, 128);
    juce::MidiBuffer midi;
    juce::AudioBuffer<float> empty(2, 0);
    p.processBlock(empty, midi);
    juce::AudioBuffer<float> big(2, 4096);  // 32x the prepared block size
    fillSaw(big, 150.0f, 48000.0);
    p.processBlock(big, midi);
    check(allFinite(big), "oversized block finite");
    check(big.getMagnitude(0, big.getNumSamples()) > 1e-3f, "oversized block produces output");
}

void testManualMidiSlicing() {
    RobovoxAudioProcessor p;
    p.state().getParameter(robovox::param::kMode)->setValueNotifyingHost(1.0f);
    p.state().getParameter(robovox::param::kConsonant)->setValueNotifyingHost(0.0f);
    p.prepareToPlay(48000.0, 512);
    juce::AudioBuffer<float> buf(2, 512);
    juce::MidiBuffer none;
    for (int i = 0; i < 40; ++i) {
        fillSaw(buf, 150.0f, 48000.0);
        p.processBlock(buf, none);
    }
    const float silent = buf.getRMSLevel(0, 0, 512);

    juce::MidiBuffer on;
    on.addEvent(juce::MidiMessage::noteOn(1, 53, 0.8f), 100);
    on.addEvent(juce::MidiMessage::noteOn(1, 60, 0.8f), 300);
    float rms = 0.0f;
    for (int i = 0; i < 40; ++i) {
        fillSaw(buf, 150.0f, 48000.0);
        p.processBlock(buf, i == 0 ? on : none);
        rms = buf.getRMSLevel(0, 0, 512);
    }
    const auto& eng = p.engine();
    check((eng.getActiveNotesWord(1) & ((1u << (53 - 32)) | (1u << (60 - 32)))) != 0u, "notes held after note-on");
    check(rms > silent * 4.0f + 1e-4f, "MANUAL output rises with held notes");

    juce::MidiBuffer off;
    off.addEvent(juce::MidiMessage::noteOn(1, 53, static_cast<juce::uint8>(0)), 10);  // velocity 0 = note-off
    off.addEvent(juce::MidiMessage::allNotesOff(1), 20);
    fillSaw(buf, 150.0f, 48000.0);
    p.processBlock(buf, off);
    check(eng.getActiveNotesWord(1) == 0u, "vel0 note-off + allNotesOff clear notes");
    check(p.midiEventCount() == 4u, "MIDI activity counter");
}

void testMonoOut() {
    RobovoxAudioProcessor p;
    juce::AudioProcessor::BusesLayout l;
    l.inputBuses.add(juce::AudioChannelSet::mono());
    l.inputBuses.add(juce::AudioChannelSet::disabled());
    l.outputBuses.add(juce::AudioChannelSet::mono());
    check(p.setBusesLayout(l), "set mono->mono layout");
    p.prepareToPlay(44100.0, 1);
    juce::AudioBuffer<float> buf(1, 333);
    fillSaw(buf, 200.0f, 44100.0);
    juce::MidiBuffer midi;
    p.processBlock(buf, midi);
    check(allFinite(buf), "mono out finite with block size 1 prepared");
}

void testPresets() {
    RobovoxAudioProcessor p;
    check(p.getNumPrograms() == robovox::kNumPresets && robovox::kNumPresets == 16, "preset count == 16");
    check(p.getCurrentProgram() == 0, "initial preset index == 0");
    check(p.getProgramName(1) == "02: CYBER PRIMATE", "preset 1 name == 02: CYBER PRIMATE");
    check(p.getProgramName(2) == "03: PRIMATE OPEN (CLASSIC)", "preset 2 name == 03: PRIMATE OPEN (CLASSIC)");
    check(p.getProgramName(3) == "04: PRIMATE TUBE (CLEAN CHIP)", "preset 3 name == 04: PRIMATE TUBE (CLEAN CHIP)");
    check(p.getProgramName(4) == "05: PRIMATE GRIT (CHIP)", "preset 4 name == 05: PRIMATE GRIT (CHIP)");
    check(p.getProgramName(5) == "06: PRIMATE AMBIENT (3xOSC)", "preset 5 name == 06: PRIMATE AMBIENT (3xOSC)");
    check(p.getProgramName(10) == "11: LOVE DIGITAL", "preset 10 name == 11: LOVE DIGITAL");
    check(p.getProgramName(11) == "12: FUNK FLOOR TB", "preset 11 name == 12: FUNK FLOOR TB");
    check(p.getProgramName(12) == "13: MAINFRAME LOVE FM", "preset 12 name == 13: MAINFRAME LOVE FM");
    check(p.getProgramName(13) == "14: THUNDER GOD CRY", "preset 13 name == 14: THUNDER GOD CRY");
    check(p.getProgramName(14) == "15: FASTER STRONGER LPC", "preset 14 name == 15: FASTER STRONGER LPC");
    check(p.getProgramName(15) == "16: EURO BLUE 98", "preset 15 name == 16: EURO BLUE 98");

    auto* carrierParam = dynamic_cast<juce::AudioParameterChoice*>(p.state().getParameter(robovox::param::kCarrier));
    check(carrierParam != nullptr, "kCarrier AudioParameterChoice exists in APVTS layout");
    if (carrierParam != nullptr) {
        check(carrierParam->choices.size() == 8 && carrierParam->choices[5] == "3-BAND RES" &&
                  carrierParam->choices[6] == "LPC-24 TALK" && carrierParam->choices[7] == "EURO VOCALIST",
              "kCarrier has 8 choices with 3-BAND RES [5], LPC-24 TALK [6], EURO VOCALIST [7]");
    }

    // Verify every factory preset [0..14] loads exact RobovoxPresets.h parameters into APVTS & engine.
    for (int i = 0; i < robovox::kNumPresets; ++i) {
        p.setCurrentProgram(i);
        const auto& spec = robovox::kPresets[static_cast<std::size_t>(i)];
        const auto& exp = spec.params;
        const float actMode = p.state().getRawParameterValue(robovox::param::kMode)->load();
        const float actChar = p.state().getRawParameterValue(robovox::param::kCharacter)->load();
        const float actCarrier = p.state().getRawParameterValue(robovox::param::kCarrier)->load();
        const float actRobot = p.state().getRawParameterValue(robovox::param::kRobot)->load();
        const float actRes = p.state().getRawParameterValue(robovox::param::kResonance)->load();
        const float actRate = p.state().getRawParameterValue(robovox::param::kDatarate)->load();
        const float actFmt = p.state().getRawParameterValue(robovox::param::kFormant)->load();
        const float actCons = p.state().getRawParameterValue(robovox::param::kConsonant)->load();
        const float actCrush = p.state().getRawParameterValue(robovox::param::kCrush)->load();
        const float actChor = p.state().getRawParameterValue(robovox::param::kChorus)->load();
        const float actMix = p.state().getRawParameterValue(robovox::param::kMix)->load();
        const float actOut = p.state().getRawParameterValue(robovox::param::kOutput)->load();

        const float expMode = exp.mode == robovox::Mode::Manual ? 1.0f : 0.0f;
        const float expChar = exp.character == robovox::Character::Retro ? 1.0f : 0.0f;
        const float expCarrier = static_cast<float>(static_cast<int>(exp.carrier));
        const bool match = p.getCurrentProgram() == i && !p.isCurrentPresetModified() &&
                           std::abs(actMode - expMode) < 1e-4f &&
                           std::abs(actChar - expChar) < 1e-4f &&
                           std::abs(actCarrier - expCarrier) < 1e-4f &&
                           p.engine().getCarrierModel() == exp.carrier &&
                           std::abs(actRobot - exp.robot) < 1e-3f &&
                           std::abs(actRes - exp.resonance) < 2e-2f &&
                           std::abs(actRate - exp.datarate) < 2e-1f &&
                           std::abs(actFmt - exp.formant) < 2e-2f &&
                           std::abs(actCons - exp.consonant) < 1e-3f &&
                           std::abs(actCrush - exp.crush) < 1e-3f &&
                           std::abs(actChor - exp.chorus) < 1e-3f &&
                           std::abs(actMix - exp.mix) < 1e-3f &&
                           std::abs(actOut - exp.output) < 2e-2f;
        check(match, (juce::String("preset [") + juce::String(i) + "] " + spec.name +
                      " matches RobovoxPresets.h in APVTS & engine").toRawUTF8());
    }

    p.setCurrentProgram(1);
    check(p.engine().isRetro(), "02: ELECTRONIC APEMAN activates RETRO character on engine");

    p.setCurrentProgram(10);
    check(!p.engine().isRetro(), "11: DIGITAL LOVE activates MODERN character on engine");
    check(!p.isCurrentPresetModified(), "freshly selected 11: DIGITAL LOVE is not marked modified");

    p.setCurrentProgram(11);
    check(p.engine().getCarrierModel() == robovox::CarrierModel::MoogTalk,
          "12: DANCE FLOOR sets CarrierModel::MoogTalk");

    p.setCurrentProgram(12);
    check(p.engine().getCarrierModel() == robovox::CarrierModel::Dx100Fm,
          "13: COMPUTER LOVE FM sets CarrierModel::Dx100Fm");

    p.setCurrentProgram(13);
    check(p.engine().getCarrierModel() == robovox::CarrierModel::KorgFormant,
          "14: RYDEEN JOA sets CarrierModel::KorgFormant");
    {
        p.prepareToPlay(48000.0, 512);
        juce::AudioBuffer<float> rydeenBuf(2, 4096);
        fillSaw(rydeenBuf, 174.61f, 48000.0);
        juce::MidiBuffer midi;
        p.processBlock(rydeenBuf, midi);
        check(allFinite(rydeenBuf) && rydeenBuf.getMagnitude(0, rydeenBuf.getNumSamples()) > 1e-3f,
              "14: RYDEEN JOA processes finite stereo audio through PluginProcessor");
    }

    p.setCurrentProgram(14);
    check(p.engine().getCarrierModel() == robovox::CarrierModel::DigitechTalker,
          "15: HARDER BETTER TALKER sets CarrierModel::DigitechTalker");
    {
        p.prepareToPlay(48000.0, 512);
        juce::AudioBuffer<float> talkerBuf(2, 4096);
        fillSaw(talkerBuf, 185.0f, 48000.0);
        juce::MidiBuffer midi;
        p.processBlock(talkerBuf, midi);
        check(allFinite(talkerBuf) && talkerBuf.getMagnitude(0, talkerBuf.getNumSamples()) > 1e-3f,
              "15: HARDER BETTER TALKER processes finite stereo audio through PluginProcessor");
    }

    p.setCurrentProgram(15);
    check(p.engine().getCarrierModel() == robovox::CarrierModel::EuroVocalist,
          "16: BLUE DA BA DEE sets CarrierModel::EuroVocalist");
    {
        p.prepareToPlay(48000.0, 512);
        juce::AudioBuffer<float> vocBuf(2, 4096);
        fillSaw(vocBuf, 233.08f, 48000.0);
        juce::MidiBuffer midi;
        p.processBlock(vocBuf, midi);
        check(allFinite(vocBuf) && vocBuf.getMagnitude(0, vocBuf.getNumSamples()) > 1e-3f,
              "16: BLUE DA BA DEE processes finite stereo audio through PluginProcessor");
    }

    if (auto* param = p.state().getParameter(robovox::param::kRobot)) {
        param->setValueNotifyingHost(param->convertTo0to1(0.15f));
    }
    check(p.isCurrentPresetModified(), "tweaking a parameter marks current preset as modified");

    for (int i = 0; i < robovox::kNumPresets; ++i) {
        p.setCurrentProgram(i);
        juce::MemoryBlock blob;
        p.getStateInformation(blob);
        RobovoxAudioProcessor restored;
        restored.setCurrentProgram((i + 1) % robovox::kNumPresets);
        restored.setStateInformation(blob.getData(), static_cast<int>(blob.getSize()));
        const bool ok = restored.getCurrentProgram() == i && !restored.isCurrentPresetModified() &&
                        restored.getProgramName(restored.getCurrentProgram()) == robovox::kPresets[static_cast<std::size_t>(i)].name;
        check(ok, (juce::String("state round-trip preserves preset [") + juce::String(i) + "] " +
                   robovox::kPresets[static_cast<std::size_t>(i)].name).toRawUTF8());
    }

    // Legacy state (without presetId / presetIndex attributes) matches 11: DIGITAL LOVE by parameter values.
    p.setCurrentProgram(10);
    auto legacyTree = p.state().copyState();
    legacyTree.removeProperty("presetId", nullptr);
    legacyTree.removeProperty("presetIndex", nullptr);
    legacyTree.removeProperty("presetName", nullptr);
    juce::MemoryBlock legacyBlob;
    if (auto xml = legacyTree.createXml()) RobovoxAudioProcessor::copyXmlToBinary(*xml, legacyBlob);
    RobovoxAudioProcessor legacyRestored;
    legacyRestored.setCurrentProgram(1);
    legacyRestored.setStateInformation(legacyBlob.getData(), static_cast<int>(legacyBlob.getSize()));
    check(legacyRestored.getCurrentProgram() == 10 && !legacyRestored.isCurrentPresetModified(),
          "legacy state without presetId/presetIndex resolves to 11: DIGITAL LOVE");

    // Legacy 6-choice state saved with carrier=5 (KORG RES) must still restore CarrierModel::KorgFormant under 7 choices.
    {
        p.setCurrentProgram(13);
        auto tree14 = p.state().copyState();
        tree14.removeProperty("presetId", nullptr);
        tree14.removeProperty("presetIndex", nullptr);
        tree14.removeProperty("presetName", nullptr);
        juce::MemoryBlock blob14;
        if (auto xml = tree14.createXml()) RobovoxAudioProcessor::copyXmlToBinary(*xml, blob14);
        RobovoxAudioProcessor restored14;
        restored14.setCurrentProgram(0);
        restored14.setStateInformation(blob14.getData(), static_cast<int>(blob14.getSize()));
        check(restored14.getCurrentProgram() == 13 &&
                  restored14.engine().getCarrierModel() == robovox::CarrierModel::KorgFormant &&
                  !restored14.isCurrentPresetModified(),
              "legacy 6-choice saved state with carrier=5 (KORG RES) remains compatible under 7 choices");
    }

    // Legacy 7-choice state saved with carrier=6 (DIGITECH TALKER) must restore under 8 choices.
    {
        p.setCurrentProgram(14);
        auto tree15 = p.state().copyState();
        tree15.removeProperty("presetId", nullptr);
        tree15.removeProperty("presetIndex", nullptr);
        tree15.removeProperty("presetName", nullptr);
        juce::MemoryBlock blob15;
        if (auto xml = tree15.createXml()) RobovoxAudioProcessor::copyXmlToBinary(*xml, blob15);
        RobovoxAudioProcessor restored15;
        restored15.setCurrentProgram(0);
        restored15.setStateInformation(blob15.getData(), static_cast<int>(blob15.getSize()));
        check(restored15.getCurrentProgram() == 14 &&
                  restored15.engine().getCarrierModel() == robovox::CarrierModel::DigitechTalker &&
                  !restored15.isCurrentPresetModified(),
              "legacy 7-choice saved state with carrier=6 (DIGITECH TALKER) remains compatible under 8 choices");
    }

    p.setCurrentProgram(-5);
    check(p.getCurrentProgram() == 0, "setCurrentProgram(-5) clamps to 0 (01: STUDIO DEFAULT)");
    p.setCurrentProgram(999);
    check(p.getCurrentProgram() == 15 && p.getProgramName(p.getCurrentProgram()) == "16: EURO BLUE 98",
          "setCurrentProgram(999) clamps to 15 (16: EURO BLUE 98)");

    // Editor & PresetSelector integration test for all 15 presets.
    p.setCurrentProgram(0);
    std::unique_ptr<juce::AudioProcessorEditor> rawEd(p.createEditor());
    auto* ed = dynamic_cast<RobovoxAudioProcessorEditor*>(rawEd.get());
    check(ed != nullptr && ed->presetSelector().presetIndex() == 0, "editor PresetSelector starts at index 0");
    if (ed != nullptr) {
        ed->presetSelector().stepPrevious();
        check(p.getCurrentProgram() == 15 && ed->presetSelector().presetIndex() == 15 && !ed->presetSelector().isModified(),
              "PresetSelector stepPrevious() wraps 0 -> 15 (16: BLUE DA BA DEE)");
        ed->presetSelector().stepNext();
        check(p.getCurrentProgram() == 0 && ed->presetSelector().presetIndex() == 0,
              "PresetSelector stepNext() wraps 15 -> 0 (01: STUDIO DEFAULT)");
        ed->presetSelector().selectPreset(15);
        check(p.getCurrentProgram() == 15 && ed->presetSelector().presetIndex() == 15,
              "PresetSelector selectPreset(15) selects 16: BLUE DA BA DEE");
        ed->presetSelector().selectPreset(14);
        check(p.getCurrentProgram() == 14 && ed->presetSelector().presetIndex() == 14,
              "PresetSelector selectPreset(14) selects 15: HARDER BETTER TALKER");
        ed->presetSelector().selectPreset(13);
        check(p.getCurrentProgram() == 13 && ed->presetSelector().presetIndex() == 13,
              "PresetSelector selectPreset(13) selects 14: RYDEEN JOA");
        ed->presetSelector().selectPreset(10);
        check(p.getCurrentProgram() == 10 && ed->presetSelector().presetIndex() == 10,
              "PresetSelector selectPreset(10) selects 11: DIGITAL LOVE");
        if (auto* param = p.state().getParameter(robovox::param::kRobot)) {
            param->setValueNotifyingHost(param->convertTo0to1(0.95f));
        }
        ed->pollTelemetry();
        check(ed->presetSelector().isModified(), "editor PresetSelector reflects modified state (*)");
        ed->presetSelector().selectPreset(10);
        check(!p.isCurrentPresetModified() && !ed->presetSelector().isModified(),
              "re-selecting 11: DIGITAL LOVE in PresetSelector resets modified state to factory");

        // Test CarrierSelector across all 8 carrier choices (0..7 -> 0)
        ed->presetSelector().selectPreset(0);
        ed->carrierSelector().stepNext();
        check(ed->carrierSelector().carrierModel() == 1, "CarrierSelector stepNext() moves to 1 (3xOSC)");
        for (int step = 0; step < 4; ++step) ed->carrierSelector().stepNext();
        check(ed->carrierSelector().carrierModel() == 5, "CarrierSelector reaches 5 (KORG RES)");
        ed->carrierSelector().stepNext();
        check(ed->carrierSelector().carrierModel() == 6, "CarrierSelector reaches 6 (DIGITECH TALKER)");
        ed->carrierSelector().stepNext();
        check(ed->carrierSelector().carrierModel() == 7, "CarrierSelector reaches 7 (EURO VOCALIST)");
        ed->carrierSelector().stepNext();
        check(ed->carrierSelector().carrierModel() == 0, "CarrierSelector wraps 7 -> 0 (AUTO)");
        ed->carrierSelector().setActiveEngineWeights(0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f);
        check(ed->carrierSelector().getWidth() >= 0, "CarrierSelector accepts 7-engine weights safely");
    }
}

constexpr std::array<const char*, robovox::kNumPresets> kPresetSlugs{{
    "01_studio_default",
    "02_cyber_primate",
    "03_primate_open",
    "04_primate_tube",
    "05_primate_grit",
    "06_primate_ambient",
    "07_primate_midi",
    "08_techno_bistro",
    "09_phoneme_raw",
    "10_dusseldorf_strings",
    "11_love_digital",
    "12_funk_floor",
    "13_mainframe_love",
    "14_thunder_cry",
    "15_faster_stronger",
    "16_euro_blue"
}};

juce::String buildAuPresetXml(const juce::String& name, const juce::MemoryBlock& state) {
    const juce::String b64 = juce::Base64::toBase64(state.getData(), state.getSize());
    return "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
           "<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" \"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
           "<plist version=\"1.0\">\n"
           "<dict>\n"
           "\t<key>data</key>\n"
           "\t<data></data>\n"
           "\t<key>jucePluginState</key>\n"
           "\t<data>" + b64 + "</data>\n"
           "\t<key>manufacturer</key>\n"
           "\t<integer>1249015411</integer>\n"
           "\t<key>name</key>\n"
           "\t<string>" + name + "</string>\n"
           "\t<key>subtype</key>\n"
           "\t<integer>1383487028</integer>\n"
           "\t<key>type</key>\n"
           "\t<integer>1635085670</integer>\n"
           "\t<key>version</key>\n"
           "\t<integer>0</integer>\n"
           "</dict>\n"
           "</plist>\n";
}

bool extractAuPresetStateFromFile(const juce::File& file, juce::MemoryOutputStream& decoded) {
    const auto plist = juce::XmlDocument::parse(file);
    if (plist == nullptr || !plist->hasTagName("plist")) return false;
    const auto* dict = plist->getChildByName("dict");
    if (dict == nullptr) return false;
    for (int c = 0; c + 1 < dict->getNumChildElements(); ++c) {
        const auto* k = dict->getChildElement(c);
        const auto* v = dict->getChildElement(c + 1);
        if (k->hasTagName("key") && k->getAllSubText().trim() == "jucePluginState" && v->hasTagName("data")) {
            return juce::Base64::convertFromBase64(decoded, v->getAllSubText().removeCharacters(" \t\r\n"));
        }
    }
    return false;
}

bool exportAndVerifyAuPresets(const juce::File& outDir) {
    outDir.createDirectory();
    RobovoxAudioProcessor proc;
    for (int i = 0; i < robovox::kNumPresets; ++i) {
        proc.setCurrentProgram(i);
        juce::MemoryBlock state;
        proc.getStateInformation(state);
        const juce::String presetName = proc.getProgramName(i);
        const juce::String xmlText = buildAuPresetXml(presetName, state);
        const juce::File file = outDir.getChildFile(juce::String(kPresetSlugs[static_cast<std::size_t>(i)]) + ".aupreset");
        if (!file.replaceWithText(xmlText)) return false;

        juce::MemoryOutputStream decoded;
        if (!extractAuPresetStateFromFile(file, decoded)) return false;
        RobovoxAudioProcessor restored;
        restored.setCurrentProgram((i + 1) % robovox::kNumPresets);
        restored.setStateInformation(decoded.getData(), static_cast<int>(decoded.getDataSize()));
        if (restored.getCurrentProgram() != i || restored.isCurrentPresetModified()) return false;
        std::printf("exported & verified AU preset [%d]: %s\n", i, file.getFullPathName().toRawUTF8());
    }
    return true;
}

}  // namespace

namespace {  // ui_audition: UI/skin audition contract tests

void setPlain(RobovoxAudioProcessor& p, const char* id, float plainValue) {
    if (auto* param = p.state().getParameter(id)) param->setValueNotifyingHost(param->convertTo0to1(plainValue));
}

float plain(RobovoxAudioProcessor& p, const char* id) {
    return p.state().getRawParameterValue(id)->load();
}

std::unique_ptr<RobovoxAudioProcessorEditor> makeEditor(RobovoxAudioProcessor& p) {
    std::unique_ptr<juce::AudioProcessorEditor> base(p.createEditor());
    auto* ed = dynamic_cast<RobovoxAudioProcessorEditor*>(base.get());
    if (ed == nullptr) return {};
    base.release();
    return std::unique_ptr<RobovoxAudioProcessorEditor>(ed);
}

void testSkinContrast() {
    using robovox::ui::contrastRatio;
    for (int skin = 0; skin < robovox::ui::kNumSkins; ++skin) {
        const auto& pal = robovox::ui::skinPalette(skin);
        const juce::String tag = juce::String("skin ") + juce::String(skin) + " (" + pal.name + ") ";
        check(contrastRatio(pal.ink, pal.plate) >= 7.0f, (tag + "engraved ink vs plate contrast >= 7:1 (WCAG AAA)").toRawUTF8());
        check(contrastRatio(pal.inkSoft, pal.plate) >= 4.5f, (tag + "secondary ink vs plate contrast >= 4.5:1").toRawUTF8());
        check(contrastRatio(pal.segmentOn, pal.glass) >= 4.5f, (tag + "7-segment optics vs glass contrast >= 4.5:1").toRawUTF8());
        check(contrastRatio(pal.caption, pal.glass) >= 4.5f, (tag + "glass caption contrast >= 4.5:1").toRawUTF8());
        check(contrastRatio(pal.glassText, pal.glass) >= 7.0f, (tag + "glass headline text contrast >= 7:1").toRawUTF8());
        check(contrastRatio(pal.lcdText, pal.lcdBack) >= 4.5f, (tag + "knob value LCD contrast >= 4.5:1").toRawUTF8());
        check(contrastRatio(pal.barOn, pal.barOff) >= 3.0f, (tag + "lit vs unlit bargraph LED contrast >= 3:1").toRawUTF8());
    }
    check(robovox::ui::kNumSkins == 4, "4 integrated skins available (Silver, Obsidian, Titanium, Forged Carbon)");
    check(robovox::ui::skinPalette(0).text.offsetY > 0.0f && robovox::ui::skinPalette(1).text.offsetY < 0.0f &&
              robovox::ui::skinPalette(2).text.offsetY > 0.0f && robovox::ui::skinPalette(3).text.offsetY < 0.0f,
          "TextRenderStyle: light skins engrave (highlight below), dark skins recess (shadow above, inverted)");
    check(!robovox::ui::skinPalette(0).darkChassis && robovox::ui::skinPalette(1).darkChassis &&
              !robovox::ui::skinPalette(2).darkChassis && robovox::ui::skinPalette(3).darkChassis,
          "skins 0 & 2 light chassis, skins 1 & 3 dark chassis");
    check(robovox::ui::skinPalette(3).carbonWeave && robovox::ui::skinPalette(3).useGroupAccents &&
              robovox::ui::skinPalette(2).useGroupAccents,
          "Titanium (skin 2) and Forged Carbon (skin 3) enable section-coded accents and carbon weave");
}

void testLabelsAndGeometry() {
    RobovoxAudioProcessor p;
    auto ed = makeEditor(p);
    check(ed != nullptr, "editor constructs for UI audition tests");
    if (ed == nullptr) return;
    const std::array<const char*, 9> expected{{"ROBOT", "EDGE", "STEP RATE", "VOICE SIZE", "CLARITY", "CRUSH", "CHORUS", "MIX", "OUTPUT"}};
    bool labelsOk = true;
    for (int i = 0; i < 9; ++i) {
        const auto label = RobovoxAudioProcessorEditor::knobLabel(i);
        const float width = juce::GlyphArrangement::getStringWidth(robovox::ui::labelFont(11.0f, 0.08f), label) * 0.88f;
        labelsOk = labelsOk && label == expected[static_cast<std::size_t>(i)] && label.length() <= 10 && width <= 74.0f;
    }
    check(labelsOk, "three-tier sensory knob labels (<=10 chars, fit the 76px knob pitch)");

    check(ed->getWidth() == 760 && ed->getHeight() == 420, "editor keeps fixed 760x420 geometry");
    check(ed->presetSelector().getBounds() == juce::Rectangle<int>(338, 25, 224, 34), "PresetSelector bounds unchanged");
    check(ed->display().getBounds() == juce::Rectangle<int>(192, 84, 524, 148), "TelemetryDisplay bounds unchanged (524x148)");
    check(ed->carrierSelector().getBounds() == juce::Rectangle<int>(46, 200, 132, 32), "CarrierSelector bounds unchanged");
    check(ed->knob(0).getBounds() == juce::Rectangle<int>(38, 278, 76, 124) && ed->knob(8).getBounds().getRight() == 722,
          "9 knob bounds unchanged");
    const auto ab = ed->abButton().getBounds();
    const auto skinB = ed->skinButton().getBounds();
    const juce::Rectangle<int> header(568, 46, 128, 17);
    const juce::Rectangle<int> powerLed(701, 49, 10, 10);
    check(header.contains(ab) && header.contains(skinB) && !ab.intersects(skinB),
          "[A/B] and [SKIN] micro-buttons sit inside header zone x=568..695, y=46..62");
    check(!ab.intersects(ed->presetSelector().getBounds()) && !skinB.intersects(ed->presetSelector().getBounds()) &&
              !skinB.intersects(powerLed) && !ab.intersects(powerLed),
          "header micro-buttons overlap neither PresetSelector nor the Power LED");
}

void testSkinPersistence() {
    RobovoxAudioProcessor p;
    p.setCurrentProgram(10);
    juce::MemoryBlock before;
    p.getStateInformation(before);
    {
        auto ed = makeEditor(p);
        if (ed == nullptr) return;
        ed->setSkin(0);
        const auto lightPixel = ed->createComponentSnapshot({100, 236, 4, 4}, true, 1.0f).getPixelAt(1, 1);
        ed->skinButton().onClick();  // same callback a real click fires
        const auto darkPixel = ed->createComponentSnapshot({100, 236, 4, 4}, true, 1.0f).getPixelAt(1, 1);
        check(ed->skin() == 1, "[SKIN] cycles skin 0 -> 1");
        check(lightPixel.getPerceivedBrightness() > 0.55f && darkPixel.getPerceivedBrightness() < 0.25f,
              "skin switch re-renders the cached faceplate (silver light -> obsidian dark)");
    }
    juce::PropertiesFile stored(RobovoxAudioProcessorEditor::settingsFile(), juce::PropertiesFile::Options());
    check(stored.getIntValue("uiSkin", -1) == 1, "skin persisted in juce::PropertiesFile");
    {
        auto ed = makeEditor(p);
        if (ed == nullptr) return;
        check(ed->skin() == 1, "new editor restores persisted skin 1");
        ed->cycleSkin();
        check(ed->skin() == 2, "cycleSkin advances 1 -> 2 (Titanium Lab Satin)");
        ed->cycleSkin();
        check(ed->skin() == 3, "cycleSkin advances 2 -> 3 (Forged Carbon Cyber)");
        const auto carbonPixel = ed->createComponentSnapshot({100, 236, 4, 4}, true, 1.0f).getPixelAt(1, 1);
        check(carbonPixel.getPerceivedBrightness() < 0.25f, "skin 3 Forged Carbon Cyber renders dark chassis");
        ed->cycleSkin();
        check(ed->skin() == 0, "cycleSkin wraps 3 -> 0");
    }
    juce::MemoryBlock after;
    p.getStateInformation(after);
    check(before == after, "skin is not stored in APVTS / plugin state (getStateInformation unchanged)");
}

void testAbCompareAndGuides() {
    RobovoxAudioProcessor p;
    auto ed = makeEditor(p);
    if (ed == nullptr) return;
    ed->presetSelector().selectPreset(10);  // 11: DIGITAL LOVE (formant +1.1, chorus 0.52)
    setPlain(p, robovox::param::kFormant, 2.8f);
    setPlain(p, robovox::param::kChorus, 0.68f);
    ed->pollTelemetry();
    check(ed->tweakCount() == 2 && ed->display().state().tweakCount == 2, "tweak count shows delta 2 after two knob tweaks");

    auto& voice = ed->knob(3);
    const double ghost = static_cast<double>(voice.getProperties()["ghost"]);
    check(std::abs(ghost - voice.valueToProportionOfLength(1.1)) < 1e-4, "ghost needle sits at the preset factory value");
    check(std::abs(voice.getDoubleClickReturnValue() - 1.1) < 1e-4, "double-click resets VOICE SIZE to the active preset value");

    ed->toggleAB();
    check(ed->isComparingB() && std::abs(plain(p, robovox::param::kFormant) - 1.1f) < 2e-2f &&
              std::abs(plain(p, robovox::param::kChorus) - 0.52f) < 1e-3f && !p.isCurrentPresetModified() && ed->tweakCount() == 0,
          "[A/B] -> B loads the active preset's factory knob values");
    check(ed->display().state().comparingB, "telemetry shows B compare state");
    ed->abButton().onClick();  // same callback a real click fires
    check(!ed->isComparingB() && std::abs(plain(p, robovox::param::kFormant) - 2.8f) < 2e-2f &&
              std::abs(plain(p, robovox::param::kChorus) - 0.68f) < 1e-3f && ed->tweakCount() == 2,
          "[A/B] -> A restores the tweaked knob state");
    check(p.getCurrentProgram() == 10, "A/B never changes the program index");

    ed->knob(4).onAltReset();
    check(std::abs(plain(p, robovox::param::kConsonant) - 0.25f) < 1e-4f, "Alt+Click resets CLARITY to the raw parameter default");

    // Cliff zones under CarrierModel::Auto.
    ed->pollTelemetry();
    check(static_cast<double>(voice.getProperties()["cliffFrom"]) >= 0.0 &&
              static_cast<double>(ed->knob(6).getProperties()["cliffFrom"]) < 0.0,
          "MODERN + AUTO: VOICE SIZE shows Digital Love cliff hatching, CHORUS does not");
    check(std::abs(voice.snapValue(0.36, juce::Slider::absoluteDrag) - 0.3) < 1e-5 &&
              std::abs(voice.snapValue(0.36, juce::Slider::notDragging) - 0.36) < 1e-9,
          "VOICE SIZE drag gets a gentle magnetic detent at the +0.3 st morph boundary");
    setPlain(p, robovox::param::kFormant, 0.5f);
    ed->setTouchExplainPreview(3);
    check(ed->display().state().cliffBadge == "-> LOVE DIGI FADING", "VOICE SIZE inside +0.3..+0.8 shows -> LOVE DIGI FADING");
    ed->setTouchExplainPreview(-1);

    ed->presetSelector().selectPreset(1);  // 02: ELECTRONIC APEMAN (RETRO, chorus 0)
    ed->pollTelemetry();
    check(static_cast<double>(ed->knob(6).getProperties()["cliffFrom"]) >= 0.0 &&
              static_cast<double>(voice.getProperties()["cliffFrom"]) < 0.0,
          "RETRO + AUTO: CHORUS shows chip-mode cliff hatching");
    setPlain(p, robovox::param::kChorus, 0.05f);
    ed->setTouchExplainPreview(6);
    check(ed->display().state().cliffBadge == "-> CHIP MODE OFF", "CHORUS above 1% in RETRO shows -> CHIP MODE OFF");
    ed->setTouchExplainPreview(-1);
    setPlain(p, robovox::param::kCarrier, 1.0f);  // lock 3xOSC: no implicit morph, no cliff
    ed->pollTelemetry();
    check(static_cast<double>(ed->knob(6).getProperties()["cliffFrom"]) < 0.0, "locked carrier removes cliff hatching");
}

void testTelemetryOverlays() {
    using Overlay = robovox::ui::TelemetryDisplay::Overlay;
    RobovoxAudioProcessor p;
    auto ed = makeEditor(p);
    if (ed == nullptr) return;
    check(robovox::ui::polarityBanner(3) == juce::String(juce::CharPointer_UTF8("<- DEEP (LARGE)  \xe2\x80\xa2  NATURAL  \xe2\x80\xa2  MINI (SMALL) ->")),
          "VOICE SIZE polarity banner text");
    bool bannersOk = true;
    for (int i = 0; i < 9; ++i) {
        const auto b = robovox::ui::polarityBanner(i);
        bannersOk = bannersOk && b.startsWith("<- ") && b.endsWith(" ->");
        ed->setTouchExplainPreview(i);
        bannersOk = bannersOk && ed->display().state().overlay == Overlay::Explain && ed->display().state().explainKnob == i;
    }
    check(bannersOk, "Touch-to-Explain preview + polarity banner for all 9 knobs");
    ed->setTouchExplainPreview(-1);
    check(ed->display().state().overlay != Overlay::Explain, "setTouchExplainPreview(-1) disables Touch-to-Explain");

    ed->triggerPresetCardPreview();
    check(ed->display().state().overlay == Overlay::PresetCard, "triggerPresetCardPreview shows the Preset Card");
    ed->setTouchExplainPreview(2);
    check(ed->display().state().overlay == Overlay::Explain, "priority: Touch-to-Explain beats Preset Card");
    ed->setTouchExplainPreview(-1);
    ed->dismissPresetCard();
    check(ed->display().state().overlay == Overlay::None, "16-band matrix returns after overlays clear");

    // MIDI WAIT rescue: MANUAL preset, audio in, no MIDI keys.
    ed->presetSelector().selectPreset(6);  // 07: APEMAN VOCODER (MIDI)
    p.prepareToPlay(48000.0, 512);
    juce::AudioBuffer<float> buf(2, 512);
    juce::MidiBuffer none;
    for (int i = 0; i < 40; ++i) {
        fillSaw(buf, 150.0f, 48000.0);
        p.processBlock(buf, none);
    }
    ed->pollTelemetry();
    const auto& st = ed->display().state();
    check(ed->isMidiWaitActive() && st.readout == "PLAY NOTE" && robovox::ui::isSevenSegmentRenderable(st.readout),
          "MANUAL + audio + 0 held notes shows 7-seg PLAY NOTE MIDI WAIT guide");
    check(plain(p, robovox::param::kMode) >= 0.5f, "MIDI WAIT never auto-mutates Mode");
    check(robovox::ui::midiWaitGuideText() == juce::String(juce::CharPointer_UTF8("MIDI KEY WAIT \xe2\x80\x94 PLAY MIDI KEYS (OR USE AUTO)")),
          "MIDI WAIT guide text");
    ed->triggerPresetCardPreview();
    check(ed->isMidiWaitActive(), "priority: MIDI WAIT beats Preset Card");
    ed->setTouchExplainPreview(0);
    check(ed->display().state().overlay == Overlay::Explain, "priority: Touch-to-Explain beats MIDI WAIT");
    ed->setTouchExplainPreview(-1);
    juce::MidiBuffer on;
    on.addEvent(juce::MidiMessage::noteOn(1, 48, 0.8f), 0);
    fillSaw(buf, 150.0f, 48000.0);
    p.processBlock(buf, on);
    ed->pollTelemetry();
    check(!ed->isMidiWaitActive(), "holding a MIDI key clears MIDI WAIT");
}

void testPresetMenuGrouping() {
    robovox::ui::PresetSelector selector;
    const auto menu = selector.buildMenu();
    juce::StringArray headers;
    std::vector<int> autoIds, midiIds;
    for (juce::PopupMenu::MenuItemIterator it(menu); it.next();) {
        const auto& item = it.getItem();
        if (item.isSectionHeader) headers.add(item.text);
        else if (item.itemID > 0) (headers.size() > 1 ? midiIds : autoIds).push_back(item.itemID);
    }
    bool coverage = autoIds.size() + midiIds.size() == static_cast<std::size_t>(robovox::kNumPresets);
    for (int id : autoIds) coverage = coverage && robovox::kPresets[static_cast<std::size_t>(id - 1)].params.mode == robovox::Mode::Auto;
    for (int id : midiIds) coverage = coverage && robovox::kPresets[static_cast<std::size_t>(id - 1)].params.mode == robovox::Mode::Manual;
    check(headers.size() == 2 && headers[0] == "VOICE ONLY (AUTO)" && headers[1] == "NEEDS MIDI (MANUAL)",
          "preset popup grouped under VOICE ONLY (AUTO) / NEEDS MIDI (MANUAL)");
    check(coverage && std::is_sorted(autoIds.begin(), autoIds.end()) && std::is_sorted(midiIds.begin(), midiIds.end()) &&
              midiIds == std::vector<int>{7, 10},
          "popup keeps program IDs 1..16 (indices 0..15) in factory order");
}

void testUserPresetsAndCandidateTree() {
    using Overlay = robovox::ui::TelemetryDisplay::Overlay;
    const auto tmpDir = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("robovox_test_user_presets");
    tmpDir.deleteRecursively();
    tmpDir.createDirectory();
    robovox::UserPresetManager::setDirectoryOverride(tmpDir);

    const auto srcFile = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("robovox_test_incoming.rvxprofile.json");
    const char* kSampleJson = R"JSON({
      "schema_version": 1,
      "id": "daft_test_profile",
      "name": "USER: DAFT TEST",
      "shortName": "DAFT TEST",
      "source_ref": { "title": "voice.wav", "duration_sec": 3.5 },
      "selected_variant": 0,
      "variants": [
        {
          "label": "CLOSEST", "engine_id": "MoogTalk", "scale_id": "MinorPentatonic", "root_pc": 2, "loudness_trim_db": -1.5,
          "params": { "mode": 0, "character": 0, "carrier": 3, "robot": 0.9, "resonance": 11.8, "datarate": 112.0, "formant": -0.2, "consonant": 0.42, "crush": 0.28, "chorus": 0.0, "mix": 1.0, "output": 0.0 },
          "rationale": { "summary": "Tube formant match", "gap_flags": [] }
        },
        {
          "label": "BALANCED", "engine_id": "Osc3x", "scale_id": "Major", "root_pc": 9, "loudness_trim_db": 0.0,
          "params": { "mode": 0, "character": 0, "carrier": 1, "robot": 0.75, "resonance": 9.0, "datarate": 140.0, "formant": 0.4, "consonant": 0.35, "crush": 0.2, "chorus": 0.35, "mix": 1.0, "output": 0.0 },
          "rationale": { "summary": "Smooth studio mix", "gap_flags": [] }
        },
        {
          "label": "HARDWARE-PURE", "engine_id": "SpeechLsi", "scale_id": "FixedMonotone", "root_pc": 0, "loudness_trim_db": 0.5,
          "params": { "mode": 0, "character": 1, "carrier": 2, "robot": 0.96, "resonance": 13.0, "datarate": 28.0, "formant": 0.7, "consonant": 0.38, "crush": 0.55, "chorus": 0.0, "mix": 1.0, "output": 0.0 },
          "rationale": { "summary": "Dry vintage LSI", "gap_flags": [] }
        },
        {
          "label": "CREATIVE", "engine_id": "DigitechTalker", "scale_id": "NaturalMinor", "root_pc": 7, "loudness_trim_db": 1.0,
          "params": { "mode": 0, "character": 0, "carrier": 6, "robot": 0.88, "resonance": 10.5, "datarate": 170.0, "formant": 1.2, "consonant": 0.36, "crush": 0.18, "chorus": 0.2, "mix": 1.0, "output": 0.0 },
          "rationale": { "summary": "Wideband LPC-24", "gap_flags": [] }
        }
      ]
    })JSON";
    srcFile.replaceWithText(kSampleJson);

    RobovoxAudioProcessor p;
    auto ed = makeEditor(p);
    check(ed != nullptr, "editor constructs for user preset / CandidateTree tests");
    if (ed == nullptr) return;

    check(ed->handleDroppedProfileFile(srcFile), "drag-drop imports .rvxprofile.json and opens CandidateTree");
    check(p.getNumPrograms() == 17 && p.getCurrentProgram() == 16 && p.getProgramName(16) == "USER: DAFT TEST",
          "imported user profile appends at program index 16");
    check(p.engine().scaleOverride().scale == robovox::ScaleId::MinorPentatonic && p.engine().scaleOverride().rootPc == 2,
          "variant 0 applies MinorPentatonic root=D to engine");
    check(std::abs(p.engine().loudnessTrimDb() + 1.5f) < 1e-4f, "variant 0 applies loudnessTrimDb=-1.5");
    check(ed->isCandidateTreeActive() && ed->display().state().candidates.size() == 4,
          "CandidateTree overlay activates with 4 candidate cards");

    // Priority: Touch-to-Explain beats CandidateTree
    ed->setTouchExplainPreview(3);
    check(ed->display().state().overlay == Overlay::Explain, "priority: Touch-to-Explain beats CandidateTree");
    ed->setTouchExplainPreview(-1);
    check(ed->isCandidateTreeActive(), "CandidateTree returns after Touch-to-Explain clears");

    // Switch variant via callback (variant 3: DigitechTalker, NaturalMinor root=G)
    ed->display().onCandidateSelected(3);
    check(p.activeUserVariant() == 3 && p.engine().getCarrierModel() == robovox::CarrierModel::DigitechTalker &&
              p.engine().scaleOverride().scale == robovox::ScaleId::NaturalMinor && p.engine().scaleOverride().rootPc == 7,
          "clicking CandidateTree card 3 switches active variant to DigitechTalker / G NaturalMinor");

    // State round-trip preserves user profile and variant index
    juce::MemoryBlock blob;
    p.getStateInformation(blob);
    RobovoxAudioProcessor restored;
    restored.setStateInformation(blob.getData(), static_cast<int>(blob.getSize()));
    check(restored.getCurrentProgram() == 16 && restored.activeUserVariant() == 3 &&
              restored.engine().scaleOverride().scale == robovox::ScaleId::NaturalMinor,
          "state round-trip restores user profile index 16 and variant 3");

    // Save current tweaked state as a new user preset
    juce::String err;
    const int savedProg = p.saveCurrentAsUserPreset("MY ROBOT TWEAK", err);
    check(savedProg == 17 && p.getNumPrograms() == 18 && p.getProgramName(17) == "USER: MY ROBOT TWEAK",
          "saveCurrentAsUserPreset writes and activates new user preset");

    srcFile.deleteFile();
    tmpDir.deleteRecursively();
}

void testSidechainAndLowLatency() {
    RobovoxAudioProcessor p;
    p.prepareToPlay(48000.0, 256);
    check(p.getLatencySamples() > 0 && !p.isLowLatencyMode(), "default processor reports lookahead latency");
    p.setLowLatencyMode(true);
    check(p.isLowLatencyMode() && p.getLatencySamples() == 0, "setLowLatencyMode(true) sets host latency to 0 samples");

    juce::MemoryBlock blob;
    p.getStateInformation(blob);
    RobovoxAudioProcessor restored;
    restored.prepareToPlay(48000.0, 256);
    restored.setStateInformation(blob.getData(), static_cast<int>(blob.getSize()));
    check(restored.isLowLatencyMode() && restored.getLatencySamples() == 0, "state round-trip preserves Live Zero-Latency mode");

    // Enable stereo sidechain bus and process 4-channel buffer (ch 0-1 main, ch 2-3 sidechain)
    RobovoxAudioProcessor scProc;
    juce::AudioProcessor::BusesLayout l;
    l.inputBuses.add(juce::AudioChannelSet::stereo());
    l.inputBuses.add(juce::AudioChannelSet::stereo());
    l.outputBuses.add(juce::AudioChannelSet::stereo());
    check(scProc.setBusesLayout(l) && scProc.isSidechainBusActive(), "stereo Sidechain bus enables cleanly");
    scProc.prepareToPlay(48000.0, 512);
    juce::AudioBuffer<float> buf(4, 512);
    juce::MidiBuffer midi;
    float outMag = 0.0f;
    bool scFinite = true;
    int sampleIdx = 0;
    for (int blk = 0; blk < 16; ++blk) {
        buf.clear();
        for (int i = 0; i < 512; ++i, ++sampleIdx) {
            const float mod = 0.35f * std::sin(2.0f * 3.14159265f * 160.0f * static_cast<float>(sampleIdx) / 48000.0f);
            const float car = 0.4f * (2.0f * std::fmod(static_cast<float>(sampleIdx) * 220.0f / 48000.0f, 1.0f) - 1.0f);
            buf.setSample(0, i, mod);
            buf.setSample(1, i, mod);
            buf.setSample(2, i, car);
            buf.setSample(3, i, car);
        }
        scProc.processBlock(buf, midi);
        scFinite = scFinite && allFinite(buf);
        outMag = std::max(outMag, buf.getMagnitude(0, 0, 512));
    }
    check(scFinite && outMag > 1e-3f, "External Sidechain processBlock produces finite modulated audio");
}

void testV2CarrierlessProfiles() {
    const auto tmpDir = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("robovox_test_v2_profiles");
    tmpDir.deleteRecursively();
    tmpDir.createDirectory();
    robovox::UserPresetManager::setDirectoryOverride(tmpDir);

    const auto srcFile = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("robovox_v2_incoming.rvxprofile.json");
    const char* kV2Json = R"JSON({
      "schema_version": 1,
      "id": "v2_carrierless_twin",
      "name": "USER: V2 CARRIERLESS",
      "shortName": "V2 CARRIERLESS",
      "source_ref": { "title": "voice.wav", "duration_sec": 1.5 },
      "selected_variant": 0,
      "variants": [
        {
          "label": "CLOSEST", "engine_id": "SamplingGlitch", "scale_id": "MinorPentatonic", "root_pc": 2, "loudness_trim_db": 0.0,
          "params": { "mode": 0, "character": 0, "carrier": 0, "robot": 0.80, "resonance": 13.0, "datarate": 72.0, "formant": 1.5, "consonant": 0.30, "crush": 0.30, "chorus": 0.20, "mix": 1.0, "output": 0.0 },
          "rationale": { "summary": "SamplingGlitch carrierless", "gap_flags": [] }
        },
        {
          "label": "BALANCED", "engine_id": "MetallicDroid", "scale_id": "FixedMonotone", "root_pc": 0, "loudness_trim_db": 0.0,
          "params": { "mode": 0, "character": 0, "carrier": 0, "robot": 0.88, "resonance": 14.5, "datarate": 48.0, "formant": -1.5, "consonant": 0.30, "crush": 0.35, "chorus": 0.15, "mix": 1.0, "output": 0.0 },
          "rationale": { "summary": "MetallicDroid carrierless", "gap_flags": [] }
        },
        {
          "label": "HARDWARE-PURE", "engine_id": "EuroVocalistDirect", "scale_id": "NaturalMinor", "root_pc": 7, "loudness_trim_db": 0.0,
          "params": { "mode": 0, "character": 0, "carrier": 7, "robot": 0.86, "resonance": 11.0, "datarate": 165.0, "formant": 1.2, "consonant": 0.35, "crush": 0.20, "chorus": 0.40, "mix": 1.0, "output": 0.0 },
          "rationale": { "summary": "EuroVocalistDirect carrierless", "gap_flags": [] }
        }
      ]
    })JSON";
    srcFile.replaceWithText(kV2Json);

    RobovoxAudioProcessor p;
    auto ed = makeEditor(p);
    check(ed != nullptr && ed->handleDroppedProfileFile(srcFile), "imports v2 Carrier-less .rvxprofile.json");
    check(p.engine().voiceEngine() == robovox::VoiceEngineId::SamplingGlitch,
          "variant 0 activates VoiceEngineId::SamplingGlitch");
    p.prepareToPlay(48000.0, 512);
    juce::AudioBuffer<float> buf(2, 512);
    juce::MidiBuffer midi;
    float maxOut = 0.0f;
    for (int blk = 0; blk < 12; ++blk) {
        fillSaw(buf, 160.0f, 48000.0);
        p.processBlock(buf, midi);
        maxOut = std::max(maxOut, buf.getMagnitude(0, 0, 512));
    }
    check(allFinite(buf) && maxOut > 1e-3f, "SamplingGlitch processes finite audio through PluginProcessor");
    ed->pollTelemetry();
    check(ed->display().state().engineBadge == "[SAMPLING GLITCH]", "UI displays [SAMPLING GLITCH] badge");

    ed->display().onCandidateSelected(1);
    check(p.engine().voiceEngine() == robovox::VoiceEngineId::MetallicDroid,
          "variant 1 switches to VoiceEngineId::MetallicDroid");
    juce::MemoryBlock blob;
    p.getStateInformation(blob);
    RobovoxAudioProcessor restored;
    restored.setStateInformation(blob.getData(), static_cast<int>(blob.getSize()));
    check(restored.engine().voiceEngine() == robovox::VoiceEngineId::MetallicDroid,
          "state round-trip preserves VoiceEngineId::MetallicDroid");

    srcFile.deleteFile();
    tmpDir.deleteRecursively();
}

void testV3SongProfilerAndSelfContainedState() {
    const auto tmpDir = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("robovox_test_v3_profiles");
    tmpDir.deleteRecursively();
    tmpDir.createDirectory();
    robovox::UserPresetManager::setDirectoryOverride(tmpDir);

    const auto srcFile = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("robovox_v3_incoming.rvxprofile.json");
    const char* kV3Json = R"JSON({
      "schema_version": 2,
      "id": "v3_any_song_twin",
      "name": "USER: V3 ANY SONG",
      "shortName": "V3 ANY SONG",
      "source_ref": { "title": "any_song_test.flac", "duration_sec": 8.0, "slice_start_sec": 1.2, "slice_duration_sec": 2.5 },
      "selected_variant": 0,
      "variants": [
        {
          "label": "CLOSEST",
          "engine_id": "DigitechTalker",
          "scale_id": "CustomMask",
          "root_pc": 4,
          "scale_mask_12": 2909,
          "target_median_midi": 58.5,
          "octave_gravity": 0.45,
          "retune_speed_ms": 0.0,
          "preserve_formant": true,
          "auto_chord_mode": "DiatonicTriad",
          "dual_engine": { "enabled": true, "secondary_engine": "EuroVocalistDirect", "secondary_carrier": "EuroVocalist", "blend": 0.4 },
          "residual_eq_16_db": [0.5, 0.8, 1.0, 0.2, -0.5, -0.8, 0.0, 0.4, 0.9, 1.1, 0.6, 0.0, -0.3, -0.5, 0.2, 0.4],
          "target_band_env_16_db": [-36, -32, -28, -24, -22, -20, -21, -24, -26, -28, -30, -33, -35, -38, -42, -46],
          "loudness_trim_db": -0.6,
          "params": { "mode": 0, "character": 0, "carrier": 6, "robot": 0.88, "resonance": 11.2, "datarate": 150.0, "formant": 0.6, "consonant": 0.35, "crush": 0.2, "chorus": 0.25, "mix": 1.0, "output": 0.0 },
          "rationale": { "summary": "CustomMask + DualHybrid + ResidualEQ16", "gap_flags": [] }
        }
      ]
    })JSON";
    srcFile.replaceWithText(kV3Json);

    RobovoxAudioProcessor p;
    auto ed = makeEditor(p);
    check(ed != nullptr && ed->handleDroppedProfileFile(srcFile), "v3: imports schema_version 2 .rvxprofile.json");
    check(p.hasTargetBandEnv(), "v3: activates target_band_env_16_db");
    check(p.dualEngineConfig().enabled, "v3: activates DualEngineConfig");
    check(p.autoChordMode() == robovox::AutoChordMode::DiatonicTriad, "v3: activates DiatonicTriad AutoChord");
    ed->pollTelemetry();
    check(ed->display().state().hasTargetBands, "v3: TelemetryDisplay receives hasTargetBands");

    // Self-contained DAW state round-trip even after deleting external .rvxprofile.json
    juce::MemoryBlock blob;
    p.getStateInformation(blob);
    srcFile.deleteFile();
    tmpDir.deleteRecursively();
    tmpDir.createDirectory();

    RobovoxAudioProcessor restored;
    restored.prepareToPlay(48000.0, 512);
    restored.setStateInformation(blob.getData(), static_cast<int>(blob.getSize()));
    check(restored.activeUserProfile() != nullptr && restored.dualEngineConfig().enabled,
          "v3: self-contained DAW state restores embedded profile without external JSON");
    juce::AudioBuffer<float> buf(2, 512);
    juce::MidiBuffer midi;
    float restoredMax = 0.0f;
    bool restoredFinite = true;
    for (int blk = 0; blk < 12; ++blk) {
        fillSaw(buf, 165.0f, 48000.0);
        restored.processBlock(buf, midi);
        restoredFinite = restoredFinite && allFinite(buf);
        restoredMax = std::max(restoredMax, buf.getMagnitude(0, 0, 512));
    }
    check(restoredFinite && restoredMax > 1e-4f,
          "v3: restored self-contained profile processes finite audio");

    // Audio Drag & Drop acceptance & Drawer expand/collapse geometry
    check(ed->isInterestedInFileDrag(juce::StringArray{"song.mp3", "track.flac", "ref.wav"}),
          "v3: accepts .mp3, .flac, .wav file drag");
    ed->setProfilerDrawerOpen(true);
    check(ed->getWidth() == 760 && ed->getHeight() == 580 && ed->profilerDrawer().isVisible(),
          "v3: SongProfilerDrawer expands editor to 760x580");
    ed->setProfilerDrawerOpen(false);
    check(ed->getWidth() == 760 && ed->getHeight() == 420 && !ed->profilerDrawer().isVisible(),
          "v3: closing SongProfilerDrawer restores 760x420");

    // 10s live capture & -16 LUFS [REF] audition
    p.prepareToPlay(48000.0, 512);
    p.startReferenceCapture();
    for (int b = 0; b < 4; ++b) {
        fillSaw(buf, 220.0f, 48000.0);
        p.processBlock(buf, midi);
    }
    const auto capWav = tmpDir.getChildFile("test_capture.wav");
    check(p.writeCapturedReferenceToFile(capWav) && capWav.existsAsFile(),
          "v3: 10s capture writes reference WAV");
    check(p.loadReferenceSliceFile(capWav) && p.hasReferenceSlice(),
          "v3: loadReferenceSliceFile loads captured WAV");
    p.setAuditioningReference(true);
    buf.clear();
    p.processBlock(buf, midi);
    check(p.isAuditioningReference() && allFinite(buf) && buf.getMagnitude(0, 0, 512) > 1e-3f,
          "v3: [REF] audition outputs finite non-zero reference audio");
    p.setAuditioningReference(false);

    tmpDir.deleteRecursively();
}

void testV31EarFirstFeatures() {
    const auto tmpDir =
        juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("robovox_v31_ear_first_test");
    tmpDir.deleteRecursively();
    tmpDir.createDirectory();
    robovox::UserPresetManager::setDirectoryOverride(tmpDir);

    // 1. saveCurrentAsUserPreset v3 fidelity (HarmonicMinor & CustomMask + all v3 fields)
    {
        RobovoxAudioProcessor p;
        const auto v3Json = tmpDir.getChildFile("seed_v3.rvxprofile.json");
        const char* kSeedJson = R"JSON({
          "schema_version": 2,
          "id": "seed_v3",
          "name": "USER: SEED V3",
          "shortName": "SEED V3",
          "local_ref_cache_sha256": "deadbeef12345678",
          "source_ref": { "title": "test_song.wav", "duration_sec": 12.0, "slice_start_sec": 1.5, "slice_duration_sec": 3.0 },
          "selected_variant": 0,
          "variants": [
            {
              "label": "CLOSEST",
              "engine_id": "DigitechTalker",
              "scale_id": "CustomMask",
              "root_pc": 4,
              "scale_mask_12": 2741,
              "target_median_midi": 64.5,
              "octave_gravity": 0.72,
              "retune_speed_ms": 14.0,
              "formant_preserve": true,
              "auto_chord_mode": "CustomIntervals",
              "chord_intervals": [0, 3, 7, 10],
              "dual_engine": { "enabled": true, "secondary_engine_id": "EuroVocalistDirect", "blend": 0.38 },
              "residual_eq_16_db": [1.5, -1.0, 0.5, 0.0, 2.0, -0.5, 0.0, 1.0, -1.5, 0.0, 0.5, 1.0, -2.0, 0.0, 0.5, 1.2],
              "target_band_env_16_db": [-36, -30, -24, -20, -18, -19, -21, -23, -22, -24, -26, -29, -32, -35, -39, -44],
              "loudness_trim_db": -0.6,
              "params": { "mode": 0, "character": 0, "carrier": 6, "robot": 0.9, "resonance": 11.2, "datarate": 140.0, "formant": 0.5, "consonant": 0.35, "crush": 0.2, "chorus": 0.25, "mix": 1.0, "output": 0.0 }
            }
          ]
        })JSON";
        v3Json.replaceWithText(kSeedJson);
        juce::String err;
        const int idx = p.importUserProfile(v3Json, err);
        check(idx >= robovox::kNumPresets, "v3.1: import seed v3 profile");

        const int savedIdx = p.saveCurrentAsUserPreset("SAVED V3 FIDELITY", err);
        check(savedIdx >= robovox::kNumPresets, "v3.1: saveCurrentAsUserPreset succeeds");
        const auto* savedProf = p.activeUserProfile();
        check(savedProf != nullptr, "v3.1: saved profile is active");
        if (savedProf != nullptr && !savedProf->variants.empty()) {
            const auto& sv = savedProf->variants[0];
            check(sv.scale == robovox::ScaleId::CustomMask, "v3.1: save preserves CustomMask scale");
            check(sv.scaleMask12 == 2741, "v3.1: save preserves scaleMask12");
            check(std::abs(sv.targetMedianMidi - 64.5f) < 1e-2f, "v3.1: save preserves targetMedianMidi");
            check(std::abs(sv.octaveGravity - 0.72f) < 1e-2f, "v3.1: save preserves octaveGravity");
            check(std::abs(sv.retuneSpeedMs - 14.0f) < 1e-2f, "v3.1: save preserves retuneSpeedMs");
            check(sv.formantPreserve, "v3.1: save preserves formantPreserve");
            check(sv.autoChordMode == robovox::AutoChordMode::CustomIntervals, "v3.1: save preserves autoChordMode");
            check(sv.chordIntervalCount == 4 && sv.chordIntervals[3] == 10, "v3.1: save preserves chordIntervals");
            check(sv.dualEngine.enabled && std::abs(sv.dualEngine.blend - 0.38f) < 1e-2f,
                  "v3.1: save preserves dualEngine");
            check(std::abs(sv.residualEq16Db[0] - 1.5f) < 1e-2f && std::abs(sv.residualEq16Db[15] - 1.2f) < 1e-2f,
                  "v3.1: save preserves residualEq16Db");
            check(sv.hasTargetBandEnv && std::abs(sv.targetBandEnv16Db[0] + 36.0f) < 1e-2f,
                  "v3.1: save preserves targetBandEnv16Db");
            check(savedProf->localRefCacheSha256 == "deadbeef12345678",
                  "v3.1: save preserves localRefCacheSha256");
        }

        // Also verify HarmonicMinor (scale 6)
        auto sc = p.scaleConfigOverride();
        sc.scale = robovox::ScaleId::HarmonicMinor;
        p.setScaleConfigOverride(sc);
        const int hmIdx = p.saveCurrentAsUserPreset("SAVED HARMONIC MINOR", err);
        check(hmIdx >= robovox::kNumPresets && p.activeUserProfile() != nullptr &&
                  p.activeUserProfile()->variants[0].scale == robovox::ScaleId::HarmonicMinor,
              "v3.1: save preserves HarmonicMinor (scale=6)");
    }

    // 2. Pre-gen loadReferenceSliceRange & referencePlayhead01
    {
        RobovoxAudioProcessor p;
        p.prepareToPlay(48000.0, 512);
        const auto wavFile = tmpDir.getChildFile("long_ref.wav");
        juce::WavAudioFormat wavFmt;
        std::unique_ptr<juce::OutputStream> out(wavFile.createOutputStream());
        if (out != nullptr) {
            auto writer = wavFmt.createWriterFor(
                out, juce::AudioFormatWriterOptions{}.withSampleRate(48000.0).withNumChannels(1).withBitsPerSample(16));
            if (writer != nullptr) {
                juce::AudioBuffer<float> buf(1, 48000 * 4);  // 4 seconds
                fillSaw(buf, 220.0f, 48000.0);
                writer->writeFromAudioSampleBuffer(buf, 0, buf.getNumSamples());
            }
        }
        check(p.loadReferenceSliceRange(wavFile, 1.0, 2.0, -16.0f) && p.hasReferenceSlice(),
              "v3.1: loadReferenceSliceRange loads 1.0s..3.0s slice pre-gen");
        p.setAuditioningReference(true);
        juce::AudioBuffer<float> blk(2, 512);
        juce::MidiBuffer midi;
        for (int i = 0; i < 10; ++i) {
            blk.clear();
            p.processBlock(blk, midi);
        }
        const float ph = p.referencePlayhead01();
        check(ph > 0.02f && ph < 0.99f && allFinite(blk) && blk.getMagnitude(0, 0, 512) > 1e-3f,
              "v3.1: referencePlayhead01 advances during [PLAY REF]");
        p.setAuditioningReference(false);
    }

    // 3. SongProfilerDrawer zoom, hotspots, slice window 1.0s..10.0s, and refStemMode
    {
        robovox::ui::SongProfilerClient client;
        client.setSliceWindow(2.0, 0.4);
        check(std::abs(client.stateSnapshot().sliceDurationSec - 1.0) < 1e-3,
              "v3.1: setSliceWindow clamps min duration to 1.0s");
        client.setSliceWindow(2.0, 14.0);
        check(std::abs(client.stateSnapshot().sliceDurationSec - 10.0) < 1e-3,
              "v3.1: setSliceWindow clamps max duration to 10.0s");
        client.setRefStemMode(true);
        check(client.refStemMode(), "v3.1: refStemMode toggles to STEM");

        robovox::ui::SongProfilerDrawer drawer;
        drawer.setBounds(0, 0, 760, 160);
        robovox::ui::ProfilerUiState st;
        st.hasWaveform = true;
        st.durationSec = 20.0;
        st.sliceStartSec = 4.0;
        st.sliceDurationSec = 3.0;
        st.waveformPeakCount = 960;
        st.waveformPeaks960.fill(0.5f);
        st.hotspots = {{2.0, 4.5, 0.92, "CHORUS"}, {10.0, 13.0, 0.84, "LEAD"}};
        drawer.setProfilerState(st, false, 0.0f, true, false, 0.0f, 0);
        drawer.setZoomFactor(4);
        check(drawer.zoomFactor() == 4, "v3.1: SongProfilerDrawer zoom sets 4X");
        drawer.setZoomFactor(16);
        check(drawer.zoomFactor() == 16, "v3.1: SongProfilerDrawer zoom sets 16X");
        check(!drawer.hotspotPillRect(0).isEmpty() && !drawer.zoomPillRect(2).isEmpty() &&
                  !drawer.selectionRect().isEmpty(),
              "v3.1: hotspot pills, zoom pills, and selection rect have valid geometry");
    }

    // 4. Zero ROBOVOX_SOURCE_DIR hardcoded path macro
#ifdef ROBOVOX_SOURCE_DIR
    check(false, "v3.1: ROBOVOX_SOURCE_DIR macro must be removed");
#else
    check(true, "v3.1: ROBOVOX_SOURCE_DIR macro is absent (zero hardcoded source path)");
#endif

    tmpDir.deleteRecursively();
}

void testV32VoiceCalWizard() {
    const auto tmpDir =
        juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("robovox_test_v32_voice_cal");
    tmpDir.deleteRecursively();
    tmpDir.createDirectory();
    robovox::UserPresetManager::setDirectoryOverride(tmpDir);

    // 1. SongProfilerClient::setUserVoiceFile & clearUserVoiceCalibration
    {
        const auto tmpWav = robovox::UserPresetManager::userPresetsDirectory().getChildFile("_my_voice_calibration.wav");
        tmpWav.deleteFile();
        {
            juce::WavAudioFormat wavFmt;
            std::unique_ptr<juce::OutputStream> out(tmpWav.createOutputStream());
            if (out != nullptr) {
                auto writer = wavFmt.createWriterFor(
                    out, juce::AudioFormatWriterOptions{}.withSampleRate(48000.0).withNumChannels(1).withBitsPerSample(16));
                if (writer != nullptr) {
                    juce::AudioBuffer<float> buf(1, 48000);
                    fillSaw(buf, 140.0f, 48000.0);
                    writer->writeFromAudioSampleBuffer(buf, 0, buf.getNumSamples());
                }
            }
        }
        robovox::ui::SongProfilerClient client;
        const int seq0 = client.stateSnapshot().voiceCalSeq;
        check(client.stateSnapshot().hasUserVoiceCal && client.stateSnapshot().userVoiceFile == tmpWav,
              "v3.2: SongProfilerClient restores _my_voice_calibration.wav on construction");

        client.setUserVoiceFile(tmpWav);
        check(client.stateSnapshot().hasUserVoiceCal && client.stateSnapshot().voiceCalSeq == seq0 + 1,
              "v3.2: setUserVoiceFile sets hasUserVoiceCal and increments voiceCalSeq");

        client.clearUserVoiceCalibration();
        check(!client.stateSnapshot().hasUserVoiceCal && !tmpWav.existsAsFile() &&
                  client.stateSnapshot().voiceCalSeq == seq0 + 2,
              "v3.2: clearUserVoiceCalibration clears state and deletes calibration wav");
    }

    // 2. VoiceCalWizard overlay & priority: Explain > VoiceCalWizard > MidiWait > CandidateTree > PresetCard
    {
        RobovoxAudioProcessor p;
        p.prepareToPlay(48000.0, 512);
        std::unique_ptr<juce::AudioProcessorEditor> base(p.createEditorIfNeeded());
        auto* editor = dynamic_cast<RobovoxAudioProcessorEditor*>(base.get());
        check(editor != nullptr, "v3.2: editor created for VoiceCalWizard tests");
        if (editor != nullptr) {
            // Put processor into Manual mode with audio active & no MIDI (would trigger MidiWait)
            p.state().getParameter(robovox::param::kMode)->setValueNotifyingHost(1.0f);
            juce::AudioBuffer<float> buf(2, 512);
            fillSaw(buf, 160.0f, 48000.0);
            juce::MidiBuffer midi;
            for (int i = 0; i < 6; ++i) p.processBlock(buf, midi);

            editor->openVoiceCalWizard(true);
            check(editor->isVoiceCalWizardActive(),
                  "v3.2: VoiceCalWizard takes priority over MidiWait");

            editor->setTouchExplainPreview(3);
            check(!editor->isVoiceCalWizardActive() &&
                      editor->display().state().overlay == robovox::ui::TelemetryDisplay::Overlay::Explain,
                  "v3.2: Explain takes priority over VoiceCalWizard");

            editor->setTouchExplainPreview(-1);
            check(editor->isVoiceCalWizardActive(),
                  "v3.2: VoiceCalWizard resumes when Explain clears");

            editor->openVoiceCalWizard(false);
            check(!editor->isVoiceCalWizardActive(),
                  "v3.2: openVoiceCalWizard(false) closes wizard");

            // 3. CaptureTarget::MyVoiceCalibration isolation
            robovox::ui::ProfilerUiState songSt;
            songSt.sourceTitle = "EXISTING_SONG";
            songSt.hasWaveform = true;
            editor->profilerClient().setStateForTesting(songSt);
            const auto liveCap = RobovoxAudioProcessor::refCacheDirectory().getChildFile("live_capture.wav");
            liveCap.deleteFile();
            const auto calWav = robovox::UserPresetManager::userPresetsDirectory().getChildFile("_my_voice_calibration.wav");
            calWav.deleteFile();

            editor->startMyVoiceCapture();
            check(p.isCapturingReference() &&
                      editor->captureTarget() == RobovoxAudioProcessorEditor::CaptureTarget::MyVoiceCalibration,
                  "v3.2: startMyVoiceCapture sets CaptureTarget::MyVoiceCalibration");
            for (int i = 0; i < 10; ++i) {
                fillSaw(buf, 150.0f, 48000.0);
                p.processBlock(buf, midi);
            }
            if (editor->display().onVoiceCalAction) editor->display().onVoiceCalAction(1);
            check(!p.isCapturingReference() && calWav.existsAsFile() && !liveCap.existsAsFile() &&
                      editor->profilerClient().stateSnapshot().sourceTitle == "EXISTING_SONG",
                  "v3.2: MyVoiceCalibration writes _my_voice_calibration.wav without clobbering live_capture.wav or song");
            editor->profilerClient().stopAndCancel();
            calWav.deleteFile();
        }
    }
    tmpDir.deleteRecursively();
}

void testPresetBrowserAndLiveAudition() {
    // 1. Metadata catalog coverage (all 16 factory presets + user preset auto-derivation).
    for (int i = 0; i < robovox::kNumPresets; ++i) {
        const auto m = robovox::ui::factoryPresetMeta(i);
        check(m.tagline.isNotEmpty() && m.lineage.isNotEmpty() && m.tip.isNotEmpty(),
              "v3.3: factory preset metadata populated");
        check(m.timbre.robot01 >= 0.0f && m.timbre.robot01 <= 1.0f &&
                  m.timbre.edge01 >= 0.0f && m.timbre.edge01 <= 1.0f &&
                  m.timbre.sizeBipolar >= -1.0f && m.timbre.sizeBipolar <= 1.0f &&
                  m.timbre.space01 >= 0.0f && m.timbre.space01 <= 1.0f,
              "v3.3: factory timbre metrics in normalized bounds");
    }

    // 2. Live Engine Preset Audition: 0 ULP invariance when off, active audio when on, Auto-MIDI in Manual, Dry compare.
    RobovoxAudioProcessor pBaseline, pAudition;
    pBaseline.prepareToPlay(48000.0, 512);
    pAudition.prepareToPlay(48000.0, 512);
    pBaseline.setCurrentProgram(0);
    pAudition.setCurrentProgram(0);

    juce::AudioBuffer<float> b1(2, 512), b2(2, 512);
    juce::MidiBuffer midi;
    fillSaw(b1, 150.0f, 48000.0);
    b2.makeCopyOf(b1);
    pBaseline.processBlock(b1, midi);
    pAudition.processBlock(b2, midi);
    float maxDiffOff = 0.0f;
    for (int i = 0; i < 512; ++i) {
        maxDiffOff = std::max(maxDiffOff, std::abs(b1.getSample(0, i) - b2.getSample(0, i)));
    }
    check(maxDiffOff == 0.0f, "v3.3: 0 ULP change when auditionPreset_ is off");

    // Audition on with silent input produces non-zero vocoded output in AUTO mode.
    pAudition.setAuditioningPreset(true, false);
    float peakAud = 0.0f;
    for (int blk = 0; blk < 12; ++blk) {
        b2.clear();
        pAudition.processBlock(b2, midi);
        peakAud = std::max(peakAud, b2.getMagnitude(0, 512));
    }
    check(peakAud > 0.01f && pAudition.isAuditioningPreset() && pAudition.auditionPlayhead01() > 0.0f,
          "v3.3: live audition feeds engine and advances playhead");

    // Audition in MANUAL mode (e.g. Preset 10: KLING KLANG STRINGS) injects Auto-MIDI chords & suppresses MIDI WAIT.
    pAudition.setCurrentProgram(9);
    float peakManual = 0.0f;
    for (int blk = 0; blk < 16; ++blk) {
        b2.clear();
        pAudition.processBlock(b2, midi);
        peakManual = std::max(peakManual, b2.getMagnitude(0, 512));
    }
    check(peakManual > 0.005f, "v3.3: MANUAL preset produces chordal output during audition via Auto-MIDI injector");

    // Dry compare outputs dry voice even on MANUAL preset.
    pAudition.setAuditionDryCompare(true);
    float peakDry = 0.0f;
    for (int blk = 0; blk < 8; ++blk) {
        b2.clear();
        pAudition.processBlock(b2, midi);
        peakDry = std::max(peakDry, b2.getMagnitude(0, 512));
    }
    check(peakDry > 0.01f && pAudition.isAuditionDryCompare(), "v3.3: dry compare outputs level-matched dry voice");
    pAudition.setAuditionDryCompare(false);
    pAudition.setAuditioningPreset(false, false);

    // 3. UI: Header buttons, Drawer mutual exclusivity, Favorites persistence, MIDI WAIT suppression.
    RobovoxAudioProcessor pUi;
    pUi.prepareToPlay(48000.0, 512);
    auto ed = makeEditor(pUi);
    if (ed == nullptr) return;
    check(ed->previewButton().getBounds() == juce::Rectangle<int>(440, 7, 60, 15), "v3.3: [PREVIEW] button bounds");
    check(ed->soundsButton().getBounds() == juce::Rectangle<int>(502, 7, 60, 15), "v3.3: [SOUNDS] button bounds");

    ed->setPresetBrowserOpen(true);
    check(ed->isPresetBrowserOpen() && !ed->isProfilerDrawerOpen() && ed->getHeight() == 640,
          "v3.3: PresetBrowserDrawer expands editor to 760x640");
    ed->setProfilerDrawerOpen(true);
    check(!ed->isPresetBrowserOpen() && ed->isProfilerDrawerOpen() && ed->getHeight() == 580,
          "v3.3: SongProfilerDrawer and PresetBrowserDrawer are mutually exclusive");
    ed->setProfilerDrawerOpen(false);
    check(ed->getHeight() == 420, "v3.3: closing drawers restores 760x420");

    ed->toggleFavoritePreset("love_digital");
    check(ed->isFavoritePreset("love_digital"), "v3.3: favorite star toggles on");
    ed->presetBrowserDrawer().setCategory(robovox::ui::SoundCategory::Favorites);
    ed->setPresetBrowserOpen(true);
    check(ed->presetBrowserDrawer().filteredIndices().size() == 1, "v3.3: Favorites category filters to starred preset");
    ed->presetBrowserDrawer().setCategory(robovox::ui::SoundCategory::All);
    ed->toggleFavoritePreset("love_digital");
    ed->setPresetBrowserOpen(false);

    // MIDI WAIT suppressed while auditioning MANUAL preset.
    pUi.setCurrentProgram(6);  // 07: APEMAN VOCODER (MIDI)
    pUi.setAuditioningPreset(true, false);
    for (int blk = 0; blk < 16; ++blk) {
        b2.clear();
        pUi.processBlock(b2, midi);
    }
    ed->pollTelemetry();
    check(!ed->isMidiWaitActive(), "v3.3: MIDI WAIT overlay suppressed during live audition");
    pUi.setAuditioningPreset(false, false);
}

void testKeroTune97ProfileAndState() {
    const auto tmpDir =
        juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("robovox_test_kerotune97");
    tmpDir.deleteRecursively();
    tmpDir.createDirectory();
    robovox::UserPresetManager::setDirectoryOverride(tmpDir);

    const auto srcFile = tmpDir.getChildFile("19_kero_tune_1997_hard.rvxprofile.json");
    const char* kKeroJson = R"JSON({
      "schema_version": 2,
      "id": "19_kero_tune_1997_hard",
      "name": "USER: 19 KERO TUNE 97",
      "shortName": "KERO 97 HARD",
      "source_ref": { "title": "Late-90s Hard Snap Reference", "duration_sec": 3.0 },
      "selected_variant": 0,
      "variants": [
        {
          "label": "CLOSEST",
          "engine_id": "KeroTune97",
          "scale_id": "Major",
          "root_pc": 6,
          "retune_speed_ms": 0.0,
          "formant_preserve": false,
          "loudness_trim_db": 0.0,
          "params": { "mode": 0, "character": 0, "carrier": 0, "robot": 1.0, "resonance": 14.5, "datarate": 160.0, "formant": 0.0, "consonant": 0.15, "crush": 0.10, "chorus": 0.0, "mix": 1.0, "output": 0.0 },
          "rationale": { "summary": "Early Auto-Tune 0ms snap", "gap_flags": [] }
        }
      ]
    })JSON";
    srcFile.replaceWithText(kKeroJson);

    RobovoxAudioProcessor p;
    p.prepareToPlay(48000.0, 512);
    auto ed = makeEditor(p);
    check(ed != nullptr && ed->handleDroppedProfileFile(srcFile), "kero97: imports KeroTune97 .rvxprofile.json");
    check(p.voiceEngine() == robovox::VoiceEngineId::KeroTune97,
          "kero97: activates VoiceEngineId::KeroTune97 (not clamped to 3)");
    check(robovox::ui::userPresetMeta(*p.activeUserProfile()).category == robovox::ui::SoundCategory::TuneAndFx,
          "kero97: PresetCatalogMeta classifies under TuneAndFx");

    juce::AudioBuffer<float> buf(2, 512);
    juce::MidiBuffer midi;
    float maxOut = 0.0f;
    for (int blk = 0; blk < 12; ++blk) {
        fillSaw(buf, 240.0f, 48000.0);
        p.processBlock(buf, midi);
        maxOut = std::max(maxOut, buf.getMagnitude(0, 0, 512));
    }
    check(allFinite(buf) && maxOut > 1e-3f, "kero97: processes finite audible audio through PluginProcessor");
    ed->pollTelemetry();
    check(ed->display().state().engineBadge == "[KEROTUNE 97]", "kero97: UI displays [KEROTUNE 97] badge");

    // Verify DAW getStateInformation / setStateInformation preserves VoiceEngineId::KeroTune97 (= 4)
    juce::MemoryBlock blob;
    p.getStateInformation(blob);
    RobovoxAudioProcessor restored;
    restored.prepareToPlay(48000.0, 512);
    restored.setStateInformation(blob.getData(), static_cast<int>(blob.getSize()));
    check(restored.voiceEngine() == robovox::VoiceEngineId::KeroTune97,
          "kero97: DAW state round-trip preserves VoiceEngineId::KeroTune97");

    // Verify CarrierSelector 0..7 stepping remains completely intact
    ed->carrierSelector().setCarrierModel(7);
    ed->carrierSelector().stepNext();
    check(ed->carrierSelector().carrierModel() == 0,
          "kero97: CarrierSelector::stepNext still wraps 7 -> 0");

    tmpDir.deleteRecursively();
}

}  // namespace

int main(int argc, char* argv[]) {
    juce::ScopedJuceInitialiser_GUI juceInit;
    // Never touch the user's real skin preference or user presets from tests.
    const auto settings = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("robovox_plugin_tests_ui.settings");
    settings.deleteFile();
    RobovoxAudioProcessorEditor::setSettingsFileOverride(settings);
    const auto emptyUserDir = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("robovox_plugin_tests_empty_user_presets");
    emptyUserDir.deleteRecursively();
    emptyUserDir.createDirectory();
    robovox::UserPresetManager::setDirectoryOverride(emptyUserDir);
    if (argc >= 3 && std::strcmp(argv[1], "--export-au-presets") == 0) {
        const juce::File outDir = juce::File::getCurrentWorkingDirectory().getChildFile(argv[2]);
        return exportAndVerifyAuPresets(outDir) ? 0 : 1;
    }
    testBuses();
    testStateRoundTrip();
    testOversizedAndEmptyBlocks();
    testManualMidiSlicing();
    testMonoOut();
    testPresets();
    testSkinContrast();
    testLabelsAndGeometry();
    testSkinPersistence();
    testAbCompareAndGuides();
    testTelemetryOverlays();
    testPresetMenuGrouping();
    testUserPresetsAndCandidateTree();
    testSidechainAndLowLatency();
    testV2CarrierlessProfiles();
    testV3SongProfilerAndSelfContainedState();
    testV31EarFirstFeatures();
    testV32VoiceCalWizard();
    testPresetBrowserAndLiveAudition();
    testKeroTune97ProfileAndState();
    emptyUserDir.deleteRecursively();
    settings.deleteFile();
    std::printf("%d failure(s)\n", failures);
    return failures == 0 ? 0 : 1;
}
