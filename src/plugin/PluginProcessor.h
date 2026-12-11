// ROBOVOX-64 — JUCE AudioProcessor: APVTS parameters, MIDI slicing, bus handling around RobovoxEngine.
#pragma once

#include <array>
#include <atomic>
#include <vector>

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_audio_processors/juce_audio_processors.h>

#include "RobovoxEngine.h"
#include "RobovoxPresets.h"
#include "UserPresetManager.h"

namespace robovox::param {
inline constexpr const char* kMode = "mode";
inline constexpr const char* kCharacter = "character";
inline constexpr const char* kRobot = "robot";
inline constexpr const char* kResonance = "resonance";
inline constexpr const char* kDatarate = "datarate";
inline constexpr const char* kFormant = "formant";
inline constexpr const char* kConsonant = "consonant";
inline constexpr const char* kCrush = "crush";
inline constexpr const char* kChorus = "chorus";
inline constexpr const char* kMix = "mix";
inline constexpr const char* kOutput = "output";
inline constexpr const char* kCarrier = "carrier";
}  // namespace robovox::param

class RobovoxAudioProcessor final : public juce::AudioProcessor {
public:
    RobovoxAudioProcessor();
    ~RobovoxAudioProcessor() override = default;

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) override;
    using juce::AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "ROBOVOX-64"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.1; }

    int getNumPrograms() override { return robovox::kNumPresets + userPresets_.count(); }
    int getCurrentProgram() override { return currentProgram_.load(std::memory_order_relaxed); }
    void setCurrentProgram(int index) override;
    const juce::String getProgramName(int index) override;
    void changeProgramName(int, const juce::String&) override {}

    robovox::UserPresetManager& userPresets() noexcept { return userPresets_; }
    const robovox::UserPresetManager& userPresets() const noexcept { return userPresets_; }
    const robovox::RobovoxParams& activePresetParams() const noexcept;
    const robovox::UserPresetProfile* activeUserProfile() const noexcept;
    int activeUserVariant() const noexcept { return activeUserVariant_.load(std::memory_order_relaxed); }
    bool selectUserVariant(int variantIndex);
    int importUserProfile(const juce::File& file, juce::String& errorOut);
    int saveCurrentAsUserPreset(const juce::String& name, juce::String& errorOut);

    // Track 2 / v2.0 / v3.0: Live Zero-Latency mode, hardware circuit options, Carrier-Optional routing & Any-Song extras.
    void setLowLatencyMode(bool enabled);
    bool isLowLatencyMode() const noexcept { return lowLatencyMode_.load(std::memory_order_relaxed); }
    void setVoiceEngine(robovox::VoiceEngineId id) noexcept;
    robovox::VoiceEngineId voiceEngine() const noexcept {
        return static_cast<robovox::VoiceEngineId>(activeVoiceEngine_.load(std::memory_order_relaxed));
    }
    void setHardwareCircuitOptions(robovox::HardwareCircuitOptions opts) noexcept;
    bool isSidechainBusActive() const noexcept;

    void setScaleConfigOverride(robovox::ScaleConfig cfg) noexcept;
    robovox::ScaleConfig scaleConfigOverride() const noexcept;
    void setAutoChordMode(robovox::AutoChordMode mode) noexcept;
    robovox::AutoChordMode autoChordMode() const noexcept {
        return static_cast<robovox::AutoChordMode>(activeAutoChordMode_.load(std::memory_order_relaxed));
    }
    void setDualEngineConfig(robovox::DualEngineConfig cfg) noexcept;
    robovox::DualEngineConfig dualEngineConfig() const noexcept;
    void setHardTuneOptions(float retuneMs, bool preserveFormant) noexcept;
    bool hasTargetBandEnv() const noexcept { return hasTargetBandEnv_.load(std::memory_order_relaxed); }
    std::array<float, 16> targetBandEnv16Db() const noexcept;

    // 10s live DAW reference capture & -16.0 LUFS [REF] audition (zero audio-thread heap/locks).
    static juce::File refCacheDirectory();
    void startReferenceCapture(float maxSeconds = 10.0f) noexcept;
    void stopReferenceCapture() noexcept;
    bool isCapturingReference() const noexcept { return capturingRef_.load(std::memory_order_relaxed); }
    float captureProgress01() const noexcept;
    bool writeCapturedReferenceToFile(const juce::File& destWav);

    bool loadReferenceSliceFile(const juce::File& wavFile);
    bool loadReferenceSliceRange(const juce::File& audioFile, double startSec, double durationSec,
                                 float targetLufs = -16.0f);
    void clearReferenceSlice() noexcept;
    bool hasReferenceSlice() const noexcept { return hasRefSlice_.load(std::memory_order_relaxed); }
    void setAuditioningReference(bool on) noexcept;
    bool isAuditioningReference() const noexcept { return auditionRef_.load(std::memory_order_relaxed); }
    float referencePlayhead01() const noexcept;

    // v3.3: Live Engine Preset Audition + Auto-MIDI Chord Injector (zero audio-thread heap/lock/I/O).
    enum class AuditionPhrase { EnglishTalk = 0, JapaneseTalk, MelodicSing, MyVoice3s };
    void setAuditioningPreset(bool on, bool oneShot = false) noexcept;
    bool isAuditioningPreset() const noexcept { return auditionPreset_.load(std::memory_order_relaxed); }
    void setAuditionDryCompare(bool dryOnly) noexcept;
    bool isAuditionDryCompare() const noexcept { return auditionDryCompare_.load(std::memory_order_relaxed); }
    void setAuditionPhrase(AuditionPhrase phrase);
    AuditionPhrase auditionPhrase() const noexcept {
        return static_cast<AuditionPhrase>(std::clamp(auditionPhrase_.load(std::memory_order_relaxed), 0, 3));
    }
    float auditionPlayhead01() const noexcept;
    bool loadAuditionPhraseOnMessageThread(AuditionPhrase phrase);
    bool hasMyVoiceCalibrationWav() const;

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState& state() noexcept { return apvts_; }
    const robovox::RobovoxEngine& engine() const noexcept { return engine_; }
    // Incremented on every handled MIDI event; the editor watches it for the activity LED.
    std::uint32_t midiEventCount() const noexcept { return midiEvents_.load(std::memory_order_relaxed); }
    bool isCurrentPresetModified() const noexcept;

private:
    struct RawParams {
        std::atomic<float>* mode = nullptr;
        std::atomic<float>* character = nullptr;
        std::atomic<float>* robot = nullptr;
        std::atomic<float>* resonance = nullptr;
        std::atomic<float>* datarate = nullptr;
        std::atomic<float>* formant = nullptr;
        std::atomic<float>* consonant = nullptr;
        std::atomic<float>* crush = nullptr;
        std::atomic<float>* chorus = nullptr;
        std::atomic<float>* mix = nullptr;
        std::atomic<float>* output = nullptr;
        std::atomic<float>* carrier = nullptr;
    };

    robovox::RobovoxParams readParams() const noexcept;
    void applyParamsToApvts(const robovox::RobovoxParams& p);
    void applyVariantToProcessor(const robovox::UserPresetVariant& variant, const juce::String& refCacheSha);
    void resetV3ExtrasToDefault() noexcept;
    void syncEngineExtras() noexcept;
    void handleMidi(const juce::MidiMessage& msg) noexcept;
    void renderSegment(juce::AudioBuffer<float>& buffer, int start, int length) noexcept;
    void sumBusToMono(const juce::AudioBuffer<float>& busBuf, int start, int length, std::vector<float>& dst) noexcept;
    void writeOutput(juce::AudioBuffer<float>& buffer, int start, int length) noexcept;
    void synthesizeAuditionFallback(double sampleRate);
    void releaseInjectedAuditionChord() noexcept;
    void updateAutoMidiChord(robovox::Mode mode, int numSamples) noexcept;

    juce::AudioProcessorValueTreeState apvts_;
    RawParams raw_{};
    robovox::RobovoxEngine engine_;
    robovox::UserPresetManager userPresets_;
    robovox::UserPresetProfile embeddedProfile_;
    bool hasEmbeddedProfile_ = false;
    std::vector<float> monoIn_, sidechainIn_, wetL_, wetR_;
    std::vector<float> captureRing_;
    std::array<std::vector<float>, 2> refSliceBufs_;
    std::array<int, 2> refSliceLens_{{0, 0}};
    int capacity_ = 0;
    int sidechainHoldSamples_ = 0;
    int captureWritePos_ = 0;
    int refReadPos_ = 0;
    float refAuditionGain_ = 0.0f;
    float refXfadeStep_ = 0.0014f;
    std::atomic<std::uint32_t> midiEvents_{0};
    std::atomic<int> currentProgram_{0};
    std::atomic<int> activeUserVariant_{0};
    std::atomic<int> activeScaleId_{0};
    std::atomic<int> activeRootPc_{0};
    std::atomic<int> activeScaleMask12_{0};
    std::atomic<float> activeTargetMedianMidi_{0.0f};
    std::atomic<float> activeOctaveGravity_{0.0f};
    std::atomic<float> activeRetuneMs_{-1.0f};
    std::atomic<bool> activeFormantPreserve_{false};
    std::atomic<int> activeAutoChordMode_{0};
    std::array<std::atomic<int>, 4> activeChordIntervals_{};
    std::atomic<int> activeChordIntervalCount_{3};
    std::atomic<bool> activeDualEnabled_{false};
    std::atomic<int> activeDualEngine_{0};
    std::atomic<int> activeDualCarrier_{3};
    std::atomic<float> activeDualBlend_{0.0f};
    std::array<std::atomic<float>, 16> activeResidualEq16_{};
    std::array<std::atomic<float>, 16> activeTargetBandEnv16_{};
    std::atomic<bool> hasTargetBandEnv_{false};
    std::atomic<float> activeLoudnessTrimDb_{0.0f};
    std::atomic<bool> lowLatencyMode_{false};
    std::atomic<int> activeVoiceEngine_{0};
    std::atomic<bool> hwVsmPauseGate_{false};
    std::atomic<float> hwHeilHpfHz_{0.0f};
    std::atomic<bool> hwKorgVactrolAsym_{false};
    std::atomic<bool> capturingRef_{false};
    std::atomic<int> captureSampleCount_{0};
    std::atomic<int> captureMaxSamples_{48000 * 10};
    std::atomic<int> activeRefBuf_{0};
    std::atomic<bool> hasRefSlice_{false};
    std::atomic<bool> auditionRef_{false};
    std::atomic<int> refPlayheadPos_{0};
    std::atomic<int> refPlayheadLen_{0};

    // v3.3: Double-buffered live preset audition + Auto-MIDI chord injector.
    std::array<std::vector<float>, 2> auditionBufs_;
    std::array<int, 2> auditionLens_{{0, 0}};
    std::atomic<int> activeAuditionBuf_{0};
    std::atomic<bool> auditionPreset_{false};
    std::atomic<bool> auditionOneShot_{false};
    std::atomic<bool> auditionDryCompare_{false};
    std::atomic<int> auditionPhrase_{0};
    std::atomic<int> auditionPlayheadPos_{0};
    std::atomic<int> auditionPlayheadLen_{0};
    int auditionReadPos_ = 0;
    float auditionPresetGain_ = 0.0f;
    float auditionXfadeStep_ = 0.0021f;
    std::array<bool, 128> extMidiHeld_{};
    int extMidiHeldCount_ = 0;
    bool auditionChordActive_ = false;
    int auditionChordIndex_ = 0;
    int auditionChordSampleCounter_ = 0;
    int auditionChordStepSamples_ = 43200;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(RobovoxAudioProcessor)
};
