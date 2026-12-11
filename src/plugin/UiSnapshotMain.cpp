// ROBOVOX-64 — headless UI snapshot: feeds the voice fixture through the processor, then renders the editor to PNG.
// Usage: robovox_ui_snapshot [voice.wav] [output_dir]          (custom output_dir never touches docs/images/)
//        robovox_ui_snapshot --audition [output_dir] [voice.wav] (only the 4 standardized audition PNGs)
// The 4 audition PNGs (2x Retina 1520x840) are always written alongside in output_dir.
#include <algorithm>
#include <cstdio>
#include <cstring>

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "PluginEditor.h"
#include "PluginProcessor.h"

namespace {

constexpr double kSampleRate = 48000.0;
constexpr int kBlock = 512;
constexpr int kSamplesPerUiTick = static_cast<int>(kSampleRate / 30.0);

juce::AudioBuffer<float> loadVoice(const juce::File& file) {
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(file));
    if (reader == nullptr) return {};
    juce::AudioBuffer<float> buffer(1, static_cast<int>(reader->lengthInSamples));
    reader->read(&buffer, 0, buffer.getNumSamples(), 0, true, false);
    const float peak = buffer.getMagnitude(0, buffer.getNumSamples());
    if (peak > 0.0f) buffer.applyGain(juce::Decibels::decibelsToGain(-12.0f) / peak);  // same as CLI --normalize-input -12
    return buffer;
}

// Streams the voice through the processor (looping) and keeps the editor meters ticking at 30 Hz.
// Stops at the first voiced block after minSeconds so the LEDs show activity.
void run(RobovoxAudioProcessor& proc, RobovoxAudioProcessorEditor& editor, const juce::AudioBuffer<float>& voice,
         int& readPos, double minSeconds, juce::MidiBuffer firstMidi) {
    juce::AudioBuffer<float> block(2, kBlock);
    const int minSamples = static_cast<int>(minSeconds * kSampleRate);
    const int maxSamples = minSamples + static_cast<int>(2.0 * kSampleRate);
    int uiCounter = 0;
    for (int done = 0; done < maxSamples; done += kBlock) {
        for (int i = 0; i < kBlock; ++i) {
            const float x = voice.getSample(0, readPos);
            block.setSample(0, i, x);
            block.setSample(1, i, x);
            readPos = (readPos + 1) % voice.getNumSamples();
        }
        juce::MidiBuffer midi;
        if (done == 0) midi.swapWith(firstMidi);
        proc.processBlock(block, midi);
        uiCounter += kBlock;
        if (uiCounter >= kSamplesPerUiTick) {
            uiCounter -= kSamplesPerUiTick;
            editor.pollTelemetry();
        }
        if (done >= minSamples && proc.engine().isVoiced()) break;
    }
    editor.pollTelemetry();
}

bool writePng(juce::Component& component, const juce::File& file) {
    const auto image = component.createComponentSnapshot(component.getLocalBounds(), true, 2.0f);
    file.deleteFile();
    juce::FileOutputStream out(file);
    juce::PNGImageFormat png;
    return out.openedOk() && png.writeImageToStream(image, out);
}

void setPlain(RobovoxAudioProcessor& proc, const char* id, float plainValue) {
    auto* param = proc.state().getParameter(id);
    if (param == nullptr) return;
    param->beginChangeGesture();
    param->setValueNotifyingHost(param->convertTo0to1(plainValue));
    param->endChangeGesture();
}

bool report(bool ok, const juce::File& file) {
    std::printf("%s %s\n", ok ? "wrote" : "FAILED", file.getFullPathName().toRawUTF8());
    return ok;
}

// The 4 standardized audition snapshots, rendered from a fresh processor + editor (no MIDI ever sent).
bool renderAudition(const juce::AudioBuffer<float>& voice, const juce::File& outDir) {
    RobovoxAudioProcessor proc;
    proc.prepareToPlay(kSampleRate, kBlock);
    std::unique_ptr<juce::AudioProcessorEditor> base(proc.createEditorIfNeeded());
    auto* editor = dynamic_cast<RobovoxAudioProcessorEditor*>(base.get());
    if (editor == nullptr) return false;
    editor->setVisible(true);
    int readPos = 0;
    bool ok = true;
    auto shoot = [&](const char* name) {
        editor->dismissPresetCard();
        const auto file = outDir.getChildFile(name);
        ok = report(writePng(*editor, file), file) && ok;
    };

    // 01: Skin 0, Preset 11 DIGITAL LOVE tweaked (VOICE SIZE +2.8 st, CHORUS 68%), voice active.
    editor->setSkin(0);
    proc.setCurrentProgram(10);
    setPlain(proc, robovox::param::kFormant, 2.8f);
    setPlain(proc, robovox::param::kChorus, 0.68f);
    run(proc, *editor, voice, readPos, 0.9, {});
    shoot("01_skin_light_tweaked.png");

    // 02: Skin 1 (Obsidian Instrument Amber), same tweaked state.
    editor->setSkin(1);
    run(proc, *editor, voice, readPos, 0.3, {});
    shoot("02_skin_dark_signature.png");

    // 05: Skin 2 (Titanium Lab Satin), same tweaked state.
    editor->setSkin(2);
    run(proc, *editor, voice, readPos, 0.3, {});
    shoot("05_skin_titanium_lab.png");

    // 06: Skin 3 (Forged Carbon Cyber), same tweaked state.
    editor->setSkin(3);
    run(proc, *editor, voice, readPos, 0.3, {});
    shoot("06_skin_forged_carbon.png");

    // 03: Skin 3 (Forged Carbon Cyber), Touch-to-Explain on VOICE SIZE.
    editor->setTouchExplainPreview(3);
    run(proc, *editor, voice, readPos, 0.3, {});
    shoot("03_touch_to_explain_voice_size.png");
    editor->setTouchExplainPreview(-1);

    // 04: Skin 1, Preset 07 APEMAN VOCODER (MIDI) fed the voice with NO MIDI notes -> MIDI WAIT rescue guide.
    proc.setCurrentProgram(6);
    run(proc, *editor, voice, readPos, 0.9, {});
    ok = editor->isMidiWaitActive() && ok;
    shoot("04_midi_wait_guide.png");
    if (!editor->isMidiWaitActive()) std::fprintf(stderr, "MIDI WAIT overlay not active for 04\n");

    // 07: Skin 3 (Forged Carbon Cyber), CandidateTree 4-variant overlay via dropped .rvxprofile.json.
    const auto sampleFile = outDir.getChildFile("snapshot_sample.rvxprofile.json");
    const char* kSnapshotJson = R"JSON({
      "schema_version": 1,
      "id": "snapshot_digital_twin",
      "name": "USER: DIGITAL TWIN",
      "shortName": "DIGITAL TWIN",
      "source_ref": { "title": "voice.wav", "duration_sec": 3.5 },
      "selected_variant": 0,
      "variants": [
        {
          "label": "CLOSEST", "engine_id": "MoogTalk", "scale_id": "MinorPentatonic", "root_pc": 2, "loudness_trim_db": -1.2,
          "params": { "mode": 0, "character": 0, "carrier": 3, "robot": 0.9, "resonance": 11.8, "datarate": 112.0, "formant": -0.2, "consonant": 0.42, "crush": 0.28, "chorus": 0.0, "mix": 1.0, "output": 0.0 },
          "rationale": { "summary": "1.6m tube formant + sawtooth comb", "gap_flags": [] }
        },
        {
          "label": "BALANCED", "engine_id": "Osc3x", "scale_id": "Major", "root_pc": 9, "loudness_trim_db": 0.0,
          "params": { "mode": 0, "character": 0, "carrier": 1, "robot": 0.78, "resonance": 9.2, "datarate": 140.0, "formant": 0.4, "consonant": 0.35, "crush": 0.2, "chorus": 0.35, "mix": 1.0, "output": 0.0 },
          "rationale": { "summary": "Studio 3xOSC + BBD stereo width", "gap_flags": [] }
        },
        {
          "label": "HARDWARE-PURE", "engine_id": "SpeechLsi", "scale_id": "FixedMonotone", "root_pc": 0, "loudness_trim_db": 0.5,
          "params": { "mode": 0, "character": 1, "carrier": 2, "robot": 0.96, "resonance": 13.0, "datarate": 28.0, "formant": 0.7, "consonant": 0.38, "crush": 0.55, "chorus": 0.0, "mix": 1.0, "output": 0.0 },
          "rationale": { "summary": "Dry vintage TMS/SC-01 chip", "gap_flags": [] }
        },
        {
          "label": "CREATIVE", "engine_id": "DigitechTalker", "scale_id": "NaturalMinor", "root_pc": 6, "loudness_trim_db": 0.8,
          "params": { "mode": 0, "character": 0, "carrier": 6, "robot": 0.88, "resonance": 10.5, "datarate": 170.0, "formant": 1.2, "consonant": 0.36, "crush": 0.18, "chorus": 0.2, "mix": 1.0, "output": 0.0 },
          "rationale": { "summary": "Wideband LPC-24 NuVo clarity", "gap_flags": [] }
        }
      ]
    })JSON";
    sampleFile.replaceWithText(kSnapshotJson);
    editor->setSkin(3);
    const bool imported = editor->handleDroppedProfileFile(sampleFile);
    run(proc, *editor, voice, readPos, 0.3, {});
    const bool treeActive = imported && editor->isCandidateTreeActive();
    if (!treeActive) std::fprintf(stderr, "CandidateTree overlay not active for 07\n");
    const auto candFile = outDir.getChildFile("07_candidate_tree_overlay.png");
    ok = report(writePng(*editor, candFile), candFile) && treeActive && ok;
    sampleFile.deleteFile();

    // 08: Skin 3 (Forged Carbon Cyber), Song Profiler Drawer open (760x580 -> 1520x1160) + Target Ghost bands.
    const auto v3SampleFile = outDir.getChildFile("snapshot_v3_sample.rvxprofile.json");
    const char* kV3SnapshotJson = R"JSON({
      "schema_version": 2,
      "id": "snapshot_any_song_twin",
      "name": "USER: ANY SONG TWIN",
      "shortName": "ANY SONG TWIN",
      "source_ref": { "title": "DIGITAL_REF_SONG.FLAC", "duration_sec": 12.0, "slice_start_sec": 2.4, "slice_duration_sec": 2.5 },
      "selected_variant": 0,
      "variants": [
        {
          "label": "CLOSEST", "engine_id": "DigitechTalker", "scale_id": "MinorPentatonic", "root_pc": 4,
          "auto_chord_mode": "DiatonicTriad",
          "dual_engine": { "enabled": true, "secondary_engine": "EuroVocalistDirect", "secondary_carrier": "EuroVocalist", "blend": 0.42 },
          "target_band_env_16_db": [-38, -32, -26, -22, -20, -19, -22, -24, -23, -25, -27, -30, -33, -36, -40, -45],
          "loudness_trim_db": -0.4,
          "params": { "mode": 0, "character": 0, "carrier": 6, "robot": 0.88, "resonance": 11.4, "datarate": 152.0, "formant": 0.5, "consonant": 0.36, "crush": 0.18, "chorus": 0.25, "mix": 1.0, "output": 0.0 },
          "rationale": { "summary": "DualHybrid + MinorPentatonic + Target Ghost", "gap_flags": [] }
        }
      ]
    })JSON";
    v3SampleFile.replaceWithText(kV3SnapshotJson);
    editor->setSkin(3);
    editor->handleDroppedProfileFile(v3SampleFile);
    editor->showCandidateTree(false);
    robovox::ui::ProfilerUiState demoSt;
    demoSt.phase = robovox::ui::ProfilerUiState::Phase::Ready;
    demoSt.progress01 = 1.0f;
    demoSt.statusText = "4 VARIANTS READY  -  SOT 0.041";
    demoSt.sourceTitle = "DIGITAL_REF_SONG.FLAC";
    demoSt.durationSec = 12.0;
    demoSt.sliceStartSec = 2.4;
    demoSt.sliceDurationSec = 2.5;
    demoSt.hasWaveform = true;
    for (std::size_t i = 0; i < demoSt.waveformPeaks.size(); ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(demoSt.waveformPeaks.size());
        demoSt.waveformPeaks[i] = 0.22f + 0.68f * std::abs(std::sin(t * 21.0f) * std::cos(t * 5.7f));
    }
    for (std::size_t i = 0; i < demoSt.waveformPeaks960.size(); ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(demoSt.waveformPeaks960.size());
        demoSt.waveformPeaks960[i] = 0.20f + 0.72f * std::abs(std::sin(t * 21.0f) * std::cos(t * 5.7f));
    }
    demoSt.waveformPeakCount = 960;
    demoSt.hotspots = {{2.4, 4.9, 0.94, "CHORUS"}, {7.6, 10.0, 0.78, "LEAD"}};
    demoSt.strandMatchPct = {{94.2f, 91.0f, 87.5f, 89.8f}};
    demoSt.isolationBackend = "onnx_mdx_voc_ft_refusion";
    demoSt.hasUserVoiceCal = true;
    demoSt.userVoiceSummary = "F0 142HZ (C#3) | FMT +0.6ST | CONS +0.02";
    demoSt.resultProfileFile = v3SampleFile;
    editor->profilerClient().setStateForTesting(demoSt);
    editor->setProfilerDrawerOpen(true);
    run(proc, *editor, voice, readPos, 0.3, {});
    shoot("08_song_profiler_drawer.png");

    // 09: Skin 3 (Forged Carbon Cyber), Guided 3s My Voice Calibration Wizard + [VOICE CAL OK] / [ONNX] badges.
    editor->openVoiceCalWizard(true);
    run(proc, *editor, voice, readPos, 0.3, {});
    const bool calWizActive = editor->isVoiceCalWizardActive();
    if (!calWizActive) std::fprintf(stderr, "VoiceCalWizard overlay not active for 09\n");
    ok = calWizActive && ok;
    shoot("09_voice_calibration_wizard.png");
    editor->openVoiceCalWizard(false);
    editor->setProfilerDrawerOpen(false);

    // 10: Skin 3 (Forged Carbon Cyber), Preset Browser Drawer + Live Audition active.
    proc.setCurrentProgram(10);  // 11: DIGITAL LOVE
    editor->toggleFavoritePreset("digital_love");
    editor->toggleFavoritePreset("apeman");
    editor->setPresetBrowserOpen(true);
    proc.setAuditioningPreset(true, false);
    run(proc, *editor, voice, readPos, 0.3, {});
    shoot("10_preset_browser_drawer.png");
    proc.setAuditioningPreset(false);
    editor->setPresetBrowserOpen(false);

    v3SampleFile.deleteFile();
    return ok;
}

juce::File resolveRepoRoot() {
    auto walkUp = [](juce::File cur) -> juce::File {
        for (int depth = 0; depth < 8 && cur.exists(); ++depth) {
            if (cur.getChildFile("CMakeLists.txt").existsAsFile() &&
                cur.getChildFile("tests/fixtures/voice.wav").existsAsFile()) {
                return cur;
            }
            const auto parent = cur.getParentDirectory();
            if (parent == cur) break;
            cur = parent;
        }
        return {};
    };
    const auto fromCwd = walkUp(juce::File::getCurrentWorkingDirectory());
    if (fromCwd.exists()) return fromCwd;
    const auto exeDir = juce::File::getSpecialLocation(juce::File::currentExecutableFile).getParentDirectory();
    const auto fromExe = walkUp(exeDir);
    if (fromExe.exists()) return fromExe;
    return juce::File::getCurrentWorkingDirectory();
}

}  // namespace

int main(int argc, char* argv[]) {
    juce::ScopedJuceInitialiser_GUI juceInit;
    const juce::File source = resolveRepoRoot();
    const bool auditionOnly = argc > 1 && std::strcmp(argv[1], "--audition") == 0;
    const int voiceArg = auditionOnly ? 3 : 1;
    const juce::File cwd = juce::File::getCurrentWorkingDirectory();
    const juce::File voiceFile = argc > voiceArg ? cwd.getChildFile(argv[voiceArg]) : source.getChildFile("tests/fixtures/voice.wav");
    const bool customOutDir = argc > 2;  // argv[2] is the output dir in both modes
    const juce::File outDir = customOutDir ? cwd.getChildFile(argv[2])
                                           : source.getChildFile(auditionOnly ? "reports/audition" : "reports");
    outDir.createDirectory();
    // Skin choice is persisted per user; headless runs keep their own settings file next to the PNGs.
    RobovoxAudioProcessorEditor::setSettingsFileOverride(outDir.getChildFile("robovox_ui_snapshot.settings"));
    const auto snapUserDir = outDir.getChildFile("robovox_snapshot_user_presets");
    snapUserDir.deleteRecursively();
    snapUserDir.createDirectory();
    robovox::UserPresetManager::setDirectoryOverride(snapUserDir);

    const auto voice = loadVoice(voiceFile);
    if (voice.getNumSamples() == 0) {
        std::fprintf(stderr, "cannot read %s\n", voiceFile.getFullPathName().toRawUTF8());
        snapUserDir.deleteRecursively();
        return 1;
    }
    if (auditionOnly) {
        const bool audOk = renderAudition(voice, outDir);
        snapUserDir.deleteRecursively();
        return audOk ? 0 : 1;
    }

    RobovoxAudioProcessor proc;
    proc.prepareToPlay(kSampleRate, kBlock);
    std::unique_ptr<juce::AudioProcessorEditor> base(proc.createEditorIfNeeded());
    auto* editor = dynamic_cast<RobovoxAudioProcessorEditor*>(base.get());
    if (editor == nullptr) return 1;
    editor->setVisible(true);
    editor->setSkin(0);

    int readPos = 0;
    auto saveToDirs = [&](juce::Component& comp, const juce::String& filename, juce::File& mainFile) -> bool {
        editor->dismissPresetCard();  // legacy shots document the live 16-band matrix
        mainFile = outDir.getChildFile(filename);
        bool ok = writePng(comp, mainFile);
        if (customOutDir) return ok;  // a custom output_dir never overwrites docs/images/ or reports/
        const auto docsDir = source.getChildFile("docs/images");
        if (docsDir.exists()) {
            const auto f2 = docsDir.getChildFile(filename);
            writePng(comp, f2);
        }
        const auto reportsDir = source.getChildFile("reports");
        if (reportsDir.exists()) {
            const auto f3 = reportsDir.getChildFile(filename);
            writePng(comp, f3);
        }
        return ok;
    };

    run(proc, *editor, voice, readPos, 0.9, {});
    juce::File autoPng;
    const bool autoOk = saveToDirs(*editor, "ui_snapshot.png", autoPng);

    proc.state().getParameter(robovox::param::kMode)->setValueNotifyingHost(1.0f);
    juce::MidiBuffer chord;
    for (int note : {53, 56, 60}) chord.addEvent(juce::MidiMessage::noteOn(1, note, 0.8f), 0);  // Fm: F3 G#3 C4
    run(proc, *editor, voice, readPos, 0.6, chord);
    juce::File manualPng;
    const bool manualOk = saveToDirs(*editor, "ui_snapshot_manual.png", manualPng);

    proc.setCurrentProgram(1);  // 02: ELECTRONIC APEMAN
    run(proc, *editor, voice, readPos, 0.9, {});
    juce::File retroPng;
    const bool retroOk = saveToDirs(*editor, "ui_snapshot_retro.png", retroPng);

    proc.setCurrentProgram(10);  // 11: DIGITAL LOVE
    run(proc, *editor, voice, readPos, 0.9, {});
    juce::File dlPng;
    const bool dlOk = saveToDirs(*editor, "ui_snapshot_digital_love.png", dlPng);

    proc.setCurrentProgram(11);  // 12: DANCE FLOOR
    juce::MidiBuffer pbMidi;
    pbMidi.addEvent(juce::MidiMessage::pitchWheel(1, 8192 + 4096), 0);  // PitchBend +1.0 st
    run(proc, *editor, voice, readPos, 0.9, pbMidi);
    juce::File dfPng;
    const bool dfOk = saveToDirs(*editor, "ui_snapshot_dance_floor.png", dfPng);

    proc.setCurrentProgram(12);  // 13: COMPUTER LOVE FM
    juce::MidiBuffer fmMidi;
    fmMidi.addEvent(juce::MidiMessage::controllerEvent(1, 1, 64), 0);    // ModWheel 50%
    fmMidi.addEvent(juce::MidiMessage::controllerEvent(1, 64, 127), 0);  // Sustain / Freeze
    run(proc, *editor, voice, readPos, 0.9, fmMidi);
    juce::File clPng;
    const bool clOk = saveToDirs(*editor, "ui_snapshot_computer_love.png", clPng);

    proc.setCurrentProgram(13);  // 14: RYDEEN JOA (KORG PS-3100 KLM-62)
    juce::MidiBuffer rydMidi;
    rydMidi.addEvent(juce::MidiMessage::pitchWheel(1, 8192), 0);         // Reset PitchBend 0 st
    rydMidi.addEvent(juce::MidiMessage::controllerEvent(1, 1, 0), 0);    // Reset ModWheel 0%
    rydMidi.addEvent(juce::MidiMessage::controllerEvent(1, 64, 0), 0);   // Release Sustain / Freeze
    run(proc, *editor, voice, readPos, 0.9, rydMidi);
    juce::File rydPng;
    const bool rydOk = saveToDirs(*editor, "ui_snapshot_rydeen_joa.png", rydPng);

    proc.setCurrentProgram(14);  // 15: HARDER BETTER TALKER (DigiTech Talker LPC-24 NuVo)
    run(proc, *editor, voice, readPos, 0.9, {});
    juce::File hbPng;
    const bool hbOk = saveToDirs(*editor, "ui_snapshot_harder_better.png", hbPng);

    proc.setCurrentProgram(15);  // 16: BLUE DA BA DEE (Eiffel 65 EuroVocalist TD-PSOLA)
    run(proc, *editor, voice, readPos, 0.9, {});
    juce::File bluePng;
    const bool blueOk = saveToDirs(*editor, "ui_snapshot_blue_da_ba_dee.png", bluePng);

    base.reset();
    const bool auditionOk = renderAudition(voice, outDir);
    snapUserDir.deleteRecursively();
    std::printf("%s %s\n%s %s\n%s %s\n%s %s\n%s %s\n%s %s\n%s %s\n%s %s\n%s %s\n",
                autoOk ? "wrote" : "FAILED", autoPng.getFullPathName().toRawUTF8(),
                manualOk ? "wrote" : "FAILED", manualPng.getFullPathName().toRawUTF8(),
                retroOk ? "wrote" : "FAILED", retroPng.getFullPathName().toRawUTF8(),
                dlOk ? "wrote" : "FAILED", dlPng.getFullPathName().toRawUTF8(),
                dfOk ? "wrote" : "FAILED", dfPng.getFullPathName().toRawUTF8(),
                clOk ? "wrote" : "FAILED", clPng.getFullPathName().toRawUTF8(),
                rydOk ? "wrote" : "FAILED", rydPng.getFullPathName().toRawUTF8(),
                hbOk ? "wrote" : "FAILED", hbPng.getFullPathName().toRawUTF8(),
                blueOk ? "wrote" : "FAILED", bluePng.getFullPathName().toRawUTF8());
    return autoOk && manualOk && retroOk && dlOk && dfOk && clOk && rydOk && hbOk && blueOk && auditionOk ? 0 : 1;
}
