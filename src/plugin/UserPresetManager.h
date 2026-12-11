// ROBOVOX-64 — Message-thread .rvxprofile.json v1 user preset manager (zero real-time allocation).
#pragma once

#include <vector>

#include <juce_core/juce_core.h>

#include "RobovoxEngine.h"

namespace robovox {

struct UserPresetVariant {
    juce::String label{"CLOSEST"};
    CarrierModel engine = CarrierModel::Auto;
    VoiceEngineId voiceEngine = VoiceEngineId::LegacyAuto;
    ScaleId scale = ScaleId::AutoLegacy;
    int rootPc = 0;
    std::uint16_t scaleMask12 = 0;
    float targetMedianMidi = 0.0f;
    float octaveGravity = 0.0f;
    float retuneSpeedMs = -1.0f;
    bool formantPreserve = false;
    AutoChordMode autoChordMode = AutoChordMode::Off;
    std::array<int, 4> chordIntervals{{0, 4, 7, 12}};
    int chordIntervalCount = 3;
    DualEngineConfig dualEngine{};
    std::array<float, 16> residualEq16Db{};
    std::array<float, 16> targetBandEnv16Db{};
    bool hasTargetBandEnv = false;
    float matchScorePct = 0.0f;
    float loudnessTrimDb = 0.0f;
    RobovoxParams params{};
    juce::String rationaleSummary{};
    juce::StringArray gapFlags{};
};

struct UserPresetProfile {
    int schemaVersion = 1;
    juce::String id{};
    juce::String name{};
    juce::String shortName{};
    juce::String sourceTitle{};
    double sourceDurationSec = 0.0;
    double sliceStartSec = 0.0;
    double sliceDurationSec = 0.0;
    juce::String localRefCacheSha256{};
    int selectedVariant = 0;
    std::vector<UserPresetVariant> variants{};
    juce::File sourceFile{};

    const UserPresetVariant& activeVariant() const noexcept {
        const int idx = juce::jlimit(0, static_cast<int>(variants.size()) - 1, selectedVariant);
        return variants[static_cast<std::size_t>(idx)];
    }
};

class UserPresetManager {
public:
    static void setDirectoryOverride(const juce::File& dir);
    static juce::File userPresetsDirectory();

    static ScaleId parseScaleId(const juce::String& name) noexcept;
    static juce::String scaleIdToString(ScaleId scale);
    static CarrierModel parseCarrierModel(const juce::String& name) noexcept;
    static juce::String carrierModelToString(CarrierModel model);
    static VoiceEngineId parseVoiceEngineId(const juce::String& name) noexcept;
    static juce::String voiceEngineToString(VoiceEngineId id, CarrierModel fallbackModel);
    static AutoChordMode parseAutoChordMode(const juce::String& name) noexcept;
    static juce::String autoChordModeToString(AutoChordMode mode);
    static juce::String sanitizeId(const juce::String& raw);

    static bool parseProfileFile(const juce::File& file, UserPresetProfile& out, juce::String& errorOut);
    static bool parseProfileJsonText(const juce::String& jsonText, UserPresetProfile& out, juce::String& errorOut);
    static juce::String serializeProfile(const UserPresetProfile& profile);

    void reload();
    int count() const noexcept { return static_cast<int>(profiles_.size()); }
    const UserPresetProfile& profile(int userIndex) const { return profiles_[static_cast<std::size_t>(userIndex)]; }
    UserPresetProfile& profile(int userIndex) { return profiles_[static_cast<std::size_t>(userIndex)]; }
    int findById(const juce::String& id) const noexcept;

    // Imports and validates an external .rvxprofile.json into the user directory; returns user index or -1 on error.
    int importFile(const juce::File& file, juce::String& errorOut);
    // Saves a profile as <id>.rvxprofile.json in the user directory and reloads; returns user index or -1 on error.
    int saveProfile(const UserPresetProfile& profile, juce::String& errorOut);

private:
    std::vector<UserPresetProfile> profiles_;
};

}  // namespace robovox
