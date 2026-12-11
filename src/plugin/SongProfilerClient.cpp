#include "SongProfilerClient.h"

#include <algorithm>
#include <cstdlib>
#if JUCE_WINDOWS
#include <stdlib.h>
#endif

#include "UserPresetManager.h"

namespace robovox::ui {

namespace {

juce::File findUpwardsForProfiler(const juce::File& startDir) {
    auto cur = startDir;
    for (int depth = 0; depth < 8 && cur.exists(); ++depth) {
        const auto script = cur.getChildFile("tools/robovox_profiler/ipc_daemon.py");
        if (script.existsAsFile()) return cur;
        const auto parent = cur.getParentDirectory();
        if (parent == cur) break;
        cur = parent;
    }
    return {};
}

juce::File resolveProjectRoot() {
    const auto appProfiler = SongProfilerClient::resolveAppSupportProfilerDirectory();
    if (appProfiler.getChildFile("tools/robovox_profiler/ipc_daemon.py").existsAsFile()) {
        return appProfiler;
    }
    const auto fromCwd = findUpwardsForProfiler(juce::File::getCurrentWorkingDirectory());
    if (fromCwd.exists()) return fromCwd;
    const auto exeDir = juce::File::getSpecialLocation(juce::File::currentExecutableFile).getParentDirectory();
    const auto fromExe = findUpwardsForProfiler(exeDir);
    if (fromExe.exists()) return fromExe;
    return {};
}

void applyStrandScores(const juce::DynamicObject& obj, std::array<float, 4>& dst) {
    if (auto* arr = obj.getProperty("strand_scores").getArray(); arr != nullptr && !arr->isEmpty()) {
        const int n = std::min(4, arr->size());
        for (int i = 0; i < n; ++i) {
            dst[static_cast<std::size_t>(i)] =
                std::clamp(static_cast<float>(static_cast<double>((*arr)[i])), 0.0f, 100.0f);
        }
        return;
    }
    if (obj.hasProperty("match_pct")) {
        const float pct = static_cast<float>(static_cast<double>(obj.getProperty("match_pct")));
        dst[0] = std::clamp(pct, 0.0f, 100.0f);
        dst[1] = std::clamp(pct - 3.5f, 0.0f, 100.0f);
        dst[2] = std::clamp(pct - 5.5f, 0.0f, 100.0f);
        dst[3] = std::clamp(pct - 7.0f, 0.0f, 100.0f);
    }
}

}  // namespace

SongProfilerClient::SongProfilerClient() : juce::Thread("RobovoxSongProfilerIPC") {
    const auto calWav = robovox::UserPresetManager::userPresetsDirectory().getChildFile("_my_voice_calibration.wav");
    if (calWav.existsAsFile()) {
        state_.userVoiceFile = calWav;
        state_.hasUserVoiceCal = true;
        state_.userVoiceSummary = "CALIBRATED (RESTORED)";
    }
}

SongProfilerClient::~SongProfilerClient() {
    stopAndCancel();
}

juce::File SongProfilerClient::resolveAppSupportProfilerDirectory() {
    const auto appData = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory);
#if JUCE_MAC
    return appData.getChildFile("Application Support/Jarvis Lab/ROBOVOX-64/profiler");
#else
    return appData.getChildFile("Jarvis Lab/ROBOVOX-64/profiler");
#endif
}

juce::File SongProfilerClient::resolveCliBinary() {
    if (const char* envCli = std::getenv("ROBOVOX_CLI_BIN"); envCli != nullptr && envCli[0] != '\0') {
        const juce::File f(juce::String::fromUTF8(envCli));
        if (f.existsAsFile()) return f;
    }
#if JUCE_WINDOWS
    const auto appCli = resolveAppSupportProfilerDirectory().getChildFile("robovox_cli.exe");
    if (appCli.existsAsFile()) return appCli;

    const auto root = resolveProjectRoot();
    if (root.exists()) {
        const auto relCli = root.getChildFile("build/Release/robovox_cli.exe");
        if (relCli.existsAsFile()) return relCli;
        const auto buildCli = root.getChildFile("build/robovox_cli.exe");
        if (buildCli.existsAsFile()) return buildCli;
    }
#else
    const auto appCli = resolveAppSupportProfilerDirectory().getChildFile("robovox_cli");
    if (appCli.existsAsFile()) return appCli;

    const auto root = resolveProjectRoot();
    if (root.exists()) {
        const auto buildCli = root.getChildFile("build/robovox_cli");
        if (buildCli.existsAsFile()) return buildCli;
    }
#endif
    return {};
}

juce::File SongProfilerClient::resolvePythonExecutable() {
    if (const char* envPy = std::getenv("ROBOVOX_PROFILER_PYTHON"); envPy != nullptr && envPy[0] != '\0') {
        const juce::File f(juce::String::fromUTF8(envPy));
        if (f.existsAsFile()) return f;
    }
#if JUCE_WINDOWS
    const auto appVenvPy = resolveAppSupportProfilerDirectory().getChildFile(".venv/Scripts/python.exe");
    if (appVenvPy.existsAsFile()) return appVenvPy;

    const auto root = resolveProjectRoot();
    if (root.exists()) {
        const auto venvPy = root.getChildFile(".venv/Scripts/python.exe");
        if (venvPy.existsAsFile()) return venvPy;
    }
    if (const char* pathEnv = std::getenv("PATH"); pathEnv != nullptr && pathEnv[0] != '\0') {
        const auto dirs = juce::StringArray::fromTokens(juce::String::fromUTF8(pathEnv), ";", "\"");
        for (const auto& d : dirs) {
            const auto trimmed = d.trim();
            if (trimmed.isEmpty()) continue;
            const auto cand = juce::File(trimmed).getChildFile("python.exe");
            if (cand.existsAsFile()) return cand;
        }
    }
    return {};
#else
    const auto appVenvPy = resolveAppSupportProfilerDirectory().getChildFile(".venv/bin/python");
    if (appVenvPy.existsAsFile()) return appVenvPy;

    const auto root = resolveProjectRoot();
    if (root.exists()) {
        const auto venvPy = root.getChildFile(".venv/bin/python");
        if (venvPy.existsAsFile()) return venvPy;
    }
    return juce::File("/usr/bin/python3");
#endif
}

juce::File SongProfilerClient::resolveDaemonScript() {
    if (const char* envSc = std::getenv("ROBOVOX_PROFILER_SCRIPT"); envSc != nullptr && envSc[0] != '\0') {
        const juce::File f(juce::String::fromUTF8(envSc));
        if (f.existsAsFile()) return f;
    }
    const auto appProfiler = resolveAppSupportProfilerDirectory();
    const auto appNested = appProfiler.getChildFile("tools/robovox_profiler/ipc_daemon.py");
    if (appNested.existsAsFile()) return appNested;
    const auto appFlat = appProfiler.getChildFile("ipc_daemon.py");
    if (appFlat.existsAsFile()) return appFlat;

    const auto root = resolveProjectRoot();
    if (root.exists()) return root.getChildFile("tools/robovox_profiler/ipc_daemon.py");
    return {};
}

void SongProfilerClient::stopAndCancel() {
    cancelRequested_.store(true, std::memory_order_relaxed);
    signalThreadShouldExit();
    stopThread(4000);
}

void SongProfilerClient::setSliceWindow(double startSec, double durationSec) {
    const std::lock_guard<std::mutex> lock(mutex_);
    const double maxDur = state_.durationSec > 0.5 ? state_.durationSec : 600.0;
    const double clampedDur = std::clamp(durationSec, 1.0, std::min(10.0, maxDur));
    const double clampedStart = std::clamp(startSec, 0.0, std::max(0.0, maxDur - clampedDur));
    state_.sliceStartSec = clampedStart;
    state_.sliceDurationSec = clampedDur;
}

void SongProfilerClient::setRefStemMode(bool stemMode) {
    const std::lock_guard<std::mutex> lock(mutex_);
    state_.refStemMode = stemMode;
}

bool SongProfilerClient::refStemMode() const {
    const std::lock_guard<std::mutex> lock(mutex_);
    return state_.refStemMode;
}

void SongProfilerClient::setUserVoiceFile(const juce::File& voiceFile) {
    const std::lock_guard<std::mutex> lock(mutex_);
    state_.userVoiceFile = voiceFile;
    state_.hasUserVoiceCal = voiceFile.existsAsFile();
    if (!state_.hasUserVoiceCal) {
        state_.userVoiceSummary = {};
    } else if (state_.userVoiceSummary.isEmpty()) {
        state_.userVoiceSummary = "VOICE WAV READY";
    }
    ++state_.voiceCalSeq;
}

void SongProfilerClient::clearUserVoiceCalibration() {
    stopAndCancel();
    const auto calWav = robovox::UserPresetManager::userPresetsDirectory().getChildFile("_my_voice_calibration.wav");
    if (calWav.existsAsFile()) calWav.deleteFile();
    const std::lock_guard<std::mutex> lock(mutex_);
    state_.userVoiceFile = juce::File();
    state_.hasUserVoiceCal = false;
    state_.userVoiceSummary = {};
    ++state_.voiceCalSeq;
}

void SongProfilerClient::startVoiceCalibration(const juce::File& voiceWav, const juce::File& adaptProfile) {
    if (!voiceWav.existsAsFile()) return;
    stopAndCancel();
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        pendingJob_ = JobKind::CalibrateVoice;
        pendingAudio_ = voiceWav;
        pendingEvolveProfile_ = adaptProfile;
        state_.userVoiceFile = voiceWav;
        state_.statusText = adaptProfile.existsAsFile() ? "ADAPTING SONG TO MY VOICE..." : "ANALYZING MY VOICE...";
    }
    cancelRequested_.store(false, std::memory_order_relaxed);
    startThread();
}

void SongProfilerClient::setStateForTesting(const ProfilerUiState& st) {
    const std::lock_guard<std::mutex> lock(mutex_);
    state_ = st;
}

ProfilerUiState SongProfilerClient::stateSnapshot() const {
    const std::lock_guard<std::mutex> lock(mutex_);
    return state_;
}

void SongProfilerClient::startQuickScan(const juce::File& audioFile) {
    stopAndCancel();
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        pendingJob_ = JobKind::Scan;
        pendingAudio_ = audioFile;
        state_.phase = ProfilerUiState::Phase::Scanning;
        state_.progress01 = 0.08f;
        state_.statusText = "SCANNING " + audioFile.getFileName().toUpperCase();
        state_.sourceAudioFile = audioFile;
        state_.sourceTitle = audioFile.getFileNameWithoutExtension();
        state_.hasWaveform = false;
        state_.waveformPeakCount = 0;
        state_.hotspots.clear();
        state_.resultProfileFile = juce::File();
        state_.resultRefSliceFile = juce::File();
        state_.resultRefMixFile = juce::File();
        state_.resultRefStemFile = juce::File();
    }
    cancelRequested_.store(false, std::memory_order_relaxed);
    startThread();
}

void SongProfilerClient::startSlicePreview(const juce::File& audioFile, double startSec, double durationSec) {
    if (!audioFile.existsAsFile()) return;
    stopAndCancel();
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        pendingJob_ = JobKind::SlicePreview;
        pendingAudio_ = audioFile;
        pendingStartSec_ = startSec;
        pendingDurationSec_ = std::clamp(durationSec, 1.0, 10.0);
        if (state_.phase == ProfilerUiState::Phase::Idle) {
            state_.phase = ProfilerUiState::Phase::ReadyToGenerate;
        }
        state_.statusText = "PREPARING MIX/STEM SLICE...";
    }
    cancelRequested_.store(false, std::memory_order_relaxed);
    startThread();
}

void SongProfilerClient::startProfileGeneration(const juce::File& audioFile, double startSec, double durationSec,
                                                const juce::String& name, const juce::String& budget,
                                                bool deepMl, const juce::File& evolveFromProfile,
                                                int evolveVariant, const juce::String& nudge) {
    stopAndCancel();
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        pendingJob_ = evolveFromProfile.existsAsFile() ? JobKind::Evolve : JobKind::Profile;
        pendingAudio_ = audioFile;
        pendingStartSec_ = startSec;
        pendingDurationSec_ = durationSec;
        pendingName_ = name;
        pendingBudget_ = budget.isNotEmpty() ? budget : juce::String("standard");
        pendingDeepMl_ = deepMl;
        pendingEvolveProfile_ = evolveFromProfile;
        pendingEvolveVariant_ = std::max(0, evolveVariant);
        pendingNudge_ = nudge;
        state_.phase = ProfilerUiState::Phase::Fitting;
        state_.progress01 = 0.08f;
        state_.statusText = (pendingJob_ == JobKind::Evolve) ? "EVOLVING STRANDS..." : "ISOLATING VOCAL SLICE...";
        state_.strandMatchPct = {{0.0f, 0.0f, 0.0f, 0.0f}};
    }
    cancelRequested_.store(false, std::memory_order_relaxed);
    startThread();
}

void SongProfilerClient::setErrorState(const juce::String& msg) {
    const std::lock_guard<std::mutex> lock(mutex_);
    state_.phase = ProfilerUiState::Phase::Error;
    state_.statusText = msg;
}

void SongProfilerClient::run() {
    JobKind job = JobKind::None;
    juce::File audioFile, evolveProfile, userVoiceFile;
    juce::String name, budget, nudge;
    bool deepMl = false;
    int evolveVariant = 0;
    double startSec = 0.0, durSec = 2.5;
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        job = pendingJob_;
        audioFile = pendingAudio_;
        evolveProfile = pendingEvolveProfile_;
        userVoiceFile = state_.userVoiceFile;
        evolveVariant = pendingEvolveVariant_;
        name = pendingName_;
        budget = pendingBudget_;
        nudge = pendingNudge_;
        deepMl = pendingDeepMl_;
        startSec = pendingStartSec_;
        durSec = pendingDurationSec_;
    }

    const auto pyExe = resolvePythonExecutable();
    const auto script = resolveDaemonScript();
    const auto cliBin = resolveCliBinary();
    const auto onnxModel = resolveAppSupportProfilerDirectory().getChildFile("models/UVR-MDX-NET-Voc_FT.onnx");
    const auto root = script.getParentDirectory().getParentDirectory().getParentDirectory();
    if (!pyExe.existsAsFile() || !script.existsAsFile()) {
        setErrorState("PROFILER WORKER NOT FOUND");
        return;
    }

    const auto tmpBase = juce::File::getSpecialLocation(juce::File::tempDirectory)
                             .getChildFile("robovox_ipc_" + juce::String(juce::Time::currentTimeMillis()));
    tmpBase.createDirectory();
    const auto jsonlFile = tmpBase.getChildFile("progress.jsonl");
    const auto outProfile = robovox::UserPresetManager::userPresetsDirectory().getChildFile(
        robovox::UserPresetManager::sanitizeId(name.isNotEmpty() ? name : audioFile.getFileNameWithoutExtension()) +
        ".rvxprofile.json");

    juce::StringArray args;
#if !JUCE_WINDOWS
    if (cliBin.existsAsFile() || onnxModel.existsAsFile()) {
        args.add("/usr/bin/env");
        if (cliBin.existsAsFile()) args.add("ROBOVOX_CLI_BIN=" + cliBin.getFullPathName());
        if (onnxModel.existsAsFile()) args.add("ROBOVOX_ONNX_MODEL_PATH=" + onnxModel.getFullPathName());
    }
#else
    if (cliBin.existsAsFile()) _putenv_s("ROBOVOX_CLI_BIN", cliBin.getFullPathName().toRawUTF8());
    if (onnxModel.existsAsFile()) _putenv_s("ROBOVOX_ONNX_MODEL_PATH", onnxModel.getFullPathName().toRawUTF8());
#endif
    args.add(pyExe.getFullPathName());
    args.add("-m");
    args.add("tools.robovox_profiler.ipc_daemon");
    args.add("--mode");
    if (job == JobKind::Scan) args.add("scan");
    else if (job == JobKind::SlicePreview) args.add("slice-preview");
    else if (job == JobKind::CalibrateVoice) args.add("calibrate-voice");
    else args.add("profile");

    args.add("--input");
    args.add(audioFile.getFullPathName());
    args.add("--progress-jsonl");
    args.add(jsonlFile.getFullPathName());

    if (job == JobKind::CalibrateVoice) {
        if (evolveProfile.existsAsFile()) {
            args.add("--adapt-profile");
            args.add(evolveProfile.getFullPathName());
            args.add("--output");
            args.add(evolveProfile.getFullPathName());
        }
    } else if (job == JobKind::SlicePreview) {
        args.add("--start-sec");
        args.add(juce::String(startSec, 3));
        args.add("--duration-sec");
        args.add(juce::String(durSec, 3));
    } else if (job == JobKind::Profile || job == JobKind::Evolve) {
        args.add("--output");
        args.add(outProfile.getFullPathName());
        args.add("--start-sec");
        args.add(juce::String(startSec, 3));
        args.add("--duration-sec");
        args.add(juce::String(durSec, 3));
        args.add("--budget");
        args.add(budget);
        if (deepMl) args.add("--deep-ml");
        if (name.isNotEmpty()) {
            args.add("--name");
            args.add(name);
        }
        if (job == JobKind::Evolve && evolveProfile.existsAsFile()) {
            args.add("--evolve-profile");
            args.add(evolveProfile.getFullPathName());
            args.add("--evolve-variant");
            args.add(juce::String(evolveVariant));
        }
        if (nudge.isNotEmpty()) {
            args.add("--nudge");
            args.add(nudge);
        }
        if (userVoiceFile.existsAsFile()) {
            args.add("--user-voice");
            args.add(userVoiceFile.getFullPathName());
        }
    }

    const auto prevCwd = juce::File::getCurrentWorkingDirectory();
    if (root.isDirectory()) root.setAsCurrentWorkingDirectory();

    juce::ChildProcess proc;
    if (!proc.start(args)) {
        prevCwd.setAsCurrentWorkingDirectory();
        tmpBase.deleteRecursively();
        setErrorState("FAILED TO START PROFILER");
        return;
    }
    prevCwd.setAsCurrentWorkingDirectory();

    int parsedLines = 0;
    while (!threadShouldExit() && !cancelRequested_.load(std::memory_order_relaxed)) {
        if (jsonlFile.existsAsFile()) {
            juce::StringArray lines;
            jsonlFile.readLines(lines);
            while (parsedLines < lines.size()) {
                const auto ln = lines[parsedLines++].trim();
                if (ln.isNotEmpty()) parseProgressLine(ln);
            }
        }
        if (!proc.isRunning()) break;
        sleep(60);
    }

    if (threadShouldExit() || cancelRequested_.load(std::memory_order_relaxed)) {
        proc.kill();
        tmpBase.deleteRecursively();
        return;
    }

    if (jsonlFile.existsAsFile()) {
        juce::StringArray lines;
        jsonlFile.readLines(lines);
        while (parsedLines < lines.size()) {
            const auto ln = lines[parsedLines++].trim();
            if (ln.isNotEmpty()) parseProgressLine(ln);
        }
    }

    const int exitCode = proc.getExitCode();
    tmpBase.deleteRecursively();
    if (exitCode != 0 && job != JobKind::SlicePreview) {
        const std::lock_guard<std::mutex> lock(mutex_);
        if (state_.phase != ProfilerUiState::Phase::Error) {
            state_.phase = ProfilerUiState::Phase::Error;
            state_.statusText = "PROFILER FAILED (" + juce::String(exitCode) + ")";
        }
    }
}

void SongProfilerClient::parseProgressLine(const juce::String& line) {
    const auto parsed = juce::JSON::parse(line);
    auto* obj = parsed.getDynamicObject();
    if (obj == nullptr) return;
    const auto ev = obj->getProperty("event").toString();

    const std::lock_guard<std::mutex> lock(mutex_);
    if (obj->hasProperty("progress")) {
        state_.progress01 = std::clamp(static_cast<float>(static_cast<double>(obj->getProperty("progress"))), 0.0f, 1.0f);
    }
    if (obj->hasProperty("message")) {
        state_.statusText = obj->getProperty("message").toString().toUpperCase();
    }

    if (ev == "scan_ready") {
        state_.durationSec = static_cast<double>(obj->getProperty("duration_sec"));
        state_.waveformPeakCount = 0;
        if (auto* peaks960 = obj->getProperty("waveform_peaks_960").getArray()) {
            const int n = std::min(960, peaks960->size());
            for (int i = 0; i < n; ++i) {
                state_.waveformPeaks960[static_cast<std::size_t>(i)] =
                    static_cast<float>(static_cast<double>((*peaks960)[i]));
            }
            state_.waveformPeakCount = n;
            state_.hasWaveform = (n > 0);
            for (int i = 0; i < 240; ++i) {
                const int srcIdx = std::min(n - 1, (i * std::max(1, n)) / 240);
                state_.waveformPeaks[static_cast<std::size_t>(i)] =
                    n > 0 ? state_.waveformPeaks960[static_cast<std::size_t>(srcIdx)] : 0.0f;
            }
        } else if (auto* peaks = obj->getProperty("waveform_peaks").getArray()) {
            const int n = std::min(240, peaks->size());
            for (int i = 0; i < n; ++i) {
                const float v = static_cast<float>(static_cast<double>((*peaks)[i]));
                state_.waveformPeaks[static_cast<std::size_t>(i)] = v;
                for (int j = 0; j < 4; ++j) {
                    state_.waveformPeaks960[static_cast<std::size_t>(i * 4 + j)] = v;
                }
            }
            state_.waveformPeakCount = n * 4;
            state_.hasWaveform = (n > 0);
        }
        state_.hotspots.clear();
        if (auto* hs = obj->getProperty("hotspots").getArray()) {
            for (const auto& item : *hs) {
                if (auto* hObj = item.getDynamicObject()) {
                    HotspotRegion reg;
                    reg.startSec = static_cast<double>(hObj->getProperty("start_sec"));
                    reg.endSec = static_cast<double>(hObj->getProperty("end_sec"));
                    reg.score = static_cast<double>(hObj->getProperty("score"));
                    reg.archetype = hObj->getProperty("archetype").toString().trim().toUpperCase();
                    state_.hotspots.push_back(reg);
                }
            }
        }
        if (!state_.hotspots.empty()) {
            state_.sliceStartSec = state_.hotspots[0].startSec;
            state_.sliceDurationSec = std::clamp(state_.hotspots[0].endSec - state_.hotspots[0].startSec, 1.0, 10.0);
        } else {
            state_.sliceStartSec = 0.0;
            state_.sliceDurationSec = std::clamp(state_.durationSec, 1.0, 4.0);
        }
        state_.phase = ProfilerUiState::Phase::ReadyToGenerate;
        state_.statusText = "SELECT RANGE & CLICK GENERATE";
        ++state_.scanSeq;
    } else if (ev == "slice_ready" || ev == "slice_preview_ready") {
        if (obj->hasProperty("ref_mix_path")) {
            state_.resultRefMixFile = juce::File(obj->getProperty("ref_mix_path").toString());
        }
        if (obj->hasProperty("ref_stem_path")) {
            state_.resultRefStemFile = juce::File(obj->getProperty("ref_stem_path").toString());
        }
        if (obj->hasProperty("ref_slice_path")) {
            state_.resultRefSliceFile = juce::File(obj->getProperty("ref_slice_path").toString());
        }
        if (!state_.resultRefMixFile.existsAsFile() && state_.resultRefSliceFile.existsAsFile()) {
            state_.resultRefMixFile = state_.resultRefSliceFile;
        }
        if (state_.phase == ProfilerUiState::Phase::ReadyToGenerate) {
            state_.statusText = "SLICE READY  -  PLAY [MIX]/[STEM] OR GENERATE";
        }
        ++state_.previewSeq;
    } else if (ev == "seed_ready" || ev == "cmaes_step") {
        applyStrandScores(*obj, state_.strandMatchPct);
    } else if (ev == "voice_calibrated") {
        const bool qualityOk = !obj->hasProperty("quality_ok") || static_cast<bool>(obj->getProperty("quality_ok"));
        state_.hasUserVoiceCal = qualityOk;
        if (obj->hasProperty("summary")) {
            state_.userVoiceSummary = obj->getProperty("summary").toString().toUpperCase();
        }
        const auto adaptedPath = obj->getProperty("adapted_profile_path").toString();
        if (adaptedPath.isNotEmpty()) {
            state_.resultProfileFile = juce::File(adaptedPath);
            state_.phase = ProfilerUiState::Phase::Ready;
            ++state_.completionSeq;
        }
        ++state_.voiceCalSeq;
    } else if (ev == "complete") {
        state_.resultProfileFile = juce::File(obj->getProperty("profile_path").toString());
        state_.resultRefSliceFile = juce::File(obj->getProperty("ref_slice_path").toString());
        if (obj->hasProperty("ref_mix_path")) {
            state_.resultRefMixFile = juce::File(obj->getProperty("ref_mix_path").toString());
        } else if (state_.resultRefSliceFile.existsAsFile()) {
            state_.resultRefMixFile = state_.resultRefSliceFile;
        }
        if (obj->hasProperty("ref_stem_path")) {
            state_.resultRefStemFile = juce::File(obj->getProperty("ref_stem_path").toString());
        }
        if (obj->hasProperty("isolation_backend")) {
            state_.isolationBackend = obj->getProperty("isolation_backend").toString();
        }
        applyStrandScores(*obj, state_.strandMatchPct);
        state_.phase = ProfilerUiState::Phase::Ready;
        ++state_.completionSeq;
    } else if (ev == "error") {
        state_.phase = ProfilerUiState::Phase::Error;
    }
}

}  // namespace robovox::ui
