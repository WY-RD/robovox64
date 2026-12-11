#include "PluginProcessor.h"

#include <algorithm>
#include <cstdlib>

#include "PluginEditor.h"

namespace {

using juce::AudioParameterFloatAttributes;
using juce::NormalisableRange;

std::unique_ptr<juce::AudioParameterFloat> makeFloat(const char* id, const char* name, NormalisableRange<float> range,
                                                     float defaultValue,
                                                     std::function<juce::String(float, int)> toText) {
    return std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{id, 1}, name, range, defaultValue,
        AudioParameterFloatAttributes().withStringFromValueFunction(std::move(toText)));
}

juce::String percent(float v, int) { return juce::String(juce::roundToInt(v * 100.0f)) + " %"; }

juce::String signedFixed(float v, int decimals, const char* unit) {
    const juce::String number(std::abs(v), decimals);
    const char* sign = v > 0.0049f ? "+" : (v < -0.0049f ? "-" : "");
    return juce::String(sign) + number + unit;
}

}  // namespace

RobovoxAudioProcessor::RobovoxAudioProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withInput("Sidechain", juce::AudioChannelSet::stereo(), false)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts_(*this, nullptr, "ROBOVOX64", createParameterLayout()) {
    namespace p = robovox::param;
    raw_.mode = apvts_.getRawParameterValue(p::kMode);
    raw_.character = apvts_.getRawParameterValue(p::kCharacter);
    raw_.robot = apvts_.getRawParameterValue(p::kRobot);
    raw_.resonance = apvts_.getRawParameterValue(p::kResonance);
    raw_.datarate = apvts_.getRawParameterValue(p::kDatarate);
    raw_.formant = apvts_.getRawParameterValue(p::kFormant);
    raw_.consonant = apvts_.getRawParameterValue(p::kConsonant);
    raw_.crush = apvts_.getRawParameterValue(p::kCrush);
    raw_.chorus = apvts_.getRawParameterValue(p::kChorus);
    raw_.mix = apvts_.getRawParameterValue(p::kMix);
    raw_.output = apvts_.getRawParameterValue(p::kOutput);
    raw_.carrier = apvts_.getRawParameterValue(p::kCarrier);
    activeChordIntervals_[0].store(0, std::memory_order_relaxed);
    activeChordIntervals_[1].store(4, std::memory_order_relaxed);
    activeChordIntervals_[2].store(7, std::memory_order_relaxed);
    activeChordIntervals_[3].store(12, std::memory_order_relaxed);
    userPresets_.reload();
}

juce::AudioProcessorValueTreeState::ParameterLayout RobovoxAudioProcessor::createParameterLayout() {
    namespace p = robovox::param;
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{p::kMode, 1}, "Mode",
                                                            juce::StringArray{"AUTO", "MANUAL"}, 0));
    layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{p::kCharacter, 1}, "Character",
                                                            juce::StringArray{"MODERN", "RETRO"}, 0));
    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{p::kCarrier, 1}, "Carrier",
        juce::StringArray{"AUTO", "3xOSC", "CHIP LSI", "MOOG TB", "DX100 FM", "KORG RES", "DIGITECH TALKER", "EURO VOCALIST"}, 0));
    layout.add(makeFloat(p::kRobot, "Robot", {0.0f, 1.0f}, 0.8f, percent));
    layout.add(makeFloat(p::kResonance, "Resonance", {3.0f, 18.0f}, 10.0f,
                         [](float v, int) { return "Q " + juce::String(v, 1); }));
    layout.add(makeFloat(p::kDatarate, "Data Rate", {10.0f, 200.0f, 0.0f, 0.5f}, 40.0f,
                         [](float v, int) { return v >= 195.0f ? juce::String("SMOOTH") : juce::String(juce::roundToInt(v)) + " Hz"; }));
    layout.add(makeFloat(p::kFormant, "Formant", {-12.0f, 12.0f}, 0.0f,
                         [](float v, int) { return signedFixed(v, 1, " st"); }));
    layout.add(makeFloat(p::kConsonant, "Consonant", {0.0f, 1.0f}, 0.25f, percent));
    layout.add(makeFloat(p::kCrush, "Crush", {0.0f, 1.0f}, 0.5f, percent));
    layout.add(makeFloat(p::kChorus, "Chorus", {0.0f, 1.0f}, 0.3f, percent));
    layout.add(makeFloat(p::kMix, "Mix", {0.0f, 1.0f}, 1.0f, percent));
    layout.add(makeFloat(p::kOutput, "Output", {-24.0f, 12.0f}, 0.0f,
                         [](float v, int) { return signedFixed(v, 1, " dB"); }));
    return layout;
}

void RobovoxAudioProcessor::prepareToPlay(double sampleRate, int samplesPerBlock) {
    capacity_ = std::max(samplesPerBlock, 64);
    sidechainHoldSamples_ = 0;
    monoIn_.assign(static_cast<std::size_t>(capacity_), 0.0f);
    sidechainIn_.assign(static_cast<std::size_t>(capacity_), 0.0f);
    wetL_.assign(static_cast<std::size_t>(capacity_), 0.0f);
    wetR_.assign(static_cast<std::size_t>(capacity_), 0.0f);
    const std::size_t maxCap = static_cast<std::size_t>(std::max(1, static_cast<int>(10.0 * std::max(8000.0, sampleRate))));
    captureRing_.assign(maxCap, 0.0f);
    captureWritePos_ = 0;
    captureSampleCount_.store(0, std::memory_order_relaxed);
    capturingRef_.store(false, std::memory_order_relaxed);
    refXfadeStep_ = 1.0f / std::max(1.0f, 0.015f * static_cast<float>(std::max(8000.0, sampleRate)));
    auditionXfadeStep_ = 1.0f / std::max(1.0f, 0.010f * static_cast<float>(std::max(8000.0, sampleRate)));
    auditionChordStepSamples_ = std::max(1, static_cast<int>(std::round(0.90 * std::max(8000.0, sampleRate))));
    auditionReadPos_ = 0;
    auditionPresetGain_ = 0.0f;
    auditionChordActive_ = false;
    auditionChordIndex_ = 0;
    auditionChordSampleCounter_ = 0;
    extMidiHeld_.fill(false);
    extMidiHeldCount_ = 0;
    if (auditionLens_[static_cast<std::size_t>(activeAuditionBuf_.load(std::memory_order_relaxed))] <= 0) {
        synthesizeAuditionFallback(sampleRate);
    }
    engine_.setParams(readParams());
    syncEngineExtras();
    engine_.prepare(sampleRate, capacity_);
    setLatencySamples(engine_.getLatencySamples());  // host PDC realigns the lookahead delay (0 in Live Zero-Latency)
}

void RobovoxAudioProcessor::releaseResources() {
    auditionChordActive_ = false;
    extMidiHeld_.fill(false);
    extMidiHeldCount_ = 0;
    engine_.allNotesOff();
    engine_.reset();
}

bool RobovoxAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const {
    const auto in = layouts.getMainInputChannelSet();
    const auto out = layouts.getMainOutputChannelSet();
    const auto mono = juce::AudioChannelSet::mono();
    const auto stereo = juce::AudioChannelSet::stereo();
    if (out != mono && out != stereo) return false;
    if (in != mono && in != stereo) return false;
    if (in == stereo && out == mono) return false;  // A9: mono->mono, mono->stereo, stereo->stereo
    if (layouts.inputBuses.size() > 1) {
        const auto sc = layouts.inputBuses[1];
        if (!sc.isDisabled() && sc != mono && sc != stereo) return false;
    }
    return true;
}

bool RobovoxAudioProcessor::isSidechainBusActive() const noexcept {
    if (getBusCount(true) <= 1) return false;
    const auto* scBus = getBus(true, 1);
    return scBus != nullptr && scBus->isEnabled() && scBus->getNumberOfChannels() > 0;
}

void RobovoxAudioProcessor::setLowLatencyMode(bool enabled) {
    lowLatencyMode_.store(enabled, std::memory_order_relaxed);
    engine_.setLowLatencyMode(enabled);
    setLatencySamples(engine_.getLatencySamples());
}

void RobovoxAudioProcessor::setVoiceEngine(robovox::VoiceEngineId id) noexcept {
    activeVoiceEngine_.store(static_cast<int>(id), std::memory_order_relaxed);
    engine_.setVoiceEngine(id);
}

void RobovoxAudioProcessor::setHardwareCircuitOptions(robovox::HardwareCircuitOptions opts) noexcept {
    hwVsmPauseGate_.store(opts.vsm201PauseGate, std::memory_order_relaxed);
    hwHeilHpfHz_.store(opts.heilDriverHpfHz, std::memory_order_relaxed);
    hwKorgVactrolAsym_.store(opts.korgVactrolAsym, std::memory_order_relaxed);
    engine_.setHardwareCircuitOptions(opts);
}

void RobovoxAudioProcessor::setScaleConfigOverride(robovox::ScaleConfig cfg) noexcept {
    activeScaleId_.store(static_cast<int>(cfg.scale), std::memory_order_relaxed);
    activeRootPc_.store(robovox::ScaleQuantizer::normalizePc(cfg.rootPc), std::memory_order_relaxed);
    activeScaleMask12_.store(static_cast<int>(cfg.customMask12 & 0x0FFFu), std::memory_order_relaxed);
    activeTargetMedianMidi_.store(cfg.targetMedianMidi, std::memory_order_relaxed);
    activeOctaveGravity_.store(std::clamp(cfg.octaveGravity, 0.0f, 1.0f), std::memory_order_relaxed);
    syncEngineExtras();
}

robovox::ScaleConfig RobovoxAudioProcessor::scaleConfigOverride() const noexcept {
    robovox::ScaleConfig cfg;
    cfg.scale = static_cast<robovox::ScaleId>(std::clamp(activeScaleId_.load(std::memory_order_relaxed), 0, 7));
    cfg.rootPc = robovox::ScaleQuantizer::normalizePc(activeRootPc_.load(std::memory_order_relaxed));
    cfg.customMask12 = static_cast<std::uint16_t>(activeScaleMask12_.load(std::memory_order_relaxed) & 0x0FFFu);
    cfg.targetMedianMidi = activeTargetMedianMidi_.load(std::memory_order_relaxed);
    cfg.octaveGravity = activeOctaveGravity_.load(std::memory_order_relaxed);
    return cfg;
}

void RobovoxAudioProcessor::setAutoChordMode(robovox::AutoChordMode mode) noexcept {
    activeAutoChordMode_.store(static_cast<int>(mode), std::memory_order_relaxed);
    syncEngineExtras();
}

void RobovoxAudioProcessor::setDualEngineConfig(robovox::DualEngineConfig cfg) noexcept {
    activeDualEnabled_.store(cfg.enabled, std::memory_order_relaxed);
    activeDualEngine_.store(static_cast<int>(cfg.secondaryEngine), std::memory_order_relaxed);
    activeDualCarrier_.store(static_cast<int>(cfg.secondaryCarrier), std::memory_order_relaxed);
    activeDualBlend_.store(std::clamp(cfg.blend, 0.0f, 1.0f), std::memory_order_relaxed);
    syncEngineExtras();
}

robovox::DualEngineConfig RobovoxAudioProcessor::dualEngineConfig() const noexcept {
    robovox::DualEngineConfig cfg;
    cfg.enabled = activeDualEnabled_.load(std::memory_order_relaxed);
    cfg.secondaryEngine = static_cast<robovox::VoiceEngineId>(std::clamp(activeDualEngine_.load(std::memory_order_relaxed), 0, 4));
    cfg.secondaryCarrier = static_cast<robovox::CarrierModel>(std::clamp(activeDualCarrier_.load(std::memory_order_relaxed), 0, 7));
    cfg.blend = activeDualBlend_.load(std::memory_order_relaxed);
    return cfg;
}

void RobovoxAudioProcessor::setHardTuneOptions(float retuneMs, bool preserveFormant) noexcept {
    activeRetuneMs_.store(retuneMs >= 0.0f ? std::clamp(retuneMs, 0.0f, 80.0f) : -1.0f, std::memory_order_relaxed);
    activeFormantPreserve_.store(preserveFormant, std::memory_order_relaxed);
    syncEngineExtras();
}

std::array<float, 16> RobovoxAudioProcessor::targetBandEnv16Db() const noexcept {
    std::array<float, 16> out{};
    for (int k = 0; k < 16; ++k) {
        out[static_cast<std::size_t>(k)] = activeTargetBandEnv16_[static_cast<std::size_t>(k)].load(std::memory_order_relaxed);
    }
    return out;
}

juce::File RobovoxAudioProcessor::refCacheDirectory() {
    if (const char* envDir = std::getenv("ROBOVOX_REF_CACHE_DIR"); envDir != nullptr && envDir[0] != '\0') {
        return juce::File(juce::String::fromUTF8(envDir));
    }
#if JUCE_MAC
    return juce::File::getSpecialLocation(juce::File::userHomeDirectory)
        .getChildFile("Library/Caches/ROBOVOX-64/RefSlices");
#elif JUCE_WINDOWS
    return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
        .getChildFile("Jarvis Lab/ROBOVOX-64/Cache/RefSlices");
#else
    return juce::File::getSpecialLocation(juce::File::userHomeDirectory)
        .getChildFile(".cache/ROBOVOX-64/RefSlices");
#endif
}

void RobovoxAudioProcessor::startReferenceCapture(float maxSeconds) noexcept {
    if (captureRing_.empty()) return;
    const double sr = getSampleRate() > 1000.0 ? getSampleRate() : 48000.0;
    const int reqSamples = static_cast<int>(std::round(std::clamp(maxSeconds, 1.0f, 10.0f) * static_cast<float>(sr)));
    captureMaxSamples_.store(std::clamp(reqSamples, 1, static_cast<int>(captureRing_.size())), std::memory_order_relaxed);
    captureWritePos_ = 0;
    captureSampleCount_.store(0, std::memory_order_relaxed);
    capturingRef_.store(true, std::memory_order_relaxed);
}

void RobovoxAudioProcessor::stopReferenceCapture() noexcept {
    capturingRef_.store(false, std::memory_order_relaxed);
}

float RobovoxAudioProcessor::captureProgress01() const noexcept {
    const int capMax = std::max(1, captureMaxSamples_.load(std::memory_order_relaxed));
    if (captureRing_.empty()) return 0.0f;
    const int n = captureSampleCount_.load(std::memory_order_relaxed);
    return std::clamp(static_cast<float>(n) / static_cast<float>(capMax), 0.0f, 1.0f);
}

bool RobovoxAudioProcessor::writeCapturedReferenceToFile(const juce::File& destWav) {
    stopReferenceCapture();
    const int count = std::min(captureSampleCount_.load(std::memory_order_relaxed), static_cast<int>(captureRing_.size()));
    if (count <= 0) return false;
    destWav.getParentDirectory().createDirectory();
    if (destWav.existsAsFile()) destWav.deleteFile();

    juce::WavAudioFormat wavFmt;
    std::unique_ptr<juce::OutputStream> stream(destWav.createOutputStream());
    if (stream == nullptr) return false;
    const double sr = getSampleRate() > 1000.0 ? getSampleRate() : 48000.0;
    const auto opts = juce::AudioFormatWriterOptions{}
                          .withSampleRate(sr)
                          .withNumChannels(1)
                          .withBitsPerSample(16);
    auto writer = wavFmt.createWriterFor(stream, opts);
    if (writer == nullptr) return false;

    juce::AudioBuffer<float> buf(1, count);
    std::copy_n(captureRing_.data(), count, buf.getWritePointer(0));
    return writer->writeFromAudioSampleBuffer(buf, 0, count);
}

bool RobovoxAudioProcessor::loadReferenceSliceFile(const juce::File& wavFile) {
    if (!wavFile.existsAsFile()) return false;
    juce::AudioFormatManager mgr;
    mgr.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader(mgr.createReaderFor(wavFile));
    if (reader == nullptr || reader->lengthInSamples <= 0) return false;

    const int srcLen = static_cast<int>(std::min<juce::int64>(reader->lengthInSamples, 48000 * 30));
    juce::AudioBuffer<float> raw(static_cast<int>(reader->numChannels), srcLen);
    if (!reader->read(&raw, 0, srcLen, 0, true, true)) return false;

    const double targetSr = getSampleRate() > 1000.0 ? getSampleRate() : 48000.0;
    const double ratio = reader->sampleRate / targetSr;
    const int dstLen = std::max(1, static_cast<int>(std::floor(static_cast<double>(srcLen) / ratio)));
    const int backIdx = 1 - activeRefBuf_.load(std::memory_order_relaxed);
    auto& dst = refSliceBufs_[static_cast<std::size_t>(backIdx)];
    dst.resize(static_cast<std::size_t>(dstLen));
    const float chScale = 1.0f / static_cast<float>(std::max(1, raw.getNumChannels()));
    for (int i = 0; i < dstLen; ++i) {
        const double srcPos = static_cast<double>(i) * ratio;
        const int i0 = std::clamp(static_cast<int>(srcPos), 0, srcLen - 1);
        const int i1 = std::min(i0 + 1, srcLen - 1);
        const float frac = static_cast<float>(srcPos - static_cast<double>(i0));
        float s = 0.0f;
        for (int ch = 0; ch < raw.getNumChannels(); ++ch) {
            s += (raw.getSample(ch, i0) * (1.0f - frac) + raw.getSample(ch, i1) * frac) * chScale;
        }
        dst[static_cast<std::size_t>(i)] = s;
    }
    refSliceLens_[static_cast<std::size_t>(backIdx)] = dstLen;
    activeRefBuf_.store(backIdx, std::memory_order_release);
    refPlayheadLen_.store(dstLen, std::memory_order_relaxed);
    refPlayheadPos_.store(0, std::memory_order_relaxed);
    refReadPos_ = 0;
    hasRefSlice_.store(true, std::memory_order_relaxed);
    return true;
}

bool RobovoxAudioProcessor::loadReferenceSliceRange(const juce::File& audioFile, double startSec, double durationSec,
                                                    float targetLufs) {
    if (!audioFile.existsAsFile()) return false;
    juce::AudioFormatManager mgr;
    mgr.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader(mgr.createReaderFor(audioFile));
    if (reader == nullptr || reader->lengthInSamples <= 0 || reader->sampleRate <= 1.0) return false;

    const double clampedStartSec = std::max(0.0, startSec);
    const double clampedDurSec = std::clamp(durationSec, 0.25, 30.0);
    const juce::int64 startSample =
        std::clamp<juce::int64>(static_cast<juce::int64>(std::floor(clampedStartSec * reader->sampleRate)),
                                0, std::max<juce::int64>(0, reader->lengthInSamples - 1));
    const juce::int64 maxAvail = std::max<juce::int64>(1, reader->lengthInSamples - startSample);
    const int srcLen = static_cast<int>(std::min<juce::int64>(
        maxAvail, std::max<juce::int64>(1, static_cast<juce::int64>(std::round(clampedDurSec * reader->sampleRate)))));

    juce::AudioBuffer<float> raw(static_cast<int>(reader->numChannels), srcLen);
    if (!reader->read(&raw, 0, srcLen, startSample, true, true)) return false;

    const double targetSr = getSampleRate() > 1000.0 ? getSampleRate() : 48000.0;
    const double ratio = reader->sampleRate / targetSr;
    const int dstLen = std::max(1, static_cast<int>(std::floor(static_cast<double>(srcLen) / ratio)));
    const int backIdx = 1 - activeRefBuf_.load(std::memory_order_relaxed);
    auto& dst = refSliceBufs_[static_cast<std::size_t>(backIdx)];
    dst.resize(static_cast<std::size_t>(dstLen));

    const float chScale = 1.0f / static_cast<float>(std::max(1, raw.getNumChannels()));
    double sumSq = 0.0;
    for (int i = 0; i < dstLen; ++i) {
        const double srcPos = static_cast<double>(i) * ratio;
        const int i0 = std::clamp(static_cast<int>(srcPos), 0, srcLen - 1);
        const int i1 = std::min(i0 + 1, srcLen - 1);
        const float frac = static_cast<float>(srcPos - static_cast<double>(i0));
        float s = 0.0f;
        for (int ch = 0; ch < raw.getNumChannels(); ++ch) {
            s += (raw.getSample(ch, i0) * (1.0f - frac) + raw.getSample(ch, i1) * frac) * chScale;
        }
        dst[static_cast<std::size_t>(i)] = s;
        sumSq += static_cast<double>(s) * static_cast<double>(s);
    }

    const double rms = std::sqrt(sumSq / static_cast<double>(dstLen));
    if (rms > 1.0e-6) {
        const float curDb = static_cast<float>(20.0 * std::log10(rms));
        const float gain = std::min(15.85f, juce::Decibels::decibelsToGain(targetLufs - curDb));
        for (float& s : dst) {
            s = std::clamp(s * gain, -0.98f, 0.98f);
        }
    }

    refSliceLens_[static_cast<std::size_t>(backIdx)] = dstLen;
    activeRefBuf_.store(backIdx, std::memory_order_release);
    refPlayheadLen_.store(dstLen, std::memory_order_relaxed);
    refPlayheadPos_.store(0, std::memory_order_relaxed);
    refReadPos_ = 0;
    hasRefSlice_.store(true, std::memory_order_relaxed);
    return true;
}

void RobovoxAudioProcessor::clearReferenceSlice() noexcept {
    auditionRef_.store(false, std::memory_order_relaxed);
    hasRefSlice_.store(false, std::memory_order_relaxed);
    refPlayheadPos_.store(0, std::memory_order_relaxed);
    refPlayheadLen_.store(0, std::memory_order_relaxed);
}

void RobovoxAudioProcessor::setAuditioningReference(bool on) noexcept {
    if (on && !hasRefSlice_.load(std::memory_order_relaxed)) {
        auditionRef_.store(false, std::memory_order_relaxed);
        return;
    }
    if (on) {
        refReadPos_ = 0;
        refPlayheadPos_.store(0, std::memory_order_relaxed);
    }
    auditionRef_.store(on, std::memory_order_relaxed);
}

float RobovoxAudioProcessor::referencePlayhead01() const noexcept {
    const int len = refPlayheadLen_.load(std::memory_order_relaxed);
    if (!hasRefSlice_.load(std::memory_order_relaxed) || len <= 0) return 0.0f;
    const int pos = refPlayheadPos_.load(std::memory_order_relaxed);
    return std::clamp(static_cast<float>(pos % len) / static_cast<float>(len), 0.0f, 1.0f);
}

namespace {

constexpr std::array<std::array<int, 5>, 4> kAuditionChords{{
    {{53, 56, 60, 63, 67}},  // Fm9
    {{49, 53, 56, 60, 0}},   // DbMaj7
    {{44, 56, 60, 63, 67}},  // AbMaj7
    {{51, 55, 58, 60, 0}}    // Eb6
}};
constexpr std::array<int, 4> kAuditionChordSizes{{5, 4, 5, 4}};

juce::File defaultProfilerDirectory() {
    const auto appData = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory);
#if JUCE_MAC
    return appData.getChildFile("Application Support/Jarvis Lab/ROBOVOX-64/profiler");
#else
    return appData.getChildFile("Jarvis Lab/ROBOVOX-64/profiler");
#endif
}

juce::File findAuditionAssetFile(const juce::String& relativeSubpath) {
    const auto appSup = defaultProfilerDirectory().getChildFile("audition");
#if JUCE_MAC
    const auto userPresets = juce::File::getSpecialLocation(juce::File::userHomeDirectory)
                                 .getChildFile("Library/Audio/Presets/Jarvis Lab/ROBOVOX-64/audition");
#elif JUCE_WINDOWS
    const auto userPresets = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
                                 .getChildFile("Jarvis Lab/ROBOVOX-64/Presets/audition");
#else
    const auto userPresets = juce::File::getSpecialLocation(juce::File::userHomeDirectory)
                                 .getChildFile(".local/share/ROBOVOX-64/audition");
#endif
    for (const auto& dir : {appSup, userPresets}) {
        const auto cand = dir.getChildFile(relativeSubpath);
        if (cand.existsAsFile()) return cand;
    }

    const std::array<juce::File, 3> roots{{
        juce::File::getSpecialLocation(juce::File::currentExecutableFile).getParentDirectory(),
        juce::File::getSpecialLocation(juce::File::currentApplicationFile).getParentDirectory(),
        juce::File::getCurrentWorkingDirectory()
    }};
    for (const auto& root : roots) {
        auto dir = root;
        for (int depth = 0; depth < 7 && dir.exists(); ++depth) {
            const auto cand = dir.getChildFile("presets/audition").getChildFile(relativeSubpath);
            if (cand.existsAsFile()) return cand;
            const auto parent = dir.getParentDirectory();
            if (parent == dir) break;
            dir = parent;
        }
    }
    return {};
}

juce::File findFixtureVoiceWav() {
    const std::array<juce::File, 3> roots{{
        juce::File::getSpecialLocation(juce::File::currentExecutableFile).getParentDirectory(),
        juce::File::getSpecialLocation(juce::File::currentApplicationFile).getParentDirectory(),
        juce::File::getCurrentWorkingDirectory()
    }};
    for (const auto& root : roots) {
        auto dir = root;
        for (int depth = 0; depth < 7 && dir.exists(); ++depth) {
            const auto cand = dir.getChildFile("tests/fixtures/voice.wav");
            if (cand.existsAsFile()) return cand;
            const auto parent = dir.getParentDirectory();
            if (parent == dir) break;
            dir = parent;
        }
    }
    return {};
}

}  // namespace

void RobovoxAudioProcessor::synthesizeAuditionFallback(double sampleRate) {
    const double sr = std::max(8000.0, sampleRate);
    const int len = std::max(1, static_cast<int>(std::round(3.2 * sr)));
    static constexpr std::array<float, 6> kSyllableHz{{220.0f, 277.18f, 329.63f, 293.66f, 246.94f, 220.0f}};
    std::vector<float> synth(static_cast<std::size_t>(len), 0.0f);
    double phase = 0.0;
    double sumSq = 0.0;
    for (int i = 0; i < len; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(sr);
        const int syl = std::min(5, static_cast<int>(t / 0.52f));
        const float localT = t - static_cast<float>(syl) * 0.52f;
        const float env = (localT < 0.44f)
                              ? std::sin(juce::MathConstants<float>::pi * std::clamp(localT / 0.44f, 0.0f, 1.0f))
                              : 0.0f;
        const float f0 = kSyllableHz[static_cast<std::size_t>(syl)];
        phase += static_cast<double>(f0) / sr;
        if (phase >= 1.0) phase -= 1.0;
        const float p = static_cast<float>(phase);
        const float glottal = 0.6f * std::sin(2.0f * juce::MathConstants<float>::pi * p)
                            + 0.3f * std::sin(4.0f * juce::MathConstants<float>::pi * p)
                            + 0.15f * std::sin(6.0f * juce::MathConstants<float>::pi * p);
        const float s = glottal * env * 0.25f;
        synth[static_cast<std::size_t>(i)] = s;
        sumSq += static_cast<double>(s) * static_cast<double>(s);
    }
    const double rms = std::sqrt(sumSq / static_cast<double>(len));
    if (rms > 1.0e-6) {
        const float gain = juce::Decibels::decibelsToGain(-18.0f) / static_cast<float>(rms);
        for (float& s : synth) s = std::clamp(s * gain, -0.98f, 0.98f);
    }
    auditionBufs_[0] = synth;
    auditionBufs_[1] = std::move(synth);
    auditionLens_[0] = len;
    auditionLens_[1] = len;
    activeAuditionBuf_.store(0, std::memory_order_release);
    auditionPlayheadLen_.store(len, std::memory_order_relaxed);
    auditionPlayheadPos_.store(0, std::memory_order_relaxed);
}

bool RobovoxAudioProcessor::hasMyVoiceCalibrationWav() const {
    const auto calInCache = refCacheDirectory().getChildFile("_my_voice_calibration.wav");
    if (calInCache.existsAsFile()) return true;
    const auto calInProf = defaultProfilerDirectory().getChildFile("_my_voice_calibration.wav");
    return calInProf.existsAsFile();
}

bool RobovoxAudioProcessor::loadAuditionPhraseOnMessageThread(AuditionPhrase phrase) {
    juce::File wavFile;
    if (phrase == AuditionPhrase::MyVoice3s) {
        const auto calInCache = refCacheDirectory().getChildFile("_my_voice_calibration.wav");
        const auto calInProf = defaultProfilerDirectory().getChildFile("_my_voice_calibration.wav");
        if (calInCache.existsAsFile()) wavFile = calInCache;
        else if (calInProf.existsAsFile()) wavFile = calInProf;
    } else if (phrase == AuditionPhrase::JapaneseTalk) {
        wavFile = findAuditionAssetFile("02_ja_vocal_phrase.wav");
    } else if (phrase == AuditionPhrase::MelodicSing) {
        wavFile = findAuditionAssetFile("03_melodic_sing_phrase.wav");
    }
    if (!wavFile.existsAsFile()) wavFile = findAuditionAssetFile("01_en_robot_phrase.wav");
    if (!wavFile.existsAsFile()) wavFile = findFixtureVoiceWav();
    if (!wavFile.existsAsFile()) return false;

    juce::AudioFormatManager mgr;
    mgr.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader(mgr.createReaderFor(wavFile));
    if (reader == nullptr || reader->lengthInSamples <= 0 || reader->sampleRate <= 1.0) return false;

    const int srcLen = static_cast<int>(std::min<juce::int64>(reader->lengthInSamples, 48000 * 15));
    juce::AudioBuffer<float> raw(static_cast<int>(reader->numChannels), srcLen);
    if (!reader->read(&raw, 0, srcLen, 0, true, true)) return false;

    const double targetSr = getSampleRate() > 1000.0 ? getSampleRate() : 48000.0;
    const double ratio = reader->sampleRate / targetSr;
    const int dstLen = std::max(1, static_cast<int>(std::floor(static_cast<double>(srcLen) / ratio)));
    const int backIdx = 1 - activeAuditionBuf_.load(std::memory_order_relaxed);
    auto& dst = auditionBufs_[static_cast<std::size_t>(backIdx)];
    dst.resize(static_cast<std::size_t>(dstLen));

    const float chScale = 1.0f / static_cast<float>(std::max(1, raw.getNumChannels()));
    double sumSq = 0.0;
    for (int i = 0; i < dstLen; ++i) {
        const double srcPos = static_cast<double>(i) * ratio;
        const int i0 = std::clamp(static_cast<int>(srcPos), 0, srcLen - 1);
        const int i1 = std::min(i0 + 1, srcLen - 1);
        const float frac = static_cast<float>(srcPos - static_cast<double>(i0));
        float s = 0.0f;
        for (int ch = 0; ch < raw.getNumChannels(); ++ch) {
            s += (raw.getSample(ch, i0) * (1.0f - frac) + raw.getSample(ch, i1) * frac) * chScale;
        }
        dst[static_cast<std::size_t>(i)] = s;
        sumSq += static_cast<double>(s) * static_cast<double>(s);
    }
    const double rms = std::sqrt(sumSq / static_cast<double>(dstLen));
    if (rms > 1.0e-6) {
        const float curDb = static_cast<float>(20.0 * std::log10(rms));
        const float gain = std::min(15.85f, juce::Decibels::decibelsToGain(-18.0f - curDb));
        for (float& s : dst) s = std::clamp(s * gain, -0.98f, 0.98f);
    }
    auditionLens_[static_cast<std::size_t>(backIdx)] = dstLen;
    activeAuditionBuf_.store(backIdx, std::memory_order_release);
    auditionPlayheadLen_.store(dstLen, std::memory_order_relaxed);
    auditionPlayheadPos_.store(0, std::memory_order_relaxed);
    auditionReadPos_ = 0;
    return true;
}

void RobovoxAudioProcessor::setAuditioningPreset(bool on, bool oneShot) noexcept {
    auditionOneShot_.store(oneShot, std::memory_order_relaxed);
    if (on) {
        auditionReadPos_ = 0;
        auditionPlayheadPos_.store(0, std::memory_order_relaxed);
        auditionChordIndex_ = 0;
        auditionChordSampleCounter_ = 0;
    }
    auditionPreset_.store(on, std::memory_order_relaxed);
}

void RobovoxAudioProcessor::setAuditionDryCompare(bool dryOnly) noexcept {
    auditionDryCompare_.store(dryOnly, std::memory_order_relaxed);
}

void RobovoxAudioProcessor::setAuditionPhrase(AuditionPhrase phrase) {
    auditionPhrase_.store(static_cast<int>(phrase), std::memory_order_relaxed);
    loadAuditionPhraseOnMessageThread(phrase);
}

float RobovoxAudioProcessor::auditionPlayhead01() const noexcept {
    const int len = auditionPlayheadLen_.load(std::memory_order_relaxed);
    if (!auditionPreset_.load(std::memory_order_relaxed) || len <= 0) return 0.0f;
    const int pos = auditionPlayheadPos_.load(std::memory_order_relaxed);
    return std::clamp(static_cast<float>(pos % len) / static_cast<float>(len), 0.0f, 1.0f);
}

void RobovoxAudioProcessor::releaseInjectedAuditionChord() noexcept {
    if (!auditionChordActive_) return;
    const int count = kAuditionChordSizes[static_cast<std::size_t>(auditionChordIndex_)];
    const auto& notes = kAuditionChords[static_cast<std::size_t>(auditionChordIndex_)];
    for (int i = 0; i < count; ++i) {
        engine_.noteOff(notes[static_cast<std::size_t>(i)]);
    }
    auditionChordActive_ = false;
    auditionChordSampleCounter_ = 0;
}

void RobovoxAudioProcessor::updateAutoMidiChord(robovox::Mode mode, int numSamples) noexcept {
    const bool wantChord = auditionPreset_.load(std::memory_order_relaxed) &&
                           mode == robovox::Mode::Manual &&
                           extMidiHeldCount_ == 0;
    if (!wantChord) {
        releaseInjectedAuditionChord();
        return;
    }
    if (!auditionChordActive_) {
        auditionChordIndex_ = 0;
        auditionChordSampleCounter_ = 0;
        const int count = kAuditionChordSizes[0];
        for (int i = 0; i < count; ++i) {
            engine_.noteOn(kAuditionChords[0][static_cast<std::size_t>(i)], 0.85f);
        }
        auditionChordActive_ = true;
        return;
    }
    auditionChordSampleCounter_ += numSamples;
    if (auditionChordSampleCounter_ >= auditionChordStepSamples_) {
        auditionChordSampleCounter_ %= auditionChordStepSamples_;
        const int prevCount = kAuditionChordSizes[static_cast<std::size_t>(auditionChordIndex_)];
        for (int i = 0; i < prevCount; ++i) {
            engine_.noteOff(kAuditionChords[static_cast<std::size_t>(auditionChordIndex_)][static_cast<std::size_t>(i)]);
        }
        auditionChordIndex_ = (auditionChordIndex_ + 1) % 4;
        const int nextCount = kAuditionChordSizes[static_cast<std::size_t>(auditionChordIndex_)];
        for (int i = 0; i < nextCount; ++i) {
            engine_.noteOn(kAuditionChords[static_cast<std::size_t>(auditionChordIndex_)][static_cast<std::size_t>(i)], 0.85f);
        }
    }
}

robovox::RobovoxParams RobovoxAudioProcessor::readParams() const noexcept {
    robovox::RobovoxParams p;
    p.mode = raw_.mode->load(std::memory_order_relaxed) >= 0.5f ? robovox::Mode::Manual : robovox::Mode::Auto;
    p.character = raw_.character->load(std::memory_order_relaxed) >= 0.5f ? robovox::Character::Retro : robovox::Character::Modern;
    p.robot = raw_.robot->load(std::memory_order_relaxed);
    p.resonance = raw_.resonance->load(std::memory_order_relaxed);
    p.datarate = raw_.datarate->load(std::memory_order_relaxed);
    p.formant = raw_.formant->load(std::memory_order_relaxed);
    p.consonant = raw_.consonant->load(std::memory_order_relaxed);
    p.crush = raw_.crush->load(std::memory_order_relaxed);
    p.chorus = raw_.chorus->load(std::memory_order_relaxed);
    p.mix = raw_.mix->load(std::memory_order_relaxed);
    p.output = raw_.output->load(std::memory_order_relaxed);
    const int carrierIdx = raw_.carrier != nullptr ? juce::roundToInt(raw_.carrier->load(std::memory_order_relaxed)) : 0;
    p.carrier = static_cast<robovox::CarrierModel>(std::clamp(carrierIdx, 0, 7));
    return p;
}

void RobovoxAudioProcessor::handleMidi(const juce::MidiMessage& msg) noexcept {
    if (msg.isNoteOn(false)) {
        releaseInjectedAuditionChord();
        const int note = std::clamp(msg.getNoteNumber(), 0, 127);
        if (!extMidiHeld_[static_cast<std::size_t>(note)]) {
            extMidiHeld_[static_cast<std::size_t>(note)] = true;
            ++extMidiHeldCount_;
        }
        engine_.noteOn(msg.getNoteNumber(), msg.getFloatVelocity());
    } else if (msg.isNoteOff(true)) {  // includes note-on with velocity 0
        const int note = std::clamp(msg.getNoteNumber(), 0, 127);
        if (extMidiHeld_[static_cast<std::size_t>(note)]) {
            extMidiHeld_[static_cast<std::size_t>(note)] = false;
            extMidiHeldCount_ = std::max(0, extMidiHeldCount_ - 1);
        }
        engine_.noteOff(msg.getNoteNumber());
    } else if (msg.isAllNotesOff() || msg.isAllSoundOff()) {
        auditionChordActive_ = false;
        extMidiHeld_.fill(false);
        extMidiHeldCount_ = 0;
        engine_.allNotesOff();
    } else if (msg.isPitchWheel()) {
        const float semitones = (static_cast<float>(msg.getPitchWheelValue() - 8192) / 8192.0f) * 2.0f;
        engine_.pitchBend(semitones);
    } else if (msg.isControllerOfType(1)) {
        const float val01 = static_cast<float>(msg.getControllerValue()) / 127.0f;
        engine_.modWheel(val01);
    } else if (msg.isControllerOfType(64)) {
        const bool isDown = msg.getControllerValue() >= 64;
        engine_.sustain(isDown);
    } else {
        return;
    }
    midiEvents_.fetch_add(1u, std::memory_order_relaxed);
}

void RobovoxAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) {
    juce::ScopedNoDenormals noDenormals;
    const int numSamples = buffer.getNumSamples();
    if (numSamples <= 0) return;
    if (capacity_ <= 0) {
        buffer.clear();
        return;
    }
    engine_.setParams(readParams());
    syncEngineExtras();

    int cursor = 0;
    for (const auto metadata : midi) {
        const int position = std::clamp(metadata.samplePosition, 0, numSamples);
        renderSegment(buffer, cursor, position - cursor);
        cursor = std::max(cursor, position);
        handleMidi(metadata.getMessage());
    }
    renderSegment(buffer, cursor, numSamples - cursor);
}

void RobovoxAudioProcessor::renderSegment(juce::AudioBuffer<float>& buffer, int start, int length) noexcept {
    const auto mainInBuf = getBusBuffer(buffer, true, 0);
    const bool hasSc = isSidechainBusActive() && getBusBuffer(buffer, true, 1).getNumChannels() > 0;
    const auto scBuf = hasSc ? getBusBuffer(buffer, true, 1) : juce::AudioBuffer<float>();
    const auto currentMode = raw_.mode != nullptr && raw_.mode->load(std::memory_order_relaxed) >= 0.5f
                                 ? robovox::Mode::Manual
                                 : robovox::Mode::Auto;
    while (length > 0) {
        const int n = std::min(length, capacity_);
        sumBusToMono(mainInBuf, start, n, monoIn_);

        const bool wantAud = auditionPreset_.load(std::memory_order_relaxed);
        const bool audActive = wantAud || auditionPresetGain_ > 0.0f;
        if (audActive) {
            const int audIdx = activeAuditionBuf_.load(std::memory_order_acquire);
            const int audLen = auditionLens_[static_cast<std::size_t>(audIdx)];
            const auto& audBuf = auditionBufs_[static_cast<std::size_t>(audIdx)];
            const bool oneShot = auditionOneShot_.load(std::memory_order_relaxed);
            for (int i = 0; i < n; ++i) {
                const float targetG = auditionPreset_.load(std::memory_order_relaxed) ? 1.0f : 0.0f;
                if (auditionPresetGain_ < targetG) auditionPresetGain_ = std::min(targetG, auditionPresetGain_ + auditionXfadeStep_);
                else if (auditionPresetGain_ > targetG) auditionPresetGain_ = std::max(targetG, auditionPresetGain_ - auditionXfadeStep_);

                float audSample = 0.0f;
                if (audLen > 0) {
                    audSample = audBuf[static_cast<std::size_t>(auditionReadPos_ % audLen)];
                    ++auditionReadPos_;
                    if (auditionReadPos_ >= audLen) {
                        auditionReadPos_ = 0;
                        if (oneShot && auditionPreset_.load(std::memory_order_relaxed)) {
                            auditionPreset_.store(false, std::memory_order_relaxed);
                        }
                    }
                }
                const auto k = static_cast<std::size_t>(i);
                monoIn_[k] = (1.0f - auditionPresetGain_) * monoIn_[k] + auditionPresetGain_ * audSample;
            }
            if (audLen > 0) {
                auditionPlayheadLen_.store(audLen, std::memory_order_relaxed);
                auditionPlayheadPos_.store(auditionReadPos_, std::memory_order_relaxed);
            }
            updateAutoMidiChord(currentMode, n);
        } else if (auditionChordActive_) {
            releaseInjectedAuditionChord();
        }

        bool useSidechain = false;
        if (hasSc) {
            sumBusToMono(scBuf, start, n, sidechainIn_);
            float scPeak = 0.0f;
            for (int i = 0; i < n; ++i) {
                scPeak = std::max(scPeak, std::fabs(sidechainIn_[static_cast<std::size_t>(i)]));
            }
            if (scPeak > 1.0e-6f) {
                sidechainHoldSamples_ = static_cast<int>(0.5 * std::max(8000.0, getSampleRate()));
                useSidechain = true;
            } else if (sidechainHoldSamples_ > 0) {
                sidechainHoldSamples_ = std::max(0, sidechainHoldSamples_ - n);
                useSidechain = true;
            }
        }
        if (useSidechain) {
            engine_.processWithSidechain(monoIn_.data(), sidechainIn_.data(), wetL_.data(), wetR_.data(), n);
        } else {
            engine_.process(monoIn_.data(), wetL_.data(), wetR_.data(), n);
        }
        if (audActive && auditionDryCompare_.load(std::memory_order_relaxed)) {
            for (int i = 0; i < n; ++i) {
                const auto k = static_cast<std::size_t>(i);
                wetL_[k] = monoIn_[k];
                wetR_[k] = monoIn_[k];
            }
        }
        if (capturingRef_.load(std::memory_order_relaxed) && !captureRing_.empty()) {
            const auto& capSrc = useSidechain ? sidechainIn_ : monoIn_;
            const int capLimit = std::clamp(captureMaxSamples_.load(std::memory_order_relaxed), 1,
                                            static_cast<int>(captureRing_.size()));
            for (int i = 0; i < n; ++i) {
                if (captureWritePos_ >= capLimit) {
                    capturingRef_.store(false, std::memory_order_relaxed);
                    break;
                }
                captureRing_[static_cast<std::size_t>(captureWritePos_++)] = capSrc[static_cast<std::size_t>(i)];
            }
            captureSampleCount_.store(captureWritePos_, std::memory_order_relaxed);
        }
        writeOutput(buffer, start, n);
        start += n;
        length -= n;
    }
}

void RobovoxAudioProcessor::sumBusToMono(const juce::AudioBuffer<float>& busBuf, int start, int length,
                                         std::vector<float>& dst) noexcept {
    const int channels = busBuf.getNumChannels();
    std::fill_n(dst.begin(), length, 0.0f);
    if (channels <= 0) return;
    const float scale = 1.0f / static_cast<float>(channels);
    for (int ch = 0; ch < channels; ++ch) {
        const float* src = busBuf.getReadPointer(ch, start);
        for (int i = 0; i < length; ++i) dst[static_cast<std::size_t>(i)] += src[i] * scale;
    }
}

void RobovoxAudioProcessor::writeOutput(juce::AudioBuffer<float>& buffer, int start, int length) noexcept {
    const bool wantRef = auditionRef_.load(std::memory_order_relaxed) && hasRefSlice_.load(std::memory_order_relaxed);
    const int bufIdx = activeRefBuf_.load(std::memory_order_acquire);
    const int refLen = refSliceLens_[static_cast<std::size_t>(bufIdx)];
    const auto& refBuf = refSliceBufs_[static_cast<std::size_t>(bufIdx)];
    const float targetGain = (wantRef && refLen > 0) ? 1.0f : 0.0f;

    if (refAuditionGain_ > 0.0f || targetGain > 0.0f) {
        for (int i = 0; i < length; ++i) {
            if (refAuditionGain_ < targetGain) refAuditionGain_ = std::min(targetGain, refAuditionGain_ + refXfadeStep_);
            else if (refAuditionGain_ > targetGain) refAuditionGain_ = std::max(targetGain, refAuditionGain_ - refXfadeStep_);
            float refSample = 0.0f;
            if (refLen > 0) {
                refSample = refBuf[static_cast<std::size_t>(refReadPos_ % refLen)];
                refReadPos_ = (refReadPos_ + 1) % refLen;
            }
            const auto k = static_cast<std::size_t>(i);
            const float g = refAuditionGain_;
            wetL_[k] = (1.0f - g) * wetL_[k] + g * refSample;
            wetR_[k] = (1.0f - g) * wetR_[k] + g * refSample;
        }
        if (refLen > 0) {
            refPlayheadLen_.store(refLen, std::memory_order_relaxed);
            refPlayheadPos_.store(refReadPos_, std::memory_order_relaxed);
        }
    }

    auto outBuf = getBusBuffer(buffer, false, 0);
    const int channels = outBuf.getNumChannels();
    if (channels == 1) {
        float* dst = outBuf.getWritePointer(0, start);
        for (int i = 0; i < length; ++i) {
            const auto k = static_cast<std::size_t>(i);
            dst[i] = 0.5f * (wetL_[k] + wetR_[k]);
        }
        return;
    }
    if (channels >= 2) {
        std::copy_n(wetL_.begin(), length, outBuf.getWritePointer(0, start));
        std::copy_n(wetR_.begin(), length, outBuf.getWritePointer(1, start));
    }
    for (int ch = 2; ch < channels; ++ch) outBuf.clear(ch, start, length);
}

juce::AudioProcessorEditor* RobovoxAudioProcessor::createEditor() { return new RobovoxAudioProcessorEditor(*this); }

void RobovoxAudioProcessor::resetV3ExtrasToDefault() noexcept {
    activeUserVariant_.store(0, std::memory_order_relaxed);
    activeScaleId_.store(static_cast<int>(robovox::ScaleId::AutoLegacy), std::memory_order_relaxed);
    activeRootPc_.store(0, std::memory_order_relaxed);
    activeScaleMask12_.store(0, std::memory_order_relaxed);
    activeTargetMedianMidi_.store(0.0f, std::memory_order_relaxed);
    activeOctaveGravity_.store(0.0f, std::memory_order_relaxed);
    activeRetuneMs_.store(-1.0f, std::memory_order_relaxed);
    activeFormantPreserve_.store(false, std::memory_order_relaxed);
    activeAutoChordMode_.store(0, std::memory_order_relaxed);
    activeChordIntervalCount_.store(3, std::memory_order_relaxed);
    activeDualEnabled_.store(false, std::memory_order_relaxed);
    activeDualEngine_.store(0, std::memory_order_relaxed);
    activeDualCarrier_.store(3, std::memory_order_relaxed);
    activeDualBlend_.store(0.0f, std::memory_order_relaxed);
    for (auto& eq : activeResidualEq16_) eq.store(0.0f, std::memory_order_relaxed);
    for (auto& tb : activeTargetBandEnv16_) tb.store(-60.0f, std::memory_order_relaxed);
    hasTargetBandEnv_.store(false, std::memory_order_relaxed);
    activeLoudnessTrimDb_.store(0.0f, std::memory_order_relaxed);
    activeVoiceEngine_.store(0, std::memory_order_relaxed);
}

void RobovoxAudioProcessor::applyVariantToProcessor(const robovox::UserPresetVariant& variant,
                                                    const juce::String& refCacheSha) {
    activeScaleId_.store(static_cast<int>(variant.scale), std::memory_order_relaxed);
    activeRootPc_.store(variant.rootPc, std::memory_order_relaxed);
    activeScaleMask12_.store(static_cast<int>(variant.scaleMask12 & 0x0FFFu), std::memory_order_relaxed);
    activeTargetMedianMidi_.store(variant.targetMedianMidi, std::memory_order_relaxed);
    activeOctaveGravity_.store(variant.octaveGravity, std::memory_order_relaxed);
    activeRetuneMs_.store(variant.retuneSpeedMs, std::memory_order_relaxed);
    activeFormantPreserve_.store(variant.formantPreserve, std::memory_order_relaxed);
    activeAutoChordMode_.store(static_cast<int>(variant.autoChordMode), std::memory_order_relaxed);
    activeChordIntervalCount_.store(variant.chordIntervalCount, std::memory_order_relaxed);
    for (int k = 0; k < 4; ++k) {
        activeChordIntervals_[static_cast<std::size_t>(k)].store(variant.chordIntervals[static_cast<std::size_t>(k)],
                                                                 std::memory_order_relaxed);
    }
    activeDualEnabled_.store(variant.dualEngine.enabled, std::memory_order_relaxed);
    activeDualEngine_.store(static_cast<int>(variant.dualEngine.secondaryEngine), std::memory_order_relaxed);
    activeDualCarrier_.store(static_cast<int>(variant.dualEngine.secondaryCarrier), std::memory_order_relaxed);
    activeDualBlend_.store(variant.dualEngine.blend, std::memory_order_relaxed);
    for (int k = 0; k < 16; ++k) {
        activeResidualEq16_[static_cast<std::size_t>(k)].store(variant.residualEq16Db[static_cast<std::size_t>(k)],
                                                               std::memory_order_relaxed);
        activeTargetBandEnv16_[static_cast<std::size_t>(k)].store(variant.targetBandEnv16Db[static_cast<std::size_t>(k)],
                                                                  std::memory_order_relaxed);
    }
    hasTargetBandEnv_.store(variant.hasTargetBandEnv, std::memory_order_relaxed);
    activeLoudnessTrimDb_.store(variant.loudnessTrimDb, std::memory_order_relaxed);
    activeVoiceEngine_.store(static_cast<int>(variant.voiceEngine), std::memory_order_relaxed);

    if (refCacheSha.isNotEmpty()) {
        const auto cacheWav = refCacheDirectory().getChildFile(refCacheSha + ".wav");
        if (cacheWav.existsAsFile()) loadReferenceSliceFile(cacheWav);
        else clearReferenceSlice();
    } else {
        clearReferenceSlice();
    }
}

void RobovoxAudioProcessor::syncEngineExtras() noexcept {
    robovox::ScaleConfig scCfg;
    scCfg.scale = static_cast<robovox::ScaleId>(std::clamp(activeScaleId_.load(std::memory_order_relaxed), 0, 7));
    scCfg.rootPc = activeRootPc_.load(std::memory_order_relaxed);
    scCfg.customMask12 = static_cast<std::uint16_t>(activeScaleMask12_.load(std::memory_order_relaxed) & 0x0FFFu);
    scCfg.targetMedianMidi = activeTargetMedianMidi_.load(std::memory_order_relaxed);
    scCfg.octaveGravity = activeOctaveGravity_.load(std::memory_order_relaxed);
    engine_.setScaleOverride(scCfg);

    robovox::AutoChordConfig chCfg;
    chCfg.mode = static_cast<robovox::AutoChordMode>(std::clamp(activeAutoChordMode_.load(std::memory_order_relaxed), 0, 4));
    chCfg.customCount = std::clamp(activeChordIntervalCount_.load(std::memory_order_relaxed), 1, 4);
    for (int k = 0; k < 4; ++k) {
        chCfg.customIntervals[static_cast<std::size_t>(k)] = activeChordIntervals_[static_cast<std::size_t>(k)].load(std::memory_order_relaxed);
    }
    engine_.setAutoChordConfig(chCfg);

    robovox::DualEngineConfig dCfg;
    dCfg.enabled = activeDualEnabled_.load(std::memory_order_relaxed);
    dCfg.secondaryEngine = static_cast<robovox::VoiceEngineId>(std::clamp(activeDualEngine_.load(std::memory_order_relaxed), 0, 4));
    dCfg.secondaryCarrier = static_cast<robovox::CarrierModel>(std::clamp(activeDualCarrier_.load(std::memory_order_relaxed), 0, 7));
    dCfg.blend = activeDualBlend_.load(std::memory_order_relaxed);
    engine_.setDualEngineConfig(dCfg);

    engine_.setHardTuneOptions(activeRetuneMs_.load(std::memory_order_relaxed),
                               activeFormantPreserve_.load(std::memory_order_relaxed));

    std::array<float, 16> eq16{};
    for (int k = 0; k < 16; ++k) {
        eq16[static_cast<std::size_t>(k)] = activeResidualEq16_[static_cast<std::size_t>(k)].load(std::memory_order_relaxed);
    }
    engine_.setResidualEq16(eq16);

    engine_.setLoudnessTrimDb(activeLoudnessTrimDb_.load(std::memory_order_relaxed));
    engine_.setLowLatencyMode(lowLatencyMode_.load(std::memory_order_relaxed));
    const int rawEng = std::clamp(activeVoiceEngine_.load(std::memory_order_relaxed), 0, 4);
    engine_.setVoiceEngine(static_cast<robovox::VoiceEngineId>(rawEng));
    engine_.setHardwareCircuitOptions({
        hwVsmPauseGate_.load(std::memory_order_relaxed),
        hwHeilHpfHz_.load(std::memory_order_relaxed),
        hwKorgVactrolAsym_.load(std::memory_order_relaxed)
    });
}

void RobovoxAudioProcessor::applyParamsToApvts(const robovox::RobovoxParams& p) {
    auto setParam = [this](const char* id, float plainValue) {
        if (auto* param = apvts_.getParameter(id)) {
            param->setValueNotifyingHost(param->convertTo0to1(plainValue));
        }
    };

    namespace id = robovox::param;
    setParam(id::kMode, p.mode == robovox::Mode::Manual ? 1.0f : 0.0f);
    setParam(id::kCharacter, p.character == robovox::Character::Retro ? 1.0f : 0.0f);
    setParam(id::kRobot, p.robot);
    setParam(id::kResonance, p.resonance);
    setParam(id::kDatarate, p.datarate);
    setParam(id::kFormant, p.formant);
    setParam(id::kConsonant, p.consonant);
    setParam(id::kCrush, p.crush);
    setParam(id::kChorus, p.chorus);
    setParam(id::kMix, p.mix);
    setParam(id::kOutput, p.output);
    setParam(id::kCarrier, static_cast<float>(static_cast<int>(p.carrier)));
}

const robovox::UserPresetProfile* RobovoxAudioProcessor::activeUserProfile() const noexcept {
    const int idx = currentProgram_.load(std::memory_order_relaxed);
    const int userIdx = idx - robovox::kNumPresets;
    if (userIdx >= 0 && userIdx < userPresets_.count()) return &userPresets_.profile(userIdx);
    if (hasEmbeddedProfile_ && idx >= robovox::kNumPresets) return &embeddedProfile_;
    return nullptr;
}

const robovox::RobovoxParams& RobovoxAudioProcessor::activePresetParams() const noexcept {
    if (const auto* prof = activeUserProfile()) {
        const int vIdx = juce::jlimit(0, static_cast<int>(prof->variants.size()) - 1,
                                      activeUserVariant_.load(std::memory_order_relaxed));
        return prof->variants[static_cast<std::size_t>(vIdx)].params;
    }
    const int idx = std::clamp(currentProgram_.load(std::memory_order_relaxed), 0, robovox::kNumPresets - 1);
    return robovox::kPresets[static_cast<std::size_t>(idx)].params;
}

void RobovoxAudioProcessor::setCurrentProgram(int index) {
    const int total = std::max(robovox::kNumPresets, getNumPrograms());
    const int clamped = std::clamp(index, 0, total - 1);
    currentProgram_.store(clamped, std::memory_order_relaxed);
    hasEmbeddedProfile_ = false;

    if (clamped < robovox::kNumPresets) {
        resetV3ExtrasToDefault();
        clearReferenceSlice();
        applyParamsToApvts(robovox::kPresets[static_cast<std::size_t>(clamped)].params);
    } else {
        const auto& prof = userPresets_.profile(clamped - robovox::kNumPresets);
        const int vIdx = juce::jlimit(0, static_cast<int>(prof.variants.size()) - 1, prof.selectedVariant);
        activeUserVariant_.store(vIdx, std::memory_order_relaxed);
        const auto& variant = prof.variants[static_cast<std::size_t>(vIdx)];
        applyVariantToProcessor(variant, prof.localRefCacheSha256);
        applyParamsToApvts(variant.params);
    }

    engine_.setParams(readParams());
    syncEngineExtras();
    updateHostDisplay(ChangeDetails().withProgramChanged(true));
}

bool RobovoxAudioProcessor::selectUserVariant(int variantIndex) {
    const int idx = currentProgram_.load(std::memory_order_relaxed);
    const int userIdx = idx - robovox::kNumPresets;
    robovox::UserPresetProfile* profPtr = nullptr;
    if (userIdx >= 0 && userIdx < userPresets_.count()) profPtr = &userPresets_.profile(userIdx);
    else if (hasEmbeddedProfile_ && idx >= robovox::kNumPresets) profPtr = &embeddedProfile_;
    if (profPtr == nullptr) return false;

    const int clamped = juce::jlimit(0, static_cast<int>(profPtr->variants.size()) - 1, variantIndex);
    profPtr->selectedVariant = clamped;
    activeUserVariant_.store(clamped, std::memory_order_relaxed);
    const auto& variant = profPtr->variants[static_cast<std::size_t>(clamped)];
    applyVariantToProcessor(variant, profPtr->localRefCacheSha256);
    applyParamsToApvts(variant.params);
    engine_.setParams(readParams());
    syncEngineExtras();
    return true;
}

int RobovoxAudioProcessor::importUserProfile(const juce::File& file, juce::String& errorOut) {
    const int userIdx = userPresets_.importFile(file, errorOut);
    if (userIdx < 0) return -1;
    const int programIdx = robovox::kNumPresets + userIdx;
    setCurrentProgram(programIdx);
    return programIdx;
}

int RobovoxAudioProcessor::saveCurrentAsUserPreset(const juce::String& name, juce::String& errorOut) {
    const juce::String cleanName = name.trim().isNotEmpty() ? name.trim() : juce::String("USER CUSTOM");
    robovox::UserPresetProfile profile;
    profile.schemaVersion = 2;
    profile.id = robovox::UserPresetManager::sanitizeId(cleanName);
    profile.name = cleanName.startsWithIgnoreCase("USER:") ? cleanName : ("USER: " + cleanName);
    profile.shortName = cleanName.toUpperCase().substring(0, 14);
    profile.sourceTitle = "Saved from ROBOVOX-64";
    profile.selectedVariant = 0;

    if (const auto* activeProf = activeUserProfile()) {
        profile.localRefCacheSha256 = activeProf->localRefCacheSha256;
        if (activeProf->sourceTitle.isNotEmpty()) profile.sourceTitle = activeProf->sourceTitle;
        profile.sourceDurationSec = activeProf->sourceDurationSec;
        profile.sliceStartSec = activeProf->sliceStartSec;
        profile.sliceDurationSec = activeProf->sliceDurationSec;
    }

    robovox::UserPresetVariant v;
    v.label = "CLOSEST";
    v.params = readParams();
    v.engine = v.params.carrier;
    v.voiceEngine = voiceEngine();
    v.scale = static_cast<robovox::ScaleId>(std::clamp(activeScaleId_.load(std::memory_order_relaxed), 0, 7));
    v.rootPc = activeRootPc_.load(std::memory_order_relaxed);
    v.scaleMask12 = static_cast<std::uint16_t>(activeScaleMask12_.load(std::memory_order_relaxed) & 0x0FFFu);
    v.targetMedianMidi = activeTargetMedianMidi_.load(std::memory_order_relaxed);
    v.octaveGravity = activeOctaveGravity_.load(std::memory_order_relaxed);
    v.retuneSpeedMs = activeRetuneMs_.load(std::memory_order_relaxed);
    v.formantPreserve = activeFormantPreserve_.load(std::memory_order_relaxed);
    v.autoChordMode = static_cast<robovox::AutoChordMode>(std::clamp(activeAutoChordMode_.load(std::memory_order_relaxed), 0, 4));
    v.chordIntervalCount = std::clamp(activeChordIntervalCount_.load(std::memory_order_relaxed), 1, 4);
    for (int k = 0; k < 4; ++k) {
        v.chordIntervals[static_cast<std::size_t>(k)] = activeChordIntervals_[static_cast<std::size_t>(k)].load(std::memory_order_relaxed);
    }
    v.dualEngine.enabled = activeDualEnabled_.load(std::memory_order_relaxed);
    v.dualEngine.secondaryEngine = static_cast<robovox::VoiceEngineId>(std::clamp(activeDualEngine_.load(std::memory_order_relaxed), 0, 4));
    v.dualEngine.secondaryCarrier = static_cast<robovox::CarrierModel>(std::clamp(activeDualCarrier_.load(std::memory_order_relaxed), 0, 7));
    v.dualEngine.blend = activeDualBlend_.load(std::memory_order_relaxed);
    for (int k = 0; k < 16; ++k) {
        v.residualEq16Db[static_cast<std::size_t>(k)] = activeResidualEq16_[static_cast<std::size_t>(k)].load(std::memory_order_relaxed);
        v.targetBandEnv16Db[static_cast<std::size_t>(k)] = activeTargetBandEnv16_[static_cast<std::size_t>(k)].load(std::memory_order_relaxed);
    }
    v.hasTargetBandEnv = hasTargetBandEnv_.load(std::memory_order_relaxed);
    v.loudnessTrimDb = activeLoudnessTrimDb_.load(std::memory_order_relaxed);
    v.rationaleSummary = "User-tuned snapshot";
    profile.variants.push_back(std::move(v));

    const int userIdx = userPresets_.saveProfile(profile, errorOut);
    if (userIdx < 0) return -1;
    const int programIdx = robovox::kNumPresets + userIdx;
    setCurrentProgram(programIdx);
    return programIdx;
}

namespace {

bool paramsMatchPreset(const robovox::RobovoxParams& cur, const robovox::RobovoxParams& ref) noexcept {
    auto diff = [](float a, float b, float tol = 1.0e-3f) { return std::abs(a - b) > tol; };
    return cur.mode == ref.mode && cur.character == ref.character && cur.carrier == ref.carrier &&
           !diff(cur.robot, ref.robot) && !diff(cur.resonance, ref.resonance, 1.0e-2f) &&
           !diff(cur.datarate, ref.datarate, 0.2f) && !diff(cur.formant, ref.formant, 1.0e-2f) &&
           !diff(cur.consonant, ref.consonant) && !diff(cur.crush, ref.crush) &&
           !diff(cur.chorus, ref.chorus) && !diff(cur.mix, ref.mix) &&
           !diff(cur.output, ref.output, 1.0e-2f);
}

int matchPresetParams(const robovox::RobovoxParams& cur) noexcept {
    for (int i = 0; i < robovox::kNumPresets; ++i) {
        if (paramsMatchPreset(cur, robovox::kPresets[static_cast<std::size_t>(i)].params)) return i;
    }
    return 0;
}

}  // namespace

bool RobovoxAudioProcessor::isCurrentPresetModified() const noexcept {
    return !paramsMatchPreset(readParams(), activePresetParams());
}

const juce::String RobovoxAudioProcessor::getProgramName(int index) {
    if (index < 0) return {};
    if (index < robovox::kNumPresets) return robovox::kPresets[static_cast<std::size_t>(index)].name;
    const int userIdx = index - robovox::kNumPresets;
    if (userIdx >= 0 && userIdx < userPresets_.count()) return userPresets_.profile(userIdx).name;
    return {};
}

void RobovoxAudioProcessor::getStateInformation(juce::MemoryBlock& destData) {
    auto state = apvts_.copyState();
    const int total = std::max(robovox::kNumPresets, getNumPrograms());
    const int idx = std::clamp(currentProgram_.load(std::memory_order_relaxed), 0, total - 1);
    if (idx < robovox::kNumPresets) {
        state.setProperty("presetIndex", idx, nullptr);
        state.setProperty("presetId", robovox::kPresets[static_cast<std::size_t>(idx)].id, nullptr);
        state.setProperty("presetName", robovox::kPresets[static_cast<std::size_t>(idx)].name, nullptr);
    } else if (const auto* prof = activeUserProfile()) {
        state.setProperty("presetIndex", idx, nullptr);
        state.setProperty("presetId", prof->id, nullptr);
        state.setProperty("presetName", prof->name, nullptr);
        state.setProperty("userPresetId", prof->id, nullptr);
        state.setProperty("userVariantIndex", activeUserVariant_.load(std::memory_order_relaxed), nullptr);
        state.setProperty("embeddedProfileJson", robovox::UserPresetManager::serializeProfile(*prof), nullptr);
    }
    if (lowLatencyMode_.load(std::memory_order_relaxed)) {
        state.setProperty("lowLatencyMode", true, nullptr);
    }
    const int curEngine = activeVoiceEngine_.load(std::memory_order_relaxed);
    if (curEngine != 0) {
        state.setProperty("voiceEngineId", curEngine, nullptr);
    }
    const int scId = activeScaleId_.load(std::memory_order_relaxed);
    const int rtPc = activeRootPc_.load(std::memory_order_relaxed);
    const int chMd = activeAutoChordMode_.load(std::memory_order_relaxed);
    const bool duEn = activeDualEnabled_.load(std::memory_order_relaxed);
    if (idx < robovox::kNumPresets && (scId != 0 || rtPc != 0 || chMd != 0 || duEn)) {
        state.setProperty("v3ScaleId", scId, nullptr);
        state.setProperty("v3RootPc", rtPc, nullptr);
        state.setProperty("v3AutoChord", chMd, nullptr);
        state.setProperty("v3DualEnabled", duEn, nullptr);
        state.setProperty("v3DualCarrier", activeDualCarrier_.load(std::memory_order_relaxed), nullptr);
        state.setProperty("v3DualBlend", static_cast<double>(activeDualBlend_.load(std::memory_order_relaxed)), nullptr);
    }
    if (auto xml = state.createXml()) copyXmlToBinary(*xml, destData);
}

void RobovoxAudioProcessor::setStateInformation(const void* data, int sizeInBytes) {
    const auto xml = getXmlFromBinary(data, sizeInBytes);
    if (xml == nullptr || !xml->hasTagName(apvts_.state.getType())) return;
    auto tree = juce::ValueTree::fromXml(*xml);
    apvts_.replaceState(tree);
    const auto restored = readParams();

    userPresets_.reload();
    hasEmbeddedProfile_ = false;
    int resolvedIdx = -1;
    if (tree.hasProperty("userPresetId")) {
        const int uIdx = userPresets_.findById(tree.getProperty("userPresetId").toString());
        if (uIdx >= 0) {
            resolvedIdx = robovox::kNumPresets + uIdx;
            auto& prof = userPresets_.profile(uIdx);
            const int vIdx = juce::jlimit(0, static_cast<int>(prof.variants.size()) - 1,
                                          static_cast<int>(tree.getProperty("userVariantIndex", prof.selectedVariant)));
            prof.selectedVariant = vIdx;
            activeUserVariant_.store(vIdx, std::memory_order_relaxed);
            applyVariantToProcessor(prof.variants[static_cast<std::size_t>(vIdx)], prof.localRefCacheSha256);
        } else if (tree.hasProperty("embeddedProfileJson")) {
            juce::String err;
            if (robovox::UserPresetManager::parseProfileJsonText(tree.getProperty("embeddedProfileJson").toString(),
                                                                 embeddedProfile_, err) &&
                !embeddedProfile_.variants.empty()) {
                hasEmbeddedProfile_ = true;
                const int vIdx = juce::jlimit(0, static_cast<int>(embeddedProfile_.variants.size()) - 1,
                                              static_cast<int>(tree.getProperty("userVariantIndex", embeddedProfile_.selectedVariant)));
                embeddedProfile_.selectedVariant = vIdx;
                activeUserVariant_.store(vIdx, std::memory_order_relaxed);
                applyVariantToProcessor(embeddedProfile_.variants[static_cast<std::size_t>(vIdx)],
                                        embeddedProfile_.localRefCacheSha256);
                resolvedIdx = robovox::kNumPresets + userPresets_.count();
            }
        }
    }
    if (resolvedIdx < 0) {
        resetV3ExtrasToDefault();
        clearReferenceSlice();
        if (tree.hasProperty("presetId")) {
            resolvedIdx = robovox::findPresetIndex(tree.getProperty("presetId").toString().toStdString());
        }
        if (resolvedIdx < 0 && tree.hasProperty("presetIndex")) {
            resolvedIdx = static_cast<int>(tree.getProperty("presetIndex"));
        }
        if (resolvedIdx < 0) {
            resolvedIdx = matchPresetParams(restored);
        }
        if (tree.hasProperty("v3ScaleId")) activeScaleId_.store(static_cast<int>(tree.getProperty("v3ScaleId", 0)), std::memory_order_relaxed);
        if (tree.hasProperty("v3RootPc")) activeRootPc_.store(static_cast<int>(tree.getProperty("v3RootPc", 0)), std::memory_order_relaxed);
        if (tree.hasProperty("v3AutoChord")) activeAutoChordMode_.store(static_cast<int>(tree.getProperty("v3AutoChord", 0)), std::memory_order_relaxed);
        if (tree.hasProperty("v3DualEnabled")) activeDualEnabled_.store(static_cast<bool>(tree.getProperty("v3DualEnabled", false)), std::memory_order_relaxed);
        if (tree.hasProperty("v3DualCarrier")) activeDualCarrier_.store(static_cast<int>(tree.getProperty("v3DualCarrier", 3)), std::memory_order_relaxed);
        if (tree.hasProperty("v3DualBlend")) activeDualBlend_.store(static_cast<float>(static_cast<double>(tree.getProperty("v3DualBlend", 0.0))), std::memory_order_relaxed);
    }

    const int maxProg = std::max(robovox::kNumPresets, getNumPrograms() + (hasEmbeddedProfile_ ? 1 : 0));
    currentProgram_.store(std::clamp(resolvedIdx, 0, maxProg - 1), std::memory_order_relaxed);
    const bool restoredLowLat = static_cast<bool>(tree.getProperty("lowLatencyMode", false));
    lowLatencyMode_.store(restoredLowLat, std::memory_order_relaxed);
    if (tree.hasProperty("voiceEngineId")) {
        activeVoiceEngine_.store(std::clamp(static_cast<int>(tree.getProperty("voiceEngineId", 0)), 0, 4),
                                 std::memory_order_relaxed);
    }
    engine_.setParams(restored);
    syncEngineExtras();
    setLatencySamples(engine_.getLatencySamples());
    updateHostDisplay(ChangeDetails().withProgramChanged(true));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new RobovoxAudioProcessor(); }
