// ROBOVOX-64 CLI: offline render of a voice WAV through the DSP engine.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <optional>
#include <random>
#include <sstream>
#include <string>
#include <vector>

#include "../dsp/RobovoxEngine.h"
#include "../dsp/RobovoxPresets.h"
#include "WavFile.h"

#ifndef ROBOVOX_VERSION_STRING
#define ROBOVOX_VERSION_STRING "1.0.0"
#endif

namespace {

enum class ParseResult {
    Ok,
    Help,
    Version,
    ListPresets,
    ListPresetsJson,
    Error
};

struct ScheduledNote {
    std::size_t sample = 0;
    int note = 60;
    bool on = true;
};

struct CliOptions {
    std::string in, out;
    robovox::RobovoxParams params;
    robovox::VoiceEngineId voiceEngine = robovox::VoiceEngineId::LegacyAuto;
    robovox::ScaleConfig scaleCfg{};
    robovox::AutoChordConfig chordCfg{};
    robovox::DualEngineConfig dualCfg{};
    std::array<float, 16> residualEq16{};
    float retuneSpeedMs = -1.0f;
    bool formantPreserve = false;
    float loudnessTrimDb = 0.0f;
    std::string presetName;
    std::vector<int> notes;
    std::string noteSeq;
    int blockSize = 512;
    int outBits = 16;
    bool randomBlocks = false;
    unsigned seed = 1234;
    std::optional<float> normalizeDb;
    float tailSeconds = 0.25f;
};

struct Stats {
    float peakDb = -200.0f;
    float rmsDb = -200.0f;
    std::size_t nonFinite = 0;
};

void printVersion() {
    std::printf("ROBOVOX-64 v%s — 16-Band Vintage Voice-Input Robot Vocoder Suite\n", ROBOVOX_VERSION_STRING);
    std::puts("Architecture: Pure C++20 Header-Only DSP Core (Andy Simper TPT-SVF & YIN F0)");
    std::puts("Copyright (c) 2026 WY-RD. Released under the MIT License.");
}

void printPresets() {
    std::puts("ROBOVOX-64 Factory Presets Catalog:");
    std::puts("-----------------------------------------------------------------------------------------");
    std::printf(" %-4s  %-16s  %-8s  %-6s  %-8s  %-6s  %-6s  %s\n",
                "#", "KEY / ID", "CHAR", "ROBOT", "FORMANT", "CRUSH", "CHORUS", "OFFICIAL PRESET NAME");
    std::puts("-----------------------------------------------------------------------------------------");
    for (std::size_t i = 0; i < robovox::kPresets.size(); ++i) {
        const auto& p = robovox::kPresets[i];
        const char* charStr = (p.params.character == robovox::Character::Retro) ? "RETRO" : "MODERN";
        std::printf(" [%2zu]  %-16s  %-8s  %-6.2f  %+5.1f st  %-6.2f  %-6.2f  %s\n",
                    i, p.id, charStr,
                    static_cast<double>(p.params.robot),
                    static_cast<double>(p.params.formant),
                    static_cast<double>(p.params.crush),
                    static_cast<double>(p.params.chorus),
                    p.name);
    }
    std::puts("-----------------------------------------------------------------------------------------");
    std::puts("Tip: Use '--preset <id|#>' (e.g. '--preset love_digital' or '--preset 11') to apply.");
}

const char* carrierModelName(robovox::CarrierModel m) {
    switch (m) {
        case robovox::CarrierModel::Osc3x:       return "Osc3x";
        case robovox::CarrierModel::SpeechLsi:   return "SpeechLsi";
        case robovox::CarrierModel::MoogTalk:    return "MoogTalk";
        case robovox::CarrierModel::Dx100Fm:     return "Dx100Fm";
        case robovox::CarrierModel::KorgFormant:    return "KorgFormant";
        case robovox::CarrierModel::DigitechTalker: return "DigitechTalker";
        case robovox::CarrierModel::EuroVocalist:   return "EuroVocalist";
        case robovox::CarrierModel::Auto:
        default:                                 return "Auto";
    }
}

void printPresetsJson() {
    std::puts("[");
    for (std::size_t i = 0; i < robovox::kPresets.size(); ++i) {
        const auto& p = robovox::kPresets[i];
        const char* charStr = (p.params.character == robovox::Character::Retro) ? "retro" : "modern";
        const char* modeStr = (p.params.mode == robovox::Mode::Manual) ? "manual" : "auto";
        const char* carStr = carrierModelName(p.params.carrier);
        std::printf(
            "  {\"index\": %zu, \"id\": \"%s\", \"name\": \"%s\", \"shortName\": \"%s\", "
            "\"mode\": \"%s\", \"character\": \"%s\", \"carrierModel\": \"%s\", "
            "\"robot\": %.2f, \"resonance\": %.2f, "
            "\"datarate\": %.1f, \"formant\": %.2f, \"consonant\": %.2f, \"crush\": %.2f, "
            "\"chorus\": %.2f, \"mix\": %.2f, \"output\": %.2f}%s\n",
            i, p.id, p.name, p.shortName, modeStr, charStr, carStr,
            static_cast<double>(p.params.robot),
            static_cast<double>(p.params.resonance),
            static_cast<double>(p.params.datarate),
            static_cast<double>(p.params.formant),
            static_cast<double>(p.params.consonant),
            static_cast<double>(p.params.crush),
            static_cast<double>(p.params.chorus),
            static_cast<double>(p.params.mix),
            static_cast<double>(p.params.output),
            (i + 1 < robovox::kPresets.size()) ? "," : "");
    }
    std::puts("]");
}

void printUsage() {
    printVersion();
    std::puts("\nUsage:");
    std::puts("  robovox_cli --in <input.wav> --out <output.wav> [options]");
    std::puts("\nInformation:");
    std::puts("  -h, --help                 Show this help manual and exit");
    std::puts("  -v, --version              Display engine version and exit");
    std::puts("  --presets, --list-presets  List all 16 factory presets with parameter summaries");
    std::puts("  --presets-json             Output all 16 factory presets as machine-readable JSON");
    std::puts("\nCore Processing Options:");
    std::puts("  --preset <id|#>            Apply factory preset (default, cyber_primate, funk_floor, thunder_cry, euro_blue...)");
    std::puts("  --mode <auto|manual>       Pitch tracking mode (default: auto)");
    std::puts("  --character <modern|retro> Modern clean vs 1980s vintage lo-fi character");
    std::puts("  --carrier <auto|3xosc|lsi|talkbox|fm|res3|talker|vocalist> Force carrier engine (default: auto)");
    std::puts("  --engine <legacy|euro_direct|glitch|droid|kerotune97> Select Carrier-Optional engine");
    std::puts("  --retro                    Shortcut for '--character retro'");
    std::puts("\nManual / Pitch Control Options:");
    std::puts("  --chord <Fm|Cm|C|notes=..> Chord triad or explicit MIDI notes for manual carrier");
    std::puts("  --note-seq <seq>           Timed MIDI note sequence: 'start_s:note:dur_s,...'");
    std::puts("  --robot <0..1>             Robot pitch quantization (0=follow, 0.5=semitone, 1.0=monotone)");
    std::puts("  --resonance <3..18>        Synthesis filter bank Q resonance (default: 10)");
    std::puts("  --datarate <10..200>       Envelope S&H sample rate in Hz (default: 40, >=195 smooth)");
    std::puts("  --formant <-12..12>        Formant shift in semitones (default: 0)");
    std::puts("  --consonant <0..1>         High-frequency consonant/fricative blend (default: 0.25)");
    std::puts("\nColor & Output Options:");
    std::puts("  --crush <0..1>             12-bit DAC bit depth reduction (default: 0.5)");
    std::puts("  --chorus <0..1>            BBD stereo chorus depth (default: 0.3, 0.0=bone-dry mono)");
    std::puts("  --mix <0..1>               Dry/Wet mix (default: 1.0)");
    std::puts("  --output <dB>              Output trim gain in dB (default: 0.0)");
    std::puts("  --bits <16|24|32>          Output WAV bit depth (16=PCM16, 24=PCM24, 32=Float32; default: 16)");
    std::puts("  --normalize-input <dBFS>   Peak normalize input audio before processing");
    std::puts("  --block <N>                Audio buffer block size in samples (default: 512)");
    std::puts("  --random-blocks [seed]     Stress test with randomized block sizes (1..1024)");
    std::puts("  --tail <seconds>           Zero-padded release tail duration (default: 0.25)");
    std::puts("\nExamples:");
    std::puts("  robovox_cli --in voice.wav --out love_digital.wav --preset love_digital");
    std::puts("  robovox_cli --in voice.wav --out cyber_primate.wav --preset cyber_primate --normalize-input -12");
    std::puts("  robovox_cli --in voice.wav --out robot_c3.wav --mode auto --robot 1.0");
    std::puts("  robovox_cli --in voice.wav --out chord_fm.wav --mode manual --chord Fm");
}

int pitchClass(const std::string& name) {
    static const char* names[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    static const char* flats[] = {"C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B"};
    for (int i = 0; i < 12; ++i) {
        if (name == names[i] || name == flats[i]) return i;
    }
    return -1;
}

// "Fm" -> F3 minor triad (C3 = 48), "notes=48,55,60" -> explicit list.
std::vector<int> parseChord(const std::string& spec) {
    std::vector<int> notes;
    if (spec.rfind("notes=", 0) == 0) {
        std::stringstream ss(spec.substr(6));
        std::string item;
        while (std::getline(ss, item, ',')) notes.push_back(std::atoi(item.c_str()));
        return notes;
    }
    const bool minor = !spec.empty() && spec.back() == 'm';
    const int pc = pitchClass(minor ? spec.substr(0, spec.size() - 1) : spec);
    if (pc < 0) return notes;
    const int root = 48 + pc;
    return {root, root + (minor ? 3 : 4), root + 7};
}

std::vector<ScheduledNote> parseNoteSeq(const std::string& seq, int sampleRate) {
    std::vector<ScheduledNote> events;
    if (seq.empty()) return events;
    std::stringstream ss(seq);
    std::string item;
    while (std::getline(ss, item, ',')) {
        std::stringstream is(item);
        std::string sStart, sNote, sDur;
        if (!std::getline(is, sStart, ':') || !std::getline(is, sNote, ':') || !std::getline(is, sDur, ':')) continue;
        const double start = std::atof(sStart.c_str());
        const int note = std::atoi(sNote.c_str());
        const double dur = std::atof(sDur.c_str());
        const auto s0 = static_cast<std::size_t>(std::max(0.0, std::round(start * sampleRate)));
        const auto s1 = static_cast<std::size_t>(std::max(0.0, std::round((start + dur) * sampleRate)));
        events.push_back({s0, note, true});
        events.push_back({s1, note, false});
    }
    std::stable_sort(events.begin(), events.end(), [](const ScheduledNote& a, const ScheduledNote& b) {
        return a.sample != b.sample ? a.sample < b.sample : (!a.on && b.on);
    });
    return events;
}

ParseResult parseArgs(int argc, char** argv, CliOptions& o) {
    if (argc <= 1) return ParseResult::Help;

    auto& p = o.params;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "-h" || a == "--help") return ParseResult::Help;
        if (a == "-v" || a == "--version") return ParseResult::Version;
        if (a == "--presets" || a == "--list-presets") return ParseResult::ListPresets;
        if (a == "--presets-json") return ParseResult::ListPresetsJson;

        const bool hasValue = i + 1 < argc;
        const auto num = [&]() { return static_cast<float>(std::atof(argv[++i])); };

        if (a == "--random-blocks") {
            o.randomBlocks = true;
            if (hasValue && argv[i + 1][0] != '-') o.seed = static_cast<unsigned>(std::atoi(argv[++i]));
            continue;
        }
        if (a == "--retro") {
            p.character = robovox::Character::Retro;
            continue;
        }

        if (!hasValue) return ParseResult::Error;
        if (a == "--in") o.in = argv[++i];
        else if (a == "--out") o.out = argv[++i];
        else if (a == "--preset") {
            const std::string q = argv[++i];
            const int idx = robovox::findPresetIndex(q);
            if (idx < 0) {
                std::fprintf(stderr, "error: unknown preset '%s'\n", q.c_str());
                return ParseResult::Error;
            }
            const auto& preset = robovox::kPresets[static_cast<std::size_t>(idx)];
            p = preset.params;
            o.presetName = preset.name;
        }
        else if (a == "--mode") p.mode = std::string(argv[++i]) == "manual" ? robovox::Mode::Manual : robovox::Mode::Auto;
        else if (a == "--character") {
            std::string c = argv[++i];
            p.character = (c == "retro" || c == "vintage") ? robovox::Character::Retro : robovox::Character::Modern;
        }
        else if (a == "--carrier") {
            const std::string m = argv[++i];
            if (m == "auto") p.carrier = robovox::CarrierModel::Auto;
            else if (m == "3xosc" || m == "osc3x" || m == "saw") p.carrier = robovox::CarrierModel::Osc3x;
            else if (m == "lsi" || m == "chip" || m == "speech") p.carrier = robovox::CarrierModel::SpeechLsi;
            else if (m == "moog" || m == "talkbox" || m == "moog_talk" || m == "analog_tb" || m == "vco_tb") {
                p.carrier = robovox::CarrierModel::MoogTalk;
            }
            else if (m == "fm" || m == "dx100" || m == "dx100_fm" || m == "4op" || m == "4op_fm") {
                p.carrier = robovox::CarrierModel::Dx100Fm;
            }
            else if (m == "korg" || m == "ps3100" || m == "korg_formant" || m == "korgformant" || m == "rydeen" ||
                     m == "res3" || m == "resonator") {
                p.carrier = robovox::CarrierModel::KorgFormant;
            }
            else if (m == "talker" || m == "digitech" || m == "digitech_talker" || m == "lpc24" || m == "lpc" ||
                     m == "nuvo" || m == "hbfs") {
                p.carrier = robovox::CarrierModel::DigitechTalker;
            }
            else if (m == "vocalist" || m == "euro_vocalist" || m == "eurovocalist" || m == "blue" || m == "eiffel" || m == "eiffel65" || m == "psola") {
                p.carrier = robovox::CarrierModel::EuroVocalist;
            }
            else {
                std::fprintf(stderr, "error: unknown carrier model '%s' (expected auto|3xosc|lsi|talkbox|fm|res3|talker|vocalist)\n", m.c_str());
                return ParseResult::Error;
            }
        }
        else if (a == "--engine") {
            const std::string eng = argv[++i];
            if (eng == "legacy") o.voiceEngine = robovox::VoiceEngineId::LegacyAuto;
            else if (eng == "euro_direct" || eng == "euro") o.voiceEngine = robovox::VoiceEngineId::EuroVocalistDirect;
            else if (eng == "glitch" || eng == "sampling_glitch") o.voiceEngine = robovox::VoiceEngineId::SamplingGlitch;
            else if (eng == "droid" || eng == "metallic_droid") o.voiceEngine = robovox::VoiceEngineId::MetallicDroid;
            else if (eng == "kerotune97" || eng == "kerotune" || eng == "kero" || eng == "autotune" || eng == "at97") {
                o.voiceEngine = robovox::VoiceEngineId::KeroTune97;
            }
            else {
                std::fprintf(stderr, "error: unknown engine '%s' (expected legacy|euro_direct|glitch|droid|kerotune97)\n", eng.c_str());
                return ParseResult::Error;
            }
        }
        else if (a == "--chord") o.notes = parseChord(argv[++i]);
        else if (a == "--note-seq") o.noteSeq = argv[++i];
        else if (a == "--robot") p.robot = num();
        else if (a == "--resonance") p.resonance = num();
        else if (a == "--datarate") p.datarate = num();
        else if (a == "--formant") p.formant = num();
        else if (a == "--consonant") p.consonant = num();
        else if (a == "--crush") p.crush = num();
        else if (a == "--chorus") p.chorus = num();
        else if (a == "--mix") p.mix = num();
        else if (a == "--output") p.output = num();
        else if (a == "--bits") {
            o.outBits = std::atoi(argv[++i]);
            if (o.outBits != 16 && o.outBits != 24 && o.outBits != 32) {
                std::fprintf(stderr, "error: --bits must be 16, 24, or 32\n");
                return ParseResult::Error;
            }
        }
        else if (a == "--normalize-input") o.normalizeDb = num();
        else if (a == "--block") o.blockSize = std::max(1, std::atoi(argv[++i]));
        else if (a == "--tail") o.tailSeconds = std::max(0.0f, num());
        else if (a == "--scale") {
            const std::string s = argv[++i];
            if (s == "auto") o.scaleCfg.scale = robovox::ScaleId::AutoLegacy;
            else if (s == "chromatic") o.scaleCfg.scale = robovox::ScaleId::Chromatic;
            else if (s == "major") o.scaleCfg.scale = robovox::ScaleId::Major;
            else if (s == "minor" || s == "natural_minor") o.scaleCfg.scale = robovox::ScaleId::NaturalMinor;
            else if (s == "pentatonic" || s == "minor_pentatonic") o.scaleCfg.scale = robovox::ScaleId::MinorPentatonic;
            else if (s == "monotone" || s == "fixed_monotone") o.scaleCfg.scale = robovox::ScaleId::FixedMonotone;
            else if (s == "harmonic_minor") o.scaleCfg.scale = robovox::ScaleId::HarmonicMinor;
            else if (s == "custom") o.scaleCfg.scale = robovox::ScaleId::CustomMask;
            else return ParseResult::Error;
        }
        else if (a == "--root") {
            const std::string r = argv[++i];
            const int pc = pitchClass(r);
            o.scaleCfg.rootPc = pc >= 0 ? pc : robovox::ScaleQuantizer::normalizePc(std::atoi(r.c_str()));
        }
        else if (a == "--scale-mask") {
            o.scaleCfg.customMask12 = static_cast<std::uint16_t>(std::strtoul(argv[++i], nullptr, 0) & 0x0FFFu);
            if (o.scaleCfg.scale == robovox::ScaleId::AutoLegacy) o.scaleCfg.scale = robovox::ScaleId::CustomMask;
        }
        else if (a == "--target-midi") o.scaleCfg.targetMedianMidi = num();
        else if (a == "--octave-gravity") o.scaleCfg.octaveGravity = std::clamp(num(), 0.0f, 1.0f);
        else if (a == "--auto-chord") {
            const std::string cm = argv[++i];
            if (cm == "off") o.chordCfg.mode = robovox::AutoChordMode::Off;
            else if (cm == "5th" || cm == "power5th") o.chordCfg.mode = robovox::AutoChordMode::Power5th;
            else if (cm == "triad" || cm == "diatonic_triad") o.chordCfg.mode = robovox::AutoChordMode::DiatonicTriad;
            else if (cm == "7th" || cm == "lush7th") o.chordCfg.mode = robovox::AutoChordMode::Lush7th;
            else return ParseResult::Error;
        }
        else if (a == "--retune-ms") o.retuneSpeedMs = num();
        else if (a == "--preserve-formant") o.formantPreserve = (std::atoi(argv[++i]) != 0);
        else if (a == "--dual-carrier") {
            const std::string dc = argv[++i];
            o.dualCfg.enabled = (dc != "off" && dc != "none");
            if (dc == "3xosc") o.dualCfg.secondaryCarrier = robovox::CarrierModel::Osc3x;
            else if (dc == "lsi") o.dualCfg.secondaryCarrier = robovox::CarrierModel::SpeechLsi;
            else if (dc == "moog" || dc == "talkbox" || dc == "analog_tb") o.dualCfg.secondaryCarrier = robovox::CarrierModel::MoogTalk;
            else if (dc == "fm" || dc == "4op") o.dualCfg.secondaryCarrier = robovox::CarrierModel::Dx100Fm;
            else if (dc == "korg" || dc == "res3" || dc == "resonator") o.dualCfg.secondaryCarrier = robovox::CarrierModel::KorgFormant;
            else if (dc == "talker" || dc == "lpc" || dc == "lpc24") o.dualCfg.secondaryCarrier = robovox::CarrierModel::DigitechTalker;
            else if (dc == "vocalist") o.dualCfg.secondaryCarrier = robovox::CarrierModel::EuroVocalist;
        }
        else if (a == "--dual-blend") o.dualCfg.blend = std::clamp(num(), 0.0f, 1.0f);
        else if (a == "--loudness-trim") o.loudnessTrimDb = std::clamp(num(), -18.0f, 18.0f);
        else if (a == "--residual-eq") {
            std::stringstream ss(argv[++i]);
            std::string item;
            for (int b = 0; b < 16 && std::getline(ss, item, ','); ++b) {
                o.residualEq16[static_cast<std::size_t>(b)] = static_cast<float>(std::atof(item.c_str()));
            }
        }
        else return ParseResult::Error;
    }
    return (!o.in.empty() && !o.out.empty()) ? ParseResult::Ok : ParseResult::Error;
}

std::vector<float> toMono(const robovox::wav::WavData& w) {
    std::vector<float> mono(w.frames());
    const auto ch = static_cast<std::size_t>(w.channels);
    for (std::size_t f = 0; f < mono.size(); ++f) {
        float sum = 0.0f;
        for (std::size_t c = 0; c < ch; ++c) sum += w.samples[f * ch + c];
        mono[f] = sum / static_cast<float>(ch);
    }
    return mono;
}

float peakOf(const std::vector<float>& x) {
    float peak = 0.0f;
    for (float s : x) peak = std::max(peak, std::fabs(s));
    return peak;
}

void normalize(std::vector<float>& x, float targetDb) {
    const float peak = peakOf(x);
    if (peak <= 0.0f) return;
    const float gain = std::pow(10.0f, targetDb / 20.0f) / peak;
    for (float& s : x) s *= gain;
}

// Compensates the engine latency like a DAW: renders L extra samples and drops the first L.
std::vector<float> render(const CliOptions& o, const std::vector<float>& mono, int sampleRate) {
    auto engine = std::make_unique<robovox::RobovoxEngine>();
    engine->prepare(sampleRate, 1024);
    engine->setVoiceEngine(o.voiceEngine);
    engine->setParams(o.params);
    engine->setScaleOverride(o.scaleCfg);
    engine->setAutoChordConfig(o.chordCfg);
    engine->setDualEngineConfig(o.dualCfg);
    engine->setHardTuneOptions(o.retuneSpeedMs, o.formantPreserve);
    engine->setResidualEq16(o.residualEq16);
    engine->setLoudnessTrimDb(o.loudnessTrimDb);
    for (int n : o.notes) engine->noteOn(n, 1.0f);
    const auto seqEvents = parseNoteSeq(o.noteSeq, sampleRate);

    const auto latency = static_cast<std::size_t>(engine->getLatencySamples());
    std::vector<float> padded(mono);
    padded.resize(mono.size() + latency, 0.0f);
    const std::size_t total = padded.size();
    std::vector<float> left(total), right(total), out(mono.size() * 2);
    std::mt19937 rng(o.seed);
    std::uniform_int_distribution<int> dist(1, 1024);
    std::size_t pos = 0;
    std::size_t evIdx = 0;
    while (pos < total) {
        while (evIdx < seqEvents.size() && seqEvents[evIdx].sample <= pos) {
            if (seqEvents[evIdx].on) engine->noteOn(seqEvents[evIdx].note, 1.0f);
            else engine->noteOff(seqEvents[evIdx].note);
            ++evIdx;
        }
        std::size_t want = static_cast<std::size_t>(o.randomBlocks ? dist(rng) : o.blockSize);
        if (evIdx < seqEvents.size() && seqEvents[evIdx].sample > pos) {
            want = std::min(want, seqEvents[evIdx].sample - pos);
        }
        const int n = static_cast<int>(std::min<std::size_t>(want, total - pos));
        engine->process(padded.data() + pos, left.data() + pos, right.data() + pos, n);
        pos += static_cast<std::size_t>(n);
    }
    for (std::size_t i = 0; i < mono.size(); ++i) {
        out[2 * i] = left[i + latency];
        out[2 * i + 1] = right[i + latency];
    }
    return out;
}

Stats measure(const std::vector<float>& x) {
    Stats s;
    double sumSq = 0.0;
    float peak = 0.0f;
    for (float v : x) {
        if (!std::isfinite(v)) {
            ++s.nonFinite;
            continue;
        }
        peak = std::max(peak, std::fabs(v));
        sumSq += static_cast<double>(v) * v;
    }
    const double meanSq = x.empty() ? 0.0 : sumSq / static_cast<double>(x.size());
    s.peakDb = 20.0f * std::log10(std::max(peak, 1.0e-10f));
    s.rmsDb = static_cast<float>(10.0 * std::log10(std::max(meanSq, 1.0e-20)));
    return s;
}

}  // namespace

int main(int argc, char** argv) {
    CliOptions o;
    const ParseResult res = parseArgs(argc, argv, o);
    if (res == ParseResult::Help) {
        printUsage();
        return 0;
    }
    if (res == ParseResult::Version) {
        printVersion();
        return 0;
    }
    if (res == ParseResult::ListPresets) {
        printPresets();
        return 0;
    }
    if (res == ParseResult::ListPresetsJson) {
        printPresetsJson();
        return 0;
    }
    if (res == ParseResult::Error) {
        printUsage();
        return 1;
    }

    if (o.params.mode == robovox::Mode::Manual && o.notes.empty() && o.noteSeq.empty()) o.notes = parseChord("Fm");

    robovox::wav::WavData in;
    std::string error;
    if (!robovox::wav::read(o.in, in, error)) {
        std::fprintf(stderr, "error: %s\n", error.c_str());
        return 1;
    }
    std::vector<float> mono = toMono(in);
    const float inputPeakDb = 20.0f * std::log10(std::max(peakOf(mono), 1.0e-10f));
    if (o.normalizeDb) normalize(mono, *o.normalizeDb);
    mono.resize(mono.size() + static_cast<std::size_t>(o.tailSeconds * static_cast<float>(in.sampleRate)), 0.0f);

    const std::vector<float> out = render(o, mono, in.sampleRate);
    const Stats st = measure(out);
    const bool writeOk = (o.outBits == 32)   ? robovox::wav::writeFloat32(o.out, in.sampleRate, 2, out, error)
                         : (o.outBits == 24) ? robovox::wav::write24(o.out, in.sampleRate, 2, out, error)
                                             : robovox::wav::write16(o.out, in.sampleRate, 2, out, error);
    if (!writeOk) {
        std::fprintf(stderr, "error: %s\n", error.c_str());
        return 1;
    }
    std::printf("ROBOVOX-64 | mode=%s sr=%d frames=%zu blocks=%s in_peak=%.2f dBFS%s\n",
                o.params.mode == robovox::Mode::Manual ? "manual" : "auto", in.sampleRate, out.size() / 2,
                o.randomBlocks ? "random" : std::to_string(o.blockSize).c_str(), static_cast<double>(inputPeakDb),
                o.normalizeDb ? " (normalized)" : "");
    std::printf("Peak: %.2f dBFS  RMS: %.2f dBFS  NaN/Inf: %zu  -> %s\n", static_cast<double>(st.peakDb),
                static_cast<double>(st.rmsDb), st.nonFinite, o.out.c_str());
    return st.nonFinite == 0 ? 0 : 2;
}
