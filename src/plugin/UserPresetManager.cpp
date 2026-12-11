#include "UserPresetManager.h"

#include <algorithm>
#include <cstdlib>

namespace robovox {

namespace {

juce::File& directoryOverrideStorage() {
    static juce::File dir;
    return dir;
}

float readFloatProp(const juce::DynamicObject& obj, const char* key, float fallback) noexcept {
    if (!obj.hasProperty(key)) return fallback;
    return static_cast<float>(static_cast<double>(obj.getProperty(key)));
}

int readIntProp(const juce::DynamicObject& obj, const char* key, int fallback) noexcept {
    if (!obj.hasProperty(key)) return fallback;
    return static_cast<int>(obj.getProperty(key));
}

bool parseVariant(const juce::var& v, UserPresetVariant& out, juce::String& errorOut) {
    auto* obj = v.getDynamicObject();
    if (obj == nullptr) {
        errorOut = "Variant entry must be a JSON object";
        return false;
    }
    out.label = obj->getProperty("label").toString().trim();
    if (out.label.isEmpty()) out.label = "CLOSEST";
    const auto engineStr = obj->getProperty("engine_id").toString();
    out.engine = UserPresetManager::parseCarrierModel(engineStr);
    out.voiceEngine = UserPresetManager::parseVoiceEngineId(engineStr);
    out.scale = UserPresetManager::parseScaleId(obj->getProperty("scale_id").toString());
    out.rootPc = ScaleQuantizer::normalizePc(readIntProp(*obj, "root_pc", 0));
    out.scaleMask12 = static_cast<std::uint16_t>(std::clamp(readIntProp(*obj, "scale_mask_12", 0), 0, 4095));
    out.targetMedianMidi = std::clamp(readFloatProp(*obj, "target_median_midi", 0.0f), 0.0f, 127.0f);
    out.octaveGravity = std::clamp(readFloatProp(*obj, "octave_gravity", 0.0f), 0.0f, 1.0f);
    out.retuneSpeedMs = obj->hasProperty("retune_speed_ms") ? std::clamp(readFloatProp(*obj, "retune_speed_ms", -1.0f), -1.0f, 80.0f) : -1.0f;
    out.formantPreserve = obj->hasProperty("formant_preserve") && static_cast<bool>(obj->getProperty("formant_preserve"));
    out.autoChordMode = UserPresetManager::parseAutoChordMode(obj->getProperty("auto_chord_mode").toString());
    if (auto* ci = obj->getProperty("chord_intervals").getArray()) {
        out.chordIntervalCount = std::clamp(ci->size(), 1, 4);
        for (int k = 0; k < out.chordIntervalCount; ++k) {
            out.chordIntervals[static_cast<std::size_t>(k)] = std::clamp(static_cast<int>((*ci)[k]), -24, 24);
        }
    }
    if (auto* de = obj->getProperty("dual_engine").getDynamicObject()) {
        out.dualEngine.enabled = static_cast<bool>(de->getProperty("enabled"));
        const auto secName = de->getProperty("secondary_engine_id").toString();
        out.dualEngine.secondaryEngine = UserPresetManager::parseVoiceEngineId(secName);
        out.dualEngine.secondaryCarrier = UserPresetManager::parseCarrierModel(secName);
        out.dualEngine.blend = std::clamp(readFloatProp(*de, "blend", 0.0f), 0.0f, 1.0f);
    }
    if (auto* eq = obj->getProperty("residual_eq_16_db").getArray()) {
        const int n = std::min(16, eq->size());
        for (int k = 0; k < n; ++k) {
            out.residualEq16Db[static_cast<std::size_t>(k)] =
                std::clamp(static_cast<float>(static_cast<double>((*eq)[k])), -4.5f, 4.5f);
        }
    }
    if (auto* tb = obj->getProperty("target_band_env_16_db").getArray()) {
        const int n = std::min(16, tb->size());
        out.hasTargetBandEnv = (n == 16);
        for (int k = 0; k < n; ++k) {
            out.targetBandEnv16Db[static_cast<std::size_t>(k)] =
                std::clamp(static_cast<float>(static_cast<double>((*tb)[k])), -90.0f, 12.0f);
        }
    }
    out.matchScorePct = std::clamp(readFloatProp(*obj, "match_score_pct", 0.0f), 0.0f, 100.0f);
    out.loudnessTrimDb = std::clamp(readFloatProp(*obj, "loudness_trim_db", 0.0f), -18.0f, 18.0f);

    auto* pObj = obj->getProperty("params").getDynamicObject();
    if (pObj == nullptr) {
        errorOut = "Variant is missing required 'params' object";
        return false;
    }

    RobovoxParams p;
    p.mode = readIntProp(*pObj, "mode", 0) != 0 ? Mode::Manual : Mode::Auto;
    p.character = readIntProp(*pObj, "character", 0) != 0 ? Character::Retro : Character::Modern;
    const int carrierInt = std::clamp(readIntProp(*pObj, "carrier", static_cast<int>(out.engine)), 0, 7);
    p.carrier = static_cast<CarrierModel>(carrierInt);
    p.robot = std::clamp(readFloatProp(*pObj, "robot", 0.8f), 0.0f, 1.0f);
    p.resonance = std::clamp(readFloatProp(*pObj, "resonance", 10.0f), 3.0f, 18.0f);
    p.datarate = std::clamp(readFloatProp(*pObj, "datarate", 40.0f), 10.0f, 200.0f);
    p.formant = std::clamp(readFloatProp(*pObj, "formant", 0.0f), -12.0f, 12.0f);
    p.consonant = std::clamp(readFloatProp(*pObj, "consonant", 0.25f), 0.0f, 1.0f);
    p.crush = std::clamp(readFloatProp(*pObj, "crush", 0.5f), 0.0f, 1.0f);
    p.chorus = std::clamp(readFloatProp(*pObj, "chorus", 0.3f), 0.0f, 1.0f);
    p.mix = std::clamp(readFloatProp(*pObj, "mix", 1.0f), 0.0f, 1.0f);
    p.output = std::clamp(readFloatProp(*pObj, "output", 0.0f), -24.0f, 12.0f);
    out.params = p;

    if (auto* rat = obj->getProperty("rationale").getDynamicObject()) {
        out.rationaleSummary = rat->getProperty("summary").toString();
        if (auto* flags = rat->getProperty("gap_flags").getArray()) {
            for (const auto& f : *flags) out.gapFlags.add(f.toString());
        }
    }
    return true;
}

}  // namespace

void UserPresetManager::setDirectoryOverride(const juce::File& dir) {
    directoryOverrideStorage() = dir;
}

juce::File UserPresetManager::userPresetsDirectory() {
    if (directoryOverrideStorage() != juce::File()) return directoryOverrideStorage();
    if (const char* envDir = std::getenv("ROBOVOX_USER_PRESETS_DIR"); envDir != nullptr && envDir[0] != '\0') {
        return juce::File(juce::String::fromUTF8(envDir));
    }
#if JUCE_MAC
    return juce::File::getSpecialLocation(juce::File::userHomeDirectory)
        .getChildFile("Library/Audio/Presets/ROBOVOX-64/User");
#elif JUCE_WINDOWS
    return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
        .getChildFile("Jarvis Lab/ROBOVOX-64/Presets/User");
#else
    return juce::File::getSpecialLocation(juce::File::userHomeDirectory)
        .getChildFile(".local/share/ROBOVOX-64/User");
#endif
}

ScaleId UserPresetManager::parseScaleId(const juce::String& name) noexcept {
    const auto u = name.trim().toUpperCase();
    if (u == "CHROMATIC") return ScaleId::Chromatic;
    if (u == "MAJOR") return ScaleId::Major;
    if (u == "NATURALMINOR" || u == "NATURAL_MINOR" || u == "MINOR") return ScaleId::NaturalMinor;
    if (u == "MINORPENTATONIC" || u == "MINOR_PENTATONIC" || u == "PENTATONIC") return ScaleId::MinorPentatonic;
    if (u == "FIXEDMONOTONE" || u == "FIXED_MONOTONE" || u == "MONOTONE") return ScaleId::FixedMonotone;
    if (u == "HARMONICMINOR" || u == "HARMONIC_MINOR" || u == "HARM") return ScaleId::HarmonicMinor;
    if (u == "CUSTOMMASK" || u == "CUSTOM_MASK" || u == "CUSTOM") return ScaleId::CustomMask;
    return ScaleId::AutoLegacy;
}

juce::String UserPresetManager::scaleIdToString(ScaleId scale) {
    switch (scale) {
        case ScaleId::AutoLegacy: return "AutoLegacy";
        case ScaleId::Chromatic: return "Chromatic";
        case ScaleId::Major: return "Major";
        case ScaleId::NaturalMinor: return "NaturalMinor";
        case ScaleId::MinorPentatonic: return "MinorPentatonic";
        case ScaleId::FixedMonotone: return "FixedMonotone";
        case ScaleId::HarmonicMinor: return "HarmonicMinor";
        case ScaleId::CustomMask: return "CustomMask";
    }
    return "AutoLegacy";
}

AutoChordMode UserPresetManager::parseAutoChordMode(const juce::String& name) noexcept {
    const auto u = name.trim().toUpperCase();
    if (u == "POWER5TH" || u == "5TH") return AutoChordMode::Power5th;
    if (u == "DIATONICTRIAD" || u == "TRIAD") return AutoChordMode::DiatonicTriad;
    if (u == "LUSH7TH" || u == "7TH") return AutoChordMode::Lush7th;
    if (u == "CUSTOMINTERVALS" || u == "CUSTOM") return AutoChordMode::CustomIntervals;
    return AutoChordMode::Off;
}

juce::String UserPresetManager::autoChordModeToString(AutoChordMode mode) {
    switch (mode) {
        case AutoChordMode::Power5th: return "Power5th";
        case AutoChordMode::DiatonicTriad: return "DiatonicTriad";
        case AutoChordMode::Lush7th: return "Lush7th";
        case AutoChordMode::CustomIntervals: return "CustomIntervals";
        case AutoChordMode::Off:
        default: return "Off";
    }
}

CarrierModel UserPresetManager::parseCarrierModel(const juce::String& name) noexcept {
    const auto u = name.trim().toUpperCase();
    if (u == "OSC3X" || u == "3XOSC") return CarrierModel::Osc3x;
    if (u == "SPEECHLSI" || u == "CHIP" || u == "CHIPLSI") return CarrierModel::SpeechLsi;
    if (u == "MOOGTALK" || u == "MOOG") return CarrierModel::MoogTalk;
    if (u == "DX100FM" || u == "DX100") return CarrierModel::Dx100Fm;
    if (u == "KORGFORMANT" || u == "KORG") return CarrierModel::KorgFormant;
    if (u == "DIGITECHTALKER" || u == "TALKER") return CarrierModel::DigitechTalker;
    if (u == "EUROVOCALIST" || u == "VOCALIST") return CarrierModel::EuroVocalist;
    return CarrierModel::Auto;
}

juce::String UserPresetManager::carrierModelToString(CarrierModel model) {
    switch (model) {
        case CarrierModel::Auto: return "Auto";
        case CarrierModel::Osc3x: return "Osc3x";
        case CarrierModel::SpeechLsi: return "SpeechLsi";
        case CarrierModel::MoogTalk: return "MoogTalk";
        case CarrierModel::Dx100Fm: return "Dx100Fm";
        case CarrierModel::KorgFormant: return "KorgFormant";
        case CarrierModel::DigitechTalker: return "DigitechTalker";
        case CarrierModel::EuroVocalist: return "EuroVocalist";
    }
    return "Auto";
}

VoiceEngineId UserPresetManager::parseVoiceEngineId(const juce::String& name) noexcept {
    const auto u = name.trim().toUpperCase();
    if (u == "EUROVOCALISTDIRECT" || u == "EURODIRECT") return VoiceEngineId::EuroVocalistDirect;
    if (u == "SAMPLINGGLITCH" || u == "GLITCH" || u == "SHRED") return VoiceEngineId::SamplingGlitch;
    if (u == "METALLICDROID" || u == "DROID" || u == "RINGMOD") return VoiceEngineId::MetallicDroid;
    if (u == "KEROTUNE97" || u == "KEROTUNE" || u == "KERO" || u == "AUTOTUNE" || u == "AUTOTUNE97" || u == "AT97") {
        return VoiceEngineId::KeroTune97;
    }
    return VoiceEngineId::LegacyAuto;
}

juce::String UserPresetManager::voiceEngineToString(VoiceEngineId id, CarrierModel fallbackModel) {
    switch (id) {
        case VoiceEngineId::EuroVocalistDirect: return "EuroVocalistDirect";
        case VoiceEngineId::SamplingGlitch: return "SamplingGlitch";
        case VoiceEngineId::MetallicDroid: return "MetallicDroid";
        case VoiceEngineId::KeroTune97: return "KeroTune97";
        case VoiceEngineId::LegacyAuto:
        default: return carrierModelToString(fallbackModel);
    }
}

juce::String UserPresetManager::sanitizeId(const juce::String& raw) {
    juce::String out;
    for (auto ch : raw.toLowerCase()) {
        if ((ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || ch == '_' || ch == '-') {
            out += ch;
        } else if (ch == ' ') {
            out += '_';
        }
    }
    if (out.isEmpty()) out = "user_profile";
    return out.substring(0, 64);
}

bool UserPresetManager::parseProfileFile(const juce::File& file, UserPresetProfile& out, juce::String& errorOut) {
    if (!file.existsAsFile()) {
        errorOut = "Profile file does not exist";
        return false;
    }
    if (!parseProfileJsonText(file.loadFileAsString(), out, errorOut)) return false;
    out.sourceFile = file;
    return true;
}

bool UserPresetManager::parseProfileJsonText(const juce::String& jsonText, UserPresetProfile& out, juce::String& errorOut) {
    const juce::var parsed = juce::JSON::parse(jsonText);
    auto* root = parsed.getDynamicObject();
    if (root == nullptr) {
        errorOut = "Invalid JSON in .rvxprofile.json";
        return false;
    }
    const int ver = readIntProp(*root, "schema_version", 0);
    if (ver != 1 && ver != 2) {
        errorOut = "Unsupported schema_version (expected 1 or 2)";
        return false;
    }

    UserPresetProfile profile;
    profile.schemaVersion = ver;
    profile.id = sanitizeId(root->getProperty("id").toString());
    profile.name = root->getProperty("name").toString().trim();
    if (profile.name.isEmpty()) profile.name = "USER: " + profile.id.toUpperCase();
    profile.shortName = root->getProperty("shortName").toString().trim();
    if (profile.shortName.isEmpty()) profile.shortName = profile.name.substring(0, 16);
    profile.localRefCacheSha256 = root->getProperty("local_ref_cache_sha256").toString().trim();
    if (auto* src = root->getProperty("source_ref").getDynamicObject()) {
        profile.sourceTitle = src->getProperty("title").toString();
        profile.sourceDurationSec = static_cast<double>(src->getProperty("duration_sec"));
        if (src->hasProperty("slice_start_sec")) profile.sliceStartSec = static_cast<double>(src->getProperty("slice_start_sec"));
        if (src->hasProperty("slice_duration_sec")) profile.sliceDurationSec = static_cast<double>(src->getProperty("slice_duration_sec"));
    }

    auto* arr = root->getProperty("variants").getArray();
    if (arr == nullptr || arr->isEmpty()) {
        errorOut = "Profile must contain at least one variant";
        return false;
    }
    const int limit = std::min(4, arr->size());
    profile.variants.reserve(static_cast<std::size_t>(limit));
    for (int i = 0; i < limit; ++i) {
        UserPresetVariant variant;
        if (!parseVariant((*arr)[i], variant, errorOut)) return false;
        profile.variants.push_back(std::move(variant));
    }
    profile.selectedVariant = juce::jlimit(0, static_cast<int>(profile.variants.size()) - 1,
                                           readIntProp(*root, "selected_variant", 0));
    out = std::move(profile);
    return true;
}

juce::String UserPresetManager::serializeProfile(const UserPresetProfile& profile) {
    bool needsV2 = (profile.schemaVersion >= 2) || profile.localRefCacheSha256.isNotEmpty();
    for (const auto& v : profile.variants) {
        if (v.scale == ScaleId::HarmonicMinor || v.scale == ScaleId::CustomMask || v.scaleMask12 != 0 ||
            v.octaveGravity > 0.01f || v.retuneSpeedMs >= 0.0f || v.formantPreserve ||
            v.autoChordMode != AutoChordMode::Off || v.dualEngine.enabled || v.hasTargetBandEnv) {
            needsV2 = true;
            break;
        }
        for (float eq : v.residualEq16Db) {
            if (std::fabs(eq) > 1.0e-4f) {
                needsV2 = true;
                break;
            }
        }
    }

    auto root = std::make_unique<juce::DynamicObject>();
    root->setProperty("schema_version", needsV2 ? 2 : 1);
    root->setProperty("id", sanitizeId(profile.id));
    root->setProperty("name", profile.name);
    root->setProperty("shortName", profile.shortName);
    if (profile.localRefCacheSha256.isNotEmpty()) {
        root->setProperty("local_ref_cache_sha256", profile.localRefCacheSha256);
    }
    {
        auto src = std::make_unique<juce::DynamicObject>();
        src->setProperty("title", profile.sourceTitle);
        src->setProperty("duration_sec", profile.sourceDurationSec);
        if (profile.sliceDurationSec > 0.0) {
            src->setProperty("slice_start_sec", profile.sliceStartSec);
            src->setProperty("slice_duration_sec", profile.sliceDurationSec);
        }
        root->setProperty("source_ref", juce::var(src.release()));
    }
    root->setProperty("selected_variant",
                      juce::jlimit(0, std::max(0, static_cast<int>(profile.variants.size()) - 1), profile.selectedVariant));

    juce::Array<juce::var> vars;
    for (const auto& v : profile.variants) {
        auto vObj = std::make_unique<juce::DynamicObject>();
        vObj->setProperty("label", v.label);
        vObj->setProperty("engine_id", voiceEngineToString(v.voiceEngine, v.engine));
        vObj->setProperty("scale_id", scaleIdToString(v.scale));
        vObj->setProperty("root_pc", ScaleQuantizer::normalizePc(v.rootPc));
        if (needsV2) {
            vObj->setProperty("scale_mask_12", static_cast<int>(v.scaleMask12));
            vObj->setProperty("target_median_midi", static_cast<double>(v.targetMedianMidi));
            vObj->setProperty("octave_gravity", static_cast<double>(v.octaveGravity));
            vObj->setProperty("retune_speed_ms", static_cast<double>(v.retuneSpeedMs));
            vObj->setProperty("formant_preserve", v.formantPreserve);
            vObj->setProperty("auto_chord_mode", autoChordModeToString(v.autoChordMode));
            if (v.autoChordMode == AutoChordMode::CustomIntervals) {
                juce::Array<juce::var> ci;
                for (int k = 0; k < std::clamp(v.chordIntervalCount, 1, 4); ++k) {
                    ci.add(v.chordIntervals[static_cast<std::size_t>(k)]);
                }
                vObj->setProperty("chord_intervals", ci);
            }
            if (v.dualEngine.enabled) {
                auto de = std::make_unique<juce::DynamicObject>();
                de->setProperty("enabled", true);
                de->setProperty("secondary_engine_id", voiceEngineToString(v.dualEngine.secondaryEngine, v.dualEngine.secondaryCarrier));
                de->setProperty("blend", static_cast<double>(v.dualEngine.blend));
                vObj->setProperty("dual_engine", juce::var(de.release()));
            }
            juce::Array<juce::var> eqArr;
            for (float eq : v.residualEq16Db) eqArr.add(static_cast<double>(eq));
            vObj->setProperty("residual_eq_16_db", eqArr);
            if (v.hasTargetBandEnv) {
                juce::Array<juce::var> tbArr;
                for (float tb : v.targetBandEnv16Db) tbArr.add(static_cast<double>(tb));
                vObj->setProperty("target_band_env_16_db", tbArr);
            }
            if (v.matchScorePct > 0.0f) vObj->setProperty("match_score_pct", static_cast<double>(v.matchScorePct));
        }
        vObj->setProperty("loudness_trim_db", static_cast<double>(v.loudnessTrimDb));

        auto pObj = std::make_unique<juce::DynamicObject>();
        pObj->setProperty("mode", v.params.mode == Mode::Manual ? 1 : 0);
        pObj->setProperty("character", v.params.character == Character::Retro ? 1 : 0);
        pObj->setProperty("carrier", static_cast<int>(v.params.carrier));
        pObj->setProperty("robot", static_cast<double>(v.params.robot));
        pObj->setProperty("resonance", static_cast<double>(v.params.resonance));
        pObj->setProperty("datarate", static_cast<double>(v.params.datarate));
        pObj->setProperty("formant", static_cast<double>(v.params.formant));
        pObj->setProperty("consonant", static_cast<double>(v.params.consonant));
        pObj->setProperty("crush", static_cast<double>(v.params.crush));
        pObj->setProperty("chorus", static_cast<double>(v.params.chorus));
        pObj->setProperty("mix", static_cast<double>(v.params.mix));
        pObj->setProperty("output", static_cast<double>(v.params.output));
        vObj->setProperty("params", juce::var(pObj.release()));

        auto rObj = std::make_unique<juce::DynamicObject>();
        rObj->setProperty("summary", v.rationaleSummary);
        juce::Array<juce::var> flags;
        for (const auto& f : v.gapFlags) flags.add(f);
        rObj->setProperty("gap_flags", flags);
        vObj->setProperty("rationale", juce::var(rObj.release()));

        vars.add(juce::var(vObj.release()));
    }
    root->setProperty("variants", vars);
    return juce::JSON::toString(juce::var(root.release()), false);
}

void UserPresetManager::reload() {
    profiles_.clear();
    const auto dir = userPresetsDirectory();
    if (!dir.isDirectory()) return;

    auto files = dir.findChildFiles(juce::File::findFiles, false, "*.rvxprofile.json");
    files.sort();
    for (const auto& f : files) {
        UserPresetProfile prof;
        juce::String err;
        if (parseProfileFile(f, prof, err)) {
            profiles_.push_back(std::move(prof));
        }
    }
}

int UserPresetManager::findById(const juce::String& id) const noexcept {
    for (std::size_t i = 0; i < profiles_.size(); ++i) {
        if (profiles_[i].id.equalsIgnoreCase(id)) return static_cast<int>(i);
    }
    return -1;
}

int UserPresetManager::importFile(const juce::File& file, juce::String& errorOut) {
    UserPresetProfile parsed;
    if (!parseProfileFile(file, parsed, errorOut)) return -1;
    return saveProfile(parsed, errorOut);
}

int UserPresetManager::saveProfile(const UserPresetProfile& profile, juce::String& errorOut) {
    if (profile.variants.empty()) {
        errorOut = "Cannot save profile without variants";
        return -1;
    }
    const auto dir = userPresetsDirectory();
    if (!dir.createDirectory()) {
        errorOut = "Failed to create user presets directory";
        return -1;
    }
    const juce::String safeId = sanitizeId(profile.id);
    const auto dest = dir.getChildFile(safeId + ".rvxprofile.json");
    if (!dest.replaceWithText(serializeProfile(profile))) {
        errorOut = "Failed to write .rvxprofile.json";
        return -1;
    }
    reload();
    return findById(safeId);
}

}  // namespace robovox
