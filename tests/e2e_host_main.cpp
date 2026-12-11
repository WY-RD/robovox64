// ROBOVOX-64 end-to-end host: loads the plugin BINARY (VST3 bundle or registered AU) through
// juce::AudioPluginFormatManager and renders a WAV file block by block with a MidiBuffer,
// the same way a DAW drives an insert effect. It never links the DSP engine directly.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <memory>
#include <optional>
#include <vector>

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_audio_processors/juce_audio_processors.h>

#include "../src/dsp/RobovoxPresets.h"

namespace {

constexpr const char* kAuIdentifier = "AudioUnit:Effects/aumf,Rv64,Jrvs";

struct NoteEvent {
    int sample = 0;
    int note = 60;
    bool on = true;
};

struct HostOptions {
    juce::String format = "vst3";
    juce::String plugin;
    juce::String preset;
    juce::File presetFile;
    juce::File in, out;
    juce::File exportVstPresetsDir;
    int block = 512;
    std::optional<double> sampleRate;
    double tailSeconds = 0.25;
    int bits = 32;
    std::vector<std::pair<juce::String, float>> params;
    std::vector<int> heldNotes;
    juce::File midiFile;
    juce::String noteSeq;
};

void printUsage() {
    std::puts(
        "usage: robovox_e2e_host --in in.wav --out out.wav [--format vst3|au] [--plugin path.vst3]\n"
        "       [--preset index|name] [--preset-file file.vstpreset|file.aupreset]\n"
        "       [--character modern|retro] [--retro]\n"
        "       [--block N] [--sr Hz] [--tail seconds] [--bits 16|32]\n"
        "       [--param id=normalized0..1]... [--notes 53,56,60]\n"
        "       [--midi file.mid] [--note-seq \"start_s:note:dur_s,...\"]\n"
        "       [--export-vstpresets out_dir]\n"
        "  --param matches the parameter ID or name (case-insensitive); the value is normalized\n"
        "  (mode: AUTO=0, MANUAL=1). --notes are held for the whole render.");
}

std::vector<int> parseIntList(const juce::String& text) {
    std::vector<int> values;
    for (const auto& token : juce::StringArray::fromTokens(text, ",", ""))
        if (token.trim().isNotEmpty()) values.push_back(token.trim().getIntValue());
    return values;
}

bool parseArgs(int argc, char** argv, HostOptions& o) {
    for (int i = 1; i < argc; ++i) {
        const juce::String key(argv[i]);
        if (key == "--retro") {
            o.params.emplace_back("character", 1.0f);
            continue;
        }
        if (i + 1 >= argc) return false;
        const juce::String value(argv[++i]);
        if (key == "--format") o.format = value.toLowerCase();
        else if (key == "--plugin") o.plugin = value;
        else if (key == "--preset") o.preset = value;
        else if (key == "--preset-file") o.presetFile = juce::File::getCurrentWorkingDirectory().getChildFile(value);
        else if (key == "--character") {
            o.params.emplace_back("character", (value.equalsIgnoreCase("retro") || value.equalsIgnoreCase("vintage")) ? 1.0f : 0.0f);
        }
        else if (key == "--in") o.in = juce::File::getCurrentWorkingDirectory().getChildFile(value);
        else if (key == "--out") o.out = juce::File::getCurrentWorkingDirectory().getChildFile(value);
        else if (key == "--export-vstpresets") o.exportVstPresetsDir = juce::File::getCurrentWorkingDirectory().getChildFile(value);
        else if (key == "--block") o.block = std::max(1, value.getIntValue());
        else if (key == "--sr") o.sampleRate = value.getDoubleValue();
        else if (key == "--tail") o.tailSeconds = std::max(0.0, value.getDoubleValue());
        else if (key == "--bits") o.bits = value.getIntValue() == 16 ? 16 : 32;
        else if (key == "--param") o.params.emplace_back(value.upToFirstOccurrenceOf("=", false, false),
                                                          value.fromFirstOccurrenceOf("=", false, false).getFloatValue());
        else if (key == "--notes") o.heldNotes = parseIntList(value);
        else if (key == "--midi") o.midiFile = juce::File::getCurrentWorkingDirectory().getChildFile(value);
        else if (key == "--note-seq") o.noteSeq = value;
        else return false;
    }
    return o.exportVstPresetsDir != juce::File() || (o.in != juce::File() && o.out != juce::File());
}

// ---- MIDI schedule -----------------------------------------------------------------------

int toSample(double seconds, double rate) { return static_cast<int>(std::llround(seconds * rate)); }

void appendNoteSeq(const juce::String& seq, double rate, std::vector<NoteEvent>& events) {
    for (const auto& item : juce::StringArray::fromTokens(seq, ",", "")) {
        const auto parts = juce::StringArray::fromTokens(item.trim(), ":", "");
        if (parts.size() != 3) continue;
        const double start = parts[0].getDoubleValue();
        const int note = parts[1].getIntValue();
        events.push_back({toSample(start, rate), note, true});
        events.push_back({toSample(start + parts[2].getDoubleValue(), rate), note, false});
    }
}

bool appendMidiFile(const juce::File& file, double rate, std::vector<NoteEvent>& events) {
    juce::FileInputStream stream(file);
    juce::MidiFile midi;
    if (!stream.openedOk() || !midi.readFrom(stream)) return false;
    midi.convertTimestampTicksToSeconds();  // honours the file's tempo map
    for (int t = 0; t < midi.getNumTracks(); ++t) {
        for (const auto* holder : *midi.getTrack(t)) {
            const auto& m = holder->message;
            if (m.isNoteOn()) events.push_back({toSample(m.getTimeStamp(), rate), m.getNoteNumber(), true});
            else if (m.isNoteOff()) events.push_back({toSample(m.getTimeStamp(), rate), m.getNoteNumber(), false});
        }
    }
    return true;
}

// Note-offs sort before note-ons at the same sample so repeated notes retrigger cleanly.
void sortEvents(std::vector<NoteEvent>& events) {
    std::stable_sort(events.begin(), events.end(), [](const NoteEvent& a, const NoteEvent& b) {
        return a.sample != b.sample ? a.sample < b.sample : (!a.on && b.on);
    });
}

// ---- Plugin loading ----------------------------------------------------------------------

std::unique_ptr<juce::AudioPluginInstance> loadPlugin(const HostOptions& o, double rate, juce::String& error) {
    juce::AudioPluginFormatManager manager;
    manager.addDefaultFormats();
    const juce::String wanted = o.format == "au" ? "AudioUnit" : "VST3";
    const juce::String identifier = o.format == "au" ? juce::String(kAuIdentifier) : o.plugin;

    for (auto* format : manager.getFormats()) {
        if (format->getName() != wanted) continue;
        juce::OwnedArray<juce::PluginDescription> types;
        format->findAllTypesForFile(types, identifier);
        if (types.isEmpty()) {
            error = "no " + wanted + " plugin found for '" + identifier + "'";
            return nullptr;
        }
        std::printf("loaded: %s | %s %s | %s\n", types[0]->name.toRawUTF8(), types[0]->pluginFormatName.toRawUTF8(),
                    types[0]->version.toRawUTF8(), types[0]->fileOrIdentifier.toRawUTF8());
        return manager.createPluginInstance(*types[0], rate, o.block, error);
    }
    error = wanted + " hosting is not compiled into this host";
    return nullptr;
}

juce::AudioProcessorParameter* findParameter(juce::AudioPluginInstance& plugin, const juce::String& key) {
    for (auto* p : plugin.getParameters()) {
        const auto* hosted = dynamic_cast<juce::HostedAudioProcessorParameter*>(p);
        const bool idMatch = hosted != nullptr && hosted->getParameterID().equalsIgnoreCase(key);
        if (idMatch || p->getName(64).equalsIgnoreCase(key)) return p;
    }
    return nullptr;
}

int resolvePresetAlias(const juce::String& name) {
    struct Entry { const char* key; int idx; };
    static constexpr Entry kTable[] = {
        {"default", 0}, {"studio", 0}, {"01", 0},
        {"cyber_primate", 1}, {"apeman", 1}, {"electronic_apeman", 1}, {"bartos", 1}, {"02", 1},
        {"primate_open", 2}, {"apeman_open", 2}, {"apeman_direct", 2}, {"apeman_classic", 2}, {"03", 2},
        {"primate_tube", 3}, {"apeman_tube", 3}, {"apeman_clean", 3}, {"04", 3},
        {"primate_grit", 4}, {"apeman_grit", 4}, {"05", 4},
        {"primate_ambient", 5}, {"apeman_ambient", 5}, {"06", 5},
        {"primate_midi", 6}, {"apeman_midi", 6}, {"07", 6},
        {"techno_bistro", 7}, {"electric_cafe", 7}, {"musique", 7}, {"08", 7},
        {"phoneme_raw", 8}, {"votrax_raw", 8}, {"votrax", 8}, {"09", 8},
        {"dusseldorf_strings", 9}, {"kling_klang", 9}, {"strings", 9}, {"10", 9},
        {"love_digital", 10}, {"digital_love", 10}, {"daft_punk", 10}, {"discovery", 10}, {"digi_love", 10}, {"11", 10},
        {"funk_floor", 11}, {"dance_floor", 11}, {"zapp", 11}, {"roger", 11}, {"troutman", 11}, {"12", 11},
        {"mainframe_love", 12}, {"computer_love", 12}, {"fm_talkbox", 12}, {"comp_love", 12}, {"13", 12},
        {"thunder_cry", 13}, {"rydeen_joa", 13}, {"rydeen", 13}, {"ymo", 13}, {"joa", 13}, {"14", 13},
        {"faster_stronger", 14}, {"harder_better", 14}, {"hbfs", 14}, {"talker", 14}, {"digitech", 14}, {"nuvo", 14}, {"lpc24", 14}, {"15", 14},
        {"euro_blue", 15}, {"blue_da_ba_dee", 15}, {"blue", 15}, {"blue65", 15}, {"im_blue", 15}, {"eiffel", 15}, {"eiffel65", 15}, {"vocalist", 15}, {"16", 15},
    };
    for (const auto& e : kTable) {
        if (name.equalsIgnoreCase(e.key)) return e.idx;
    }
    return -1;
}

struct VstPresetLoaderVisitor final : juce::ExtensionsVisitor {
    const juce::MemoryBlock& data;
    bool loadedOk = false;
    explicit VstPresetLoaderVisitor(const juce::MemoryBlock& b) : data(b) {}
    void visitVST3Client(const VST3Client& client) override {
        loadedOk = client.setPreset(data);
    }
};

bool loadAuPresetIntoPlugin(juce::AudioPluginInstance& plugin, const juce::File& file) {
    const auto plist = juce::XmlDocument::parse(file);
    if (plist == nullptr || !plist->hasTagName("plist")) return false;
    const auto* dict = plist->getChildByName("dict");
    if (dict == nullptr) return false;
    for (int c = 0; c + 1 < dict->getNumChildElements(); ++c) {
        const auto* k = dict->getChildElement(c);
        const auto* v = dict->getChildElement(c + 1);
        if (k->hasTagName("key") && k->getAllSubText().trim() == "jucePluginState" && v->hasTagName("data")) {
            juce::MemoryOutputStream decoded;
            if (!juce::Base64::convertFromBase64(decoded, v->getAllSubText().removeCharacters(" \t\r\n"))) return false;
            const juce::MemoryBlock inner(decoded.getData(), decoded.getDataSize());
            juce::XmlElement vst3State("VST3PluginState");
            vst3State.createNewChildElement("IComponent")->addTextElement(inner.toBase64Encoding());
            juce::MemoryBlock wrapped;
            juce::AudioProcessor::copyXmlToBinary(vst3State, wrapped);
            plugin.setStateInformation(wrapped.getData(), static_cast<int>(wrapped.getSize()));
            return true;
        }
    }
    return false;
}

bool loadPresetFile(juce::AudioPluginInstance& plugin, const juce::File& file) {
    if (!file.existsAsFile()) return false;
    if (file.hasFileExtension(".aupreset")) return loadAuPresetIntoPlugin(plugin, file);
    juce::MemoryBlock data;
    if (!file.loadFileAsData(data) || data.getSize() == 0) return false;
    VstPresetLoaderVisitor visitor(data);
    plugin.getExtensions(visitor);
    return visitor.loadedOk;
}

bool applyParameters(juce::AudioPluginInstance& plugin, const HostOptions& o) {
    if (o.preset.isNotEmpty()) {
        int found = resolvePresetAlias(o.preset);
        const int numProgs = plugin.getNumPrograms();
        if (found < 0 && o.preset.containsOnly("0123456789")) {
            const int idx = o.preset.getIntValue();
            if (idx >= 0 && idx < numProgs) found = idx;
        }
        const juce::String querySpaced = o.preset.replaceCharacter('_', ' ');
        for (int i = 0; found < 0 && i < numProgs; ++i) {
            const juce::String progName = plugin.getProgramName(i);
            if (progName.containsIgnoreCase(o.preset) || progName.containsIgnoreCase(querySpaced)) found = i;
        }
        const auto tokens = juce::StringArray::fromTokens(querySpaced, " ", "");
        for (int i = 0; found < 0 && !tokens.isEmpty() && i < numProgs; ++i) {
            const juce::String progName = plugin.getProgramName(i);
            bool allMatch = true;
            for (const auto& tok : tokens) {
                if (tok.isNotEmpty() && !progName.containsIgnoreCase(tok)) {
                    allMatch = false;
                    break;
                }
            }
            if (allMatch) found = i;
        }
        if (found < 0) {
            std::fprintf(stderr, "error: unknown preset '%s'\n", o.preset.toRawUTF8());
            return false;
        }
        plugin.setCurrentProgram(found);
        std::printf("preset [%d] = %s\n", found, plugin.getProgramName(found).toRawUTF8());
    }
    if (o.presetFile != juce::File()) {
        if (!loadPresetFile(plugin, o.presetFile)) {
            std::fprintf(stderr, "error: failed to load preset file '%s'\n", o.presetFile.getFullPathName().toRawUTF8());
            return false;
        }
        std::printf("preset-file = %s (currentProgram=%d: %s)\n", o.presetFile.getFileName().toRawUTF8(),
                    plugin.getCurrentProgram(), plugin.getProgramName(plugin.getCurrentProgram()).toRawUTF8());
    }
    for (const auto& [key, value] : o.params) {
        auto* p = findParameter(plugin, key);
        if (p == nullptr) {
            std::fprintf(stderr, "error: unknown parameter '%s'\n", key.toRawUTF8());
            return false;
        }
        p->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, value));
        std::printf("param %s = %.4f (%s)\n", p->getName(64).toRawUTF8(), static_cast<double>(p->getValue()),
                    p->getCurrentValueAsText().toRawUTF8());
    }
    return true;
}

// ---- Rendering ---------------------------------------------------------------------------

bool readMono(const juce::File& file, std::vector<float>& mono, double& rate) {
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(file));
    if (reader == nullptr) return false;
    const int frames = static_cast<int>(reader->lengthInSamples);
    const int channels = static_cast<int>(reader->numChannels);
    juce::AudioBuffer<float> buffer(channels, frames);
    reader->read(&buffer, 0, frames, 0, true, true);
    mono.assign(static_cast<std::size_t>(frames), 0.0f);
    for (int ch = 0; ch < channels; ++ch)
        for (int i = 0; i < frames; ++i) mono[static_cast<std::size_t>(i)] += buffer.getSample(ch, i) / static_cast<float>(channels);
    rate = reader->sampleRate;
    return true;
}

void fillBlockMidi(juce::MidiBuffer& midi, const std::vector<NoteEvent>& events, std::size_t& next, int start, int n) {
    midi.clear();
    while (next < events.size() && events[next].sample < start + n) {
        const auto& e = events[next++];
        const int offset = std::max(0, e.sample - start);
        const auto msg = e.on ? juce::MidiMessage::noteOn(1, e.note, 1.0f) : juce::MidiMessage::noteOff(1, e.note);
        midi.addEvent(msg, offset);
    }
}

// Like a DAW with plugin delay compensation: feeds `latency` extra silent samples and drops the
// first `latency` output samples, so the result lines up with the input timeline.
juce::AudioBuffer<float> render(juce::AudioPluginInstance& plugin, const std::vector<float>& mono, int block,
                                const std::vector<NoteEvent>& events, int latency) {
    const int length = static_cast<int>(mono.size());
    const int total = length + latency;
    const int mainInCh = plugin.getBusCount(true) > 0 && plugin.getBus(true, 0) != nullptr
                             ? plugin.getBus(true, 0)->getNumberOfChannels()
                             : plugin.getTotalNumInputChannels();
    const int inChannels = std::min(mainInCh, plugin.getTotalNumInputChannels());
    const int channels = std::max({plugin.getTotalNumInputChannels(), plugin.getTotalNumOutputChannels(), 2});
    std::vector<float> padded(mono);
    padded.resize(static_cast<std::size_t>(total), 0.0f);
    juce::AudioBuffer<float> rendered(2, total), io(channels, block);
    juce::MidiBuffer midi;
    std::size_t next = 0;
    for (int pos = 0; pos < total; pos += block) {
        const int n = std::min(block, total - pos);
        io.setSize(channels, n, false, false, true);
        io.clear();
        for (int ch = 0; ch < inChannels; ++ch) io.copyFrom(ch, 0, padded.data() + pos, n);
        fillBlockMidi(midi, events, next, pos, n);
        plugin.processBlock(io, midi);
        for (int ch = 0; ch < 2; ++ch) rendered.copyFrom(ch, pos, io, std::min(ch, plugin.getTotalNumOutputChannels() - 1), 0, n);
    }
    juce::AudioBuffer<float> out(2, length);
    for (int ch = 0; ch < 2; ++ch) out.copyFrom(ch, 0, rendered, ch, latency, length);
    return out;
}

bool writeWav(const juce::File& file, const juce::AudioBuffer<float>& audio, double rate, int bits) {
    file.deleteFile();
    std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::FileOutputStream>(file);
    const auto format = bits == 32 ? juce::AudioFormatWriterOptions::SampleFormat::floatingPoint
                                   : juce::AudioFormatWriterOptions::SampleFormat::integral;
    const auto options = juce::AudioFormatWriterOptions{}.withSampleRate(rate).withNumChannels(2).withBitsPerSample(bits)
                             .withSampleFormat(format);
    juce::WavAudioFormat wav;
    auto writer = wav.createWriterFor(stream, options);
    return writer != nullptr && writer->writeFromAudioSampleBuffer(audio, 0, audio.getNumSamples());
}

int reportStats(const juce::AudioBuffer<float>& audio, const juce::File& out) {
    std::size_t nonFinite = 0;
    double sumSq = 0.0;
    float peak = 0.0f;
    for (int ch = 0; ch < audio.getNumChannels(); ++ch) {
        for (int i = 0; i < audio.getNumSamples(); ++i) {
            const float v = audio.getSample(ch, i);
            if (!std::isfinite(v)) { ++nonFinite; continue; }
            peak = std::max(peak, std::fabs(v));
            sumSq += static_cast<double>(v) * v;
        }
    }
    const double count = std::max(1.0, static_cast<double>(audio.getNumChannels()) * audio.getNumSamples());
    std::printf("Peak: %.2f dBFS  RMS: %.2f dBFS  NaN/Inf: %zu  -> %s\n", 20.0 * std::log10(std::max(peak, 1.0e-10f)),
                10.0 * std::log10(std::max(sumSq / count, 1.0e-20)), nonFinite, out.getFullPathName().toRawUTF8());
    return nonFinite == 0 ? 0 : 2;
}

std::optional<std::vector<NoteEvent>> buildSchedule(const HostOptions& o, int totalSamples, double rate) {
    std::vector<NoteEvent> events;
    for (int note : o.heldNotes) {
        events.push_back({0, note, true});
        events.push_back({totalSamples - 1, note, false});
    }
    if (o.noteSeq.isNotEmpty()) appendNoteSeq(o.noteSeq, rate, events);
    if (o.midiFile != juce::File() && !appendMidiFile(o.midiFile, rate, events)) return std::nullopt;
    sortEvents(events);
    return events;
}

struct PresetExporterVisitor final : juce::ExtensionsVisitor {
    juce::MemoryBlock presetData;
    void visitVST3Client(const VST3Client& client) override {
        presetData = client.getPreset();
    }
};

std::vector<float> snapshotParamValues(juce::AudioPluginInstance& plugin) {
    std::vector<float> vals;
    for (auto* p : plugin.getParameters()) vals.push_back(p->getValue());
    return vals;
}

bool paramValuesMatch(juce::AudioPluginInstance& plugin, const std::vector<float>& expected) {
    const auto& params = plugin.getParameters();
    if (params.size() != static_cast<int>(expected.size())) return false;
    for (int i = 0; i < params.size(); ++i) {
        if (std::abs(params[i]->getValue() - expected[static_cast<std::size_t>(i)]) > 1.0e-4f) return false;
    }
    return true;
}

constexpr const char* kPresetSlugs[robovox::kNumPresets] = {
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
};

int exportVstPresets(const HostOptions& o) {
    juce::String error;
    auto plugin = loadPlugin(o, 48000.0, error);
    if (plugin == nullptr) {
        std::fprintf(stderr, "error: plugin load failed: %s\n", error.toRawUTF8());
        return 3;
    }
    const int numProgs = plugin->getNumPrograms();
    if (numProgs < robovox::kNumPresets) {
        std::fprintf(stderr, "error: expected at least %d programs, got %d\n", robovox::kNumPresets, numProgs);
        return 1;
    }
    o.exportVstPresetsDir.createDirectory();
    for (int i = 0; i < robovox::kNumPresets; ++i) {
        plugin->setCurrentProgram(i);
        const auto expectedVals = snapshotParamValues(*plugin);
        PresetExporterVisitor visitor;
        plugin->getExtensions(visitor);
        if (visitor.presetData.getSize() == 0) {
            std::fprintf(stderr, "error: failed to export VST3 preset [%d]\n", i);
            return 1;
        }
        const juce::File outFile = o.exportVstPresetsDir.getChildFile(juce::String(kPresetSlugs[i]) + ".vstpreset");
        if (!outFile.replaceWithData(visitor.presetData.getData(), visitor.presetData.getSize())) {
            std::fprintf(stderr, "error: cannot write %s\n", outFile.getFullPathName().toRawUTF8());
            return 1;
        }
        // Switch to a different program first, then reload the .vstpreset from disk and verify full restoration.
        plugin->setCurrentProgram((i + 1) % robovox::kNumPresets);
        if (!loadPresetFile(*plugin, outFile) || plugin->getCurrentProgram() != i || !paramValuesMatch(*plugin, expectedVals)) {
            std::fprintf(stderr, "error: failed cross-program disk round-trip for VST3 preset [%d] (%s)\n",
                         i, outFile.getFullPathName().toRawUTF8());
            return 1;
        }
        std::printf("exported & verified VST3 preset [%d] (%s): %s (%zu bytes)\n",
                    i, plugin->getProgramName(i).toRawUTF8(), outFile.getFullPathName().toRawUTF8(),
                    visitor.presetData.getSize());
    }
    return 0;
}

int run(const HostOptions& o) {
    if (o.exportVstPresetsDir != juce::File()) {
        return exportVstPresets(o);
    }
    std::vector<float> mono;
    double fileRate = 0.0;
    if (!readMono(o.in, mono, fileRate)) {
        std::fprintf(stderr, "error: cannot read %s\n", o.in.getFullPathName().toRawUTF8());
        return 1;
    }
    const double rate = o.sampleRate.value_or(fileRate);
    mono.resize(mono.size() + static_cast<std::size_t>(o.tailSeconds * rate), 0.0f);
    const auto events = buildSchedule(o, static_cast<int>(mono.size()), rate);
    if (!events) {
        std::fprintf(stderr, "error: cannot read MIDI file %s\n", o.midiFile.getFullPathName().toRawUTF8());
        return 1;
    }

    juce::String error;
    auto plugin = loadPlugin(o, rate, error);
    if (plugin == nullptr) {
        std::fprintf(stderr, "error: plugin load failed: %s\n", error.toRawUTF8());
        return 3;
    }
    if (!applyParameters(*plugin, o)) return 1;
    bool layoutSet = false;
    if (plugin->getBusCount(true) > 1) {
        auto layout = plugin->getBusesLayout();
        if (layout.inputBuses.size() > 1) {
            layout.inputBuses.set(1, juce::AudioChannelSet::disabled());
            layoutSet = plugin->setBusesLayout(layout);
        }
    }
    plugin->setNonRealtime(true);
    if (!layoutSet) {
        plugin->setPlayConfigDetails(plugin->getTotalNumInputChannels(), plugin->getTotalNumOutputChannels(), rate, o.block);
    }
    plugin->prepareToPlay(rate, o.block);
    const int latency = std::max(0, plugin->getLatencySamples());
    std::printf("render: format=%s sr=%.0f block=%d buses=%d->%d frames=%zu midi_events=%zu latency=%d (%.2f ms)\n",
                o.format.toRawUTF8(), rate, o.block, plugin->getTotalNumInputChannels(),
                plugin->getTotalNumOutputChannels(), mono.size(), events->size(), latency, 1000.0 * latency / rate);

    const auto audio = render(*plugin, mono, o.block, *events, latency);
    plugin->releaseResources();
    if (!writeWav(o.out, audio, rate, o.bits)) {
        std::fprintf(stderr, "error: cannot write %s\n", o.out.getFullPathName().toRawUTF8());
        return 1;
    }
    return reportStats(audio, o.out);
}

}  // namespace

int main(int argc, char** argv) {
    HostOptions o;
    if (!parseArgs(argc, argv, o) || (o.format == "vst3" && o.plugin.isEmpty())) {
        printUsage();
        return 1;
    }
    juce::ScopedJuceInitialiser_GUI juceInit;
    return run(o);
}
