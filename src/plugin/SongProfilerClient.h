// ROBOVOX-64 v3.1 — Out-of-process Song Profiler IPC client (juce::ChildProcess + JSONL progress).
#pragma once

#include <array>
#include <atomic>
#include <mutex>
#include <vector>

#include <juce_core/juce_core.h>

namespace robovox::ui {

struct HotspotRegion {
    double startSec = 0.0;
    double endSec = 2.5;
    double score = 0.0;
    juce::String archetype{};
};

struct ProfilerUiState {
    enum class Phase { Idle, Scanning, ReadyToGenerate, Fitting, Ready, Error };

    Phase phase = Phase::Idle;
    float progress01 = 0.0f;
    juce::String statusText{"DROP SONG OR CAPTURE 10S"};
    juce::String sourceTitle{};
    double durationSec = 0.0;
    double sliceStartSec = 0.0;
    double sliceDurationSec = 2.5;
    std::array<float, 240> waveformPeaks{};
    std::array<float, 960> waveformPeaks960{};
    int waveformPeakCount = 0;
    bool hasWaveform = false;
    std::vector<HotspotRegion> hotspots{};
    std::array<float, 4> strandMatchPct{{0.0f, 0.0f, 0.0f, 0.0f}};
    juce::File sourceAudioFile{};
    juce::File resultProfileFile{};
    juce::File resultRefSliceFile{};
    juce::File resultRefMixFile{};
    juce::File resultRefStemFile{};
    bool refStemMode = false;  // false = MIX, true = STEM
    juce::File userVoiceFile{};
    bool hasUserVoiceCal = false;
    juce::String userVoiceSummary{};
    juce::String isolationBackend{};
    int scanSeq = 0;
    int previewSeq = 0;
    int completionSeq = 0;
    int voiceCalSeq = 0;
};

class SongProfilerClient final : private juce::Thread {
public:
    SongProfilerClient();
    ~SongProfilerClient() override;

    static juce::File resolveAppSupportProfilerDirectory();
    static juce::File resolvePythonExecutable();
    static juce::File resolveDaemonScript();
    static juce::File resolveCliBinary();

    void startQuickScan(const juce::File& audioFile);
    void startSlicePreview(const juce::File& audioFile, double startSec, double durationSec);
    void startProfileGeneration(const juce::File& audioFile, double startSec, double durationSec,
                                const juce::String& name, const juce::String& budget = "standard",
                                bool deepMl = false, const juce::File& evolveFromProfile = {},
                                int evolveVariant = 0, const juce::String& nudge = {});
    void setSliceWindow(double startSec, double durationSec);
    void setRefStemMode(bool stemMode);
    bool refStemMode() const;
    void setUserVoiceFile(const juce::File& voiceFile);
    void clearUserVoiceCalibration();
    void startVoiceCalibration(const juce::File& voiceWav, const juce::File& adaptProfile = {});
    void stopAndCancel();
    void setStateForTesting(const ProfilerUiState& st);

    ProfilerUiState stateSnapshot() const;

private:
    enum class JobKind { None, Scan, SlicePreview, Profile, Evolve, CalibrateVoice };

    void run() override;
    void parseProgressLine(const juce::String& line);
    void setErrorState(const juce::String& msg);

    mutable std::mutex mutex_;
    ProfilerUiState state_;
    JobKind pendingJob_ = JobKind::None;
    juce::File pendingAudio_;
    juce::File pendingEvolveProfile_;
    int pendingEvolveVariant_ = 0;
    juce::String pendingName_;
    juce::String pendingBudget_{"standard"};
    juce::String pendingNudge_;
    bool pendingDeepMl_ = false;
    double pendingStartSec_ = 0.0;
    double pendingDurationSec_ = 2.5;
    std::atomic<bool> cancelRequested_{false};
};

}  // namespace robovox::ui
