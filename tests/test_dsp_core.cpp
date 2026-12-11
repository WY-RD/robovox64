// ROBOVOX-64 DSP core tests (ctest). Usage: robovox_tests <case>|all
#include <cmath>
#include <cstdio>
#include <functional>
#include <memory>
#include <numbers>
#include <random>
#include <string>
#include <vector>

#include "../src/dsp/RobovoxEngine.h"
#include "../src/dsp/RobovoxPresets.h"

using namespace robovox;

namespace {

int g_failures = 0;
bool g_ranKorgTest = false;

void check(bool ok, const std::string& what) {
    std::printf("  [%s] %s\n", ok ? "ok" : "FAIL", what.c_str());
    if (!ok) ++g_failures;
}

float toDb(float v) { return 20.0f * std::log10(std::max(v, 1.0e-10f)); }

enum class Wave { Sine, Pulse, Saw };

std::vector<float> tone(Wave w, float hz, float fs, float seconds, float amp) {
    std::vector<float> x(static_cast<std::size_t>(seconds * fs));
    double phase = 0.0;
    for (float& s : x) {
        const double t = phase;
        if (w == Wave::Sine) s = static_cast<float>(std::sin(2.0 * std::numbers::pi * t));
        if (w == Wave::Pulse) s = t < 0.15 ? 1.0f : -0.176f;
        if (w == Wave::Saw) s = static_cast<float>(2.0 * t - 1.0);
        s *= amp;
        phase += hz / fs;
        phase -= std::floor(phase);
    }
    return x;
}

std::vector<float> noise(float fs, float seconds, float amp, unsigned seed) {
    std::mt19937 rng(seed);
    std::uniform_real_distribution<float> d(-amp, amp);
    std::vector<float> x(static_cast<std::size_t>(seconds * fs));
    for (float& s : x) s = d(rng);
    return x;
}

// Voice-like test signal: 130 Hz saw with syllable AM, plus noise bursts (consonants).
std::vector<float> pseudoVoice(float fs, float seconds) {
    std::vector<float> x = tone(Wave::Saw, 130.0f, fs, seconds, 1.0f);
    std::mt19937 rng(7);
    std::uniform_real_distribution<float> d(-1.0f, 1.0f);
    for (std::size_t i = 0; i < x.size(); ++i) {
        const float t = static_cast<float>(i) / fs;
        const float syl = std::fmod(t, 0.4f);
        const float voicedEnv = syl < 0.25f ? std::sin(kPi * syl / 0.25f) : 0.0f;
        const float burst = (syl > 0.28f && syl < 0.36f) ? 0.5f : 0.0f;
        x[i] = 0.25f * (x[i] * voicedEnv + burst * d(rng));
    }
    return x;
}

std::vector<float> renderEngine(const std::vector<float>& in, float fs, const RobovoxParams& p,
                                const std::vector<int>& blocks, std::vector<float>* right = nullptr,
                                const std::vector<int>& notes = {}) {
    auto e = std::make_unique<RobovoxEngine>();
    e->prepare(fs, 2048);
    e->setParams(p);
    for (int n : notes) e->noteOn(n, 1.0f);
    std::vector<float> l(in.size()), r(in.size());
    std::size_t pos = 0, bi = 0;
    while (pos < in.size()) {
        const int n = static_cast<int>(std::min<std::size_t>(static_cast<std::size_t>(blocks[bi++ % blocks.size()]),
                                                             in.size() - pos));
        e->process(in.data() + pos, l.data() + pos, r.data() + pos, n);
        pos += static_cast<std::size_t>(n);
    }
    if (right) *right = r;
    return l;
}

float peak(const std::vector<float>& x, std::size_t from = 0) {
    float p = 0.0f;
    for (std::size_t i = from; i < x.size(); ++i) p = std::max(p, std::fabs(x[i]));
    return p;
}

void testSvfStability() {
    for (float fs : {44100.0f, 192000.0f}) {
        CytomicSVF a, b;
        const auto x = noise(fs, 2.0f, 1.0f, 3);
        float maxAbs = 0.0f;
        bool finite = true;
        for (std::size_t i = 0; i < x.size(); ++i) {
            const float frac = static_cast<float>(i) / static_cast<float>(x.size());
            const float fc = 20.0f * std::pow(1000.0f, frac);  // 20 Hz -> 20 kHz
            const float fcWobble = fc * (1.0f + 0.5f * std::sin(0.05f * static_cast<float>(i)));
            a.setCoefficients(fcWobble, 18.0f, fs);
            b.setCoefficients(fcWobble, 18.0f, fs);
            const float y = b.bandpassNorm(a.bandpassNorm(x[i]));
            finite = finite && std::isfinite(y);
            maxAbs = std::max(maxAbs, std::fabs(y));
        }
        check(finite && maxAbs < 2.0f, "SVF Q18 fast sweep @" + std::to_string(int(fs)) + " max|y|=" +
                                           std::to_string(maxAbs));
    }
}

void testBandGain() {
    // (a) each normalized cascaded stage has unity peak gain at fc.
    const float fs = 48000.0f;
    for (float q : {3.0f, 10.0f, 18.0f}) {
        CascadedBandpass bp;
        bp.setCoefficients(1000.0f, q, fs);
        const auto x = tone(Wave::Sine, 1000.0f, fs, 0.5f, 1.0f);
        float p = 0.0f;
        for (std::size_t i = 0; i < x.size(); ++i) {
            const float y = bp.tick(x[i]);
            if (i > x.size() / 2) p = std::max(p, std::fabs(y));
        }
        check(std::fabs(toDb(p)) < 0.5f, "normalized BP peak gain Q" + std::to_string(int(q)) + " = " +
                                             std::to_string(toDb(p)) + " dB");
    }
    // (b) engine wet level for a -12 dBFS voice-like input stays near -6 dBFS across Q.
    const auto in = pseudoVoice(fs, 2.0f);
    float lo = 100.0f, hi = -100.0f;
    for (float q : {3.0f, 6.0f, 10.0f, 14.0f, 18.0f}) {
        RobovoxParams p;
        p.resonance = q;
        p.crush = 0.0f;
        p.chorus = 0.0f;
        p.consonant = 0.0f;
        const float db = toDb(peak(renderEngine(in, fs, p, {512}), 4800));
        lo = std::min(lo, db);
        hi = std::max(hi, db);
        check(db > -10.0f && db < -3.0f, "wet peak Q" + std::to_string(int(q)) + " = " + std::to_string(db) +
                                             " dBFS (target -6)");
    }
    check(hi - lo < 6.0f, "wet level spread across Q = " + std::to_string(hi - lo) + " dB");
}

void testPitchAccuracy() {
    for (float fs : {44100.0f, 96000.0f}) {
        for (Wave w : {Wave::Sine, Wave::Pulse}) {
            for (float hz : {100.0f, 220.0f, 440.0f}) {
                PitchDetector det;
                det.prepare(fs);
                for (float s : tone(w, hz, fs, 0.5f, 0.5f)) det.push(s);
                const auto& f = det.frame();
                const float err = std::fabs(f.f0Hz - hz) / hz;
                check(f.voiced && err < 0.03f, std::string(w == Wave::Sine ? "sine " : "pulse ") +
                                                   std::to_string(int(hz)) + " Hz @" + std::to_string(int(fs)) +
                                                   " -> " + std::to_string(f.f0Hz));
            }
        }
    }
}

void testVoicing() {
    const float fs = 48000.0f;
    PitchDetector det;
    det.prepare(fs);
    int frames = 0, voiced = 0, unvoiced = 0;
    for (float s : noise(fs, 1.0f, 0.3f, 11)) {
        if (!det.push(s)) continue;
        ++frames;
        voiced += det.frame().voiced ? 1 : 0;
        unvoiced += det.frame().unvoiced ? 1 : 0;
    }
    check(frames > 0 && voiced == 0 && unvoiced == frames, "noise -> unvoiced (" + std::to_string(voiced) +
                                                               " voiced of " + std::to_string(frames) + ")");
    det.prepare(fs);
    for (float s : tone(Wave::Saw, 150.0f, fs, 0.5f, 0.3f)) det.push(s);
    check(det.frame().voiced, "150 Hz saw -> voiced");
    det.prepare(fs);
    for (int i = 0; i < 24000; ++i) det.push(0.0f);
    check(!det.frame().speech && !det.frame().unvoiced, "silence -> not speech, not unvoiced");
}

void testBlockInvariance() {
    const float fs = 48000.0f;
    const auto in = pseudoVoice(fs, 0.75f);
    for (Mode m : {Mode::Auto, Mode::Manual}) {
        RobovoxParams p;
        p.mode = m;
        const std::vector<int> notes = m == Mode::Manual ? std::vector<int>{53, 56, 60} : std::vector<int>{};
        std::vector<float> r1, r2, r3, r4;
        const auto a = renderEngine(in, fs, p, {2048}, &r1, notes);
        const auto b = renderEngine(in, fs, p, {64}, &r2, notes);
        const auto c = renderEngine(in, fs, p, {1}, &r3, notes);
        const auto d = renderEngine(in, fs, p, {1, 7, 333, 1024, 2, 129}, &r4, notes);
        float diff = 0.0f;
        for (std::size_t i = 0; i < a.size(); ++i) {
            diff = std::max({diff, std::fabs(a[i] - b[i]), std::fabs(a[i] - c[i]), std::fabs(a[i] - d[i]),
                             std::fabs(r1[i] - r3[i]), std::fabs(r1[i] - r4[i])});
        }
        check(diff < 1.0e-5f, std::string(m == Mode::Auto ? "auto" : "manual") +
                                  " block-size invariance max diff = " + std::to_string(diff));
    }
}

void testManualSilence() {
    const float fs = 48000.0f;
    const auto in = pseudoVoice(fs, 1.0f);
    RobovoxParams p;
    p.mode = Mode::Manual;
    p.consonant = 0.0f;
    const float silent = peak(renderEngine(in, fs, p, {256}), 4800);  // after 10 ms param smoothing
    const float playing = peak(renderEngine(in, fs, p, {256}, nullptr, {53, 56, 60}));
    check(silent < 1.0e-4f, "manual, no notes -> silent wet (peak " + std::to_string(toDb(silent)) + " dBFS)");
    check(playing > 0.05f, "manual, Fm held -> audible (peak " + std::to_string(toDb(playing)) + " dBFS)");
}

void testNoNaN() {
    bool finite = true;
    float maxAbs = 0.0f;
    for (float fs : {44100.0f, 192000.0f}) {
        auto e = std::make_unique<RobovoxEngine>();
        e->prepare(fs, 1);
        std::mt19937 rng(5);
        std::uniform_real_distribution<float> u(0.0f, 1.0f);
        auto x = noise(fs, 0.5f, 1.0f, 9);
        for (std::size_t i = x.size() / 3; i < x.size() / 2; ++i) x[i] = 1.0f;  // DC slab
        std::vector<float> l(x.size()), r(x.size());
        for (std::size_t i = 0; i < x.size(); ++i) {
            if (i % 4096 == 0) {
                RobovoxParams p;
                p.mode = u(rng) > 0.5f ? Mode::Manual : Mode::Auto;
                p.robot = u(rng);
                p.resonance = 3.0f + 15.0f * u(rng);
                p.datarate = 10.0f + 190.0f * u(rng);
                p.formant = -12.0f + 24.0f * u(rng);
                p.crush = u(rng);
                p.chorus = u(rng);
                p.output = 12.0f;
                e->setParams(p);
                e->noteOn(static_cast<int>(u(rng) * 127.0f), 1.0f);
            }
            e->process(&x[i], &l[i], &r[i], 1);
            finite = finite && std::isfinite(l[i]) && std::isfinite(r[i]);
            maxAbs = std::max({maxAbs, std::fabs(l[i]), std::fabs(r[i])});
        }
    }
    check(finite && maxAbs <= 1.0f, "no NaN/Inf under random params, |out| <= 1 (max " +
                                        std::to_string(maxAbs) + ")");
}

void testLatency() {
    // L = decim * (window + tauMax - window/2 + hop/2) + decim * hop (3-tap median), see PitchDetector.
    const std::vector<std::pair<float, int>> expected = {{44100.0f, 1632}, {48000.0f, 1696}, {96000.0f, 3392}};
    for (const auto& [fs, samples] : expected) {
        auto e = std::make_unique<RobovoxEngine>();
        e->prepare(fs, 512);
        const int l = e->getLatencySamples();
        check(l == samples, "latency @" + std::to_string(int(fs)) + " = " + std::to_string(l) + " samples (" +
                                std::to_string(1000.0f * static_cast<float>(l) / fs) + " ms)");
    }
}

int fricativeFrames(const std::vector<float>& x, float fs) {
    FricativeDetector det;
    det.prepare(fs);
    int active = 0;
    for (std::size_t i = 0; i < x.size(); ++i) {
        det.push(x[i]);
        active += (i % 240 == 0 && det.active()) ? 1 : 0;
    }
    return active;
}

void testFricative() {
    const float fs = 48000.0f;
    const int noiseFrames = fricativeFrames(noise(fs, 0.5f, 0.3f, 13), fs);
    const int sawFrames = fricativeFrames(tone(Wave::Saw, 150.0f, fs, 0.5f, 0.3f), fs);
    const int silentFrames = fricativeFrames(std::vector<float>(24000, 0.0f), fs);
    const int quietFrames = fricativeFrames(noise(fs, 0.5f, 0.001f, 17), fs);  // -63 dBFS: below speech gate
    check(noiseFrames >= 95, "white noise -> fricative (" + std::to_string(noiseFrames) + " of 100 frames)");
    check(sawFrames == 0, "150 Hz saw -> not fricative (" + std::to_string(sawFrames) + ")");
    check(silentFrames == 0 && quietFrames == 0, "silence / -63 dBFS noise -> not fricative");
}

// MANUAL: a vowel that starts abruptly must meet a tonal carrier at once (no noise until a pitch
// detector declares "voiced"). Measured on the latency-compensated output, first 30 ms of the vowel.
void testTonalOnset() {
    const float fs = 48000.0f;
    std::vector<float> in(static_cast<std::size_t>(0.6f * fs), 0.0f);
    const auto vowel = tone(Wave::Saw, 150.0f, fs, 0.3f, 0.25f);
    const std::size_t onset = static_cast<std::size_t>(0.2f * fs);
    std::copy(vowel.begin(), vowel.end(), in.begin() + static_cast<long>(onset));
    RobovoxParams p;
    p.mode = Mode::Manual;
    p.crush = 0.0f;
    p.chorus = 0.0f;
    p.consonant = 0.0f;
    auto e = std::make_unique<RobovoxEngine>();
    e->prepare(fs, 512);
    e->setParams(p);
    e->noteOn(57, 1.0f);  // A3 = 220 Hz
    const auto latency = static_cast<std::size_t>(e->getLatencySamples());
    std::vector<float> l(in.size()), r(in.size());
    e->process(in.data(), l.data(), r.data(), static_cast<int>(in.size()));
    // Hann-windowed DFT over 100-2300 Hz in 5 Hz steps: share of power within +-50 Hz of the
    // carrier harmonics k*220 Hz. Measured: forced noise carrier 0.58, tonal 0.97.
    const std::size_t from = onset + latency, len = static_cast<std::size_t>(0.04f * fs);
    double harmonic = 0.0, total = 0.0;
    for (double f = 100.0; f <= 2300.0; f += 5.0) {
        double re = 0.0, im = 0.0;
        for (std::size_t i = 0; i < len; ++i) {
            const double hann = 0.5 - 0.5 * std::cos(2.0 * std::numbers::pi * static_cast<double>(i) / static_cast<double>(len));
            const double w = 2.0 * std::numbers::pi * f * static_cast<double>(i) / fs;
            re += hann * l[from + i] * std::cos(w);
            im += hann * l[from + i] * std::sin(w);
        }
        const double power = re * re + im * im;
        const double offset = std::fabs(f - 220.0 * std::round(f / 220.0));
        total += power;
        harmonic += offset <= 50.0 ? power : 0.0;
    }
    const double share = total > 1.0e-12 ? harmonic / total : 0.0;
    check(share > 0.75, "manual onset tonal: harmonic share " + std::to_string(share) + " (noise carrier 0.58)");
}

void testRetroCharacter() {
    const float fs = 48000.0f;
    const auto voice = pseudoVoice(fs, 1.0f);

    RobovoxParams pModern;
    pModern.character = Character::Modern;
    const auto outModern = renderEngine(voice, fs, pModern, {512});

    RobovoxParams pRetro;
    pRetro.character = Character::Retro;
    const auto outRetro = renderEngine(voice, fs, pRetro, {512});

    // 1. Extreme input stability (+12 dBFS / amp 4.0)
    const auto extremeIn = tone(Wave::Saw, 120.0f, fs, 0.5f, 4.0f);
    const auto extremeOut = renderEngine(extremeIn, fs, pRetro, {256});
    bool allFinite = true;
    for (float s : extremeOut) {
        if (!std::isfinite(s)) { allFinite = false; break; }
    }
    check(allFinite, "retro mode extreme input finite (no NaN/Inf)");

    // 2. Audible difference between Modern and Retro
    float diffSqSum = 0.0f;
    for (std::size_t i = 0; i < outModern.size(); ++i) {
        const float diff = outModern[i] - outRetro[i];
        diffSqSum += diff * diff;
    }
    const float diffRms = std::sqrt(diffSqSum / static_cast<float>(outModern.size()));
    check(diffRms > 0.01f, "retro character diverges audibly from modern (diff RMS: " + std::to_string(diffRms) + ")");

    // 3. Level consistency (no blowout: peak within reasonable range)
    const float peakM = peak(outModern);
    const float peakR = peak(outRetro);
    check(peakR > 0.05f && peakR < 1.5f, "retro peak well bounded (" + std::to_string(peakR) + " vs modern " + std::to_string(peakM) + ")");

    // 4. Factory presets lookup, Deep-Bass Cool Electronic Apeman, Preserved Apeman Open, Tube, Grit, and Ambient
    check(findPresetIndex("cyber_primate") == 1, "findPresetIndex('cyber_primate') == 1");
    check(findPresetIndex("apeman") == 1, "findPresetIndex('apeman') == 1 (legacy alias)");
    check(findPresetIndex("Electronic Apeman") == 1, "findPresetIndex('Electronic Apeman') == 1 (legacy alias)");
    check(findPresetIndex("primate_open") == 2, "findPresetIndex('primate_open') == 2");
    check(findPresetIndex("apeman_open") == 2, "findPresetIndex('apeman_open') == 2 (legacy alias)");
    check(findPresetIndex("apeman_direct") == 2, "findPresetIndex('apeman_direct') == 2 (legacy alias)");
    check(findPresetIndex("primate_tube") == 3, "findPresetIndex('primate_tube') == 3");
    check(findPresetIndex("apeman_tube") == 3, "findPresetIndex('apeman_tube') == 3 (legacy alias)");
    check(findPresetIndex("apeman_clean") == 3, "findPresetIndex('apeman_clean') == 3 (legacy alias)");
    check(findPresetIndex("primate_grit") == 4, "findPresetIndex('primate_grit') == 4");
    check(findPresetIndex("apeman_grit") == 4, "findPresetIndex('apeman_grit') == 4 (legacy alias)");
    check(findPresetIndex("primate_ambient") == 5, "findPresetIndex('primate_ambient') == 5");
    check(findPresetIndex("apeman_ambient") == 5, "findPresetIndex('apeman_ambient') == 5 (legacy alias)");
    check(findPresetIndex("techno_bistro") == 7, "findPresetIndex('techno_bistro') == 7");
    check(findPresetIndex("electric_cafe") == 7, "findPresetIndex('electric_cafe') == 7 (legacy alias)");
    check(findPresetIndex("phoneme_raw") == 8, "findPresetIndex('phoneme_raw') == 8");
    check(findPresetIndex("votrax_raw") == 8, "findPresetIndex('votrax_raw') == 8 (legacy alias)");
    check(findPresetIndex("dusseldorf_strings") == 9, "findPresetIndex('dusseldorf_strings') == 9");
    check(findPresetIndex("10") == 9, "findPresetIndex('10') == 9 (1-based last preset)");

    std::vector<float> outApemanR;
    const auto outApemanL = renderEngine(voice, fs, kPresets[1].params, {512}, &outApemanR);
    const float peakApe = peak(outApemanL);
    double sumSqApe = 0.0;
    float lrDiffApe = 0.0f;
    for (std::size_t i = 0; i < outApemanL.size(); ++i) {
        lrDiffApe = std::max(lrDiffApe, std::fabs(outApemanL[i] - outApemanR[i]));
        sumSqApe += static_cast<double>(outApemanL[i]) * outApemanL[i];
    }
    const float rmsApe = static_cast<float>(std::sqrt(sumSqApe / static_cast<double>(outApemanL.size())));
    const float crestApeDb = toDb(peakApe) - toDb(rmsApe);
    check(peakApe > 0.1f && peakApe <= 0.78f,
          "Deep-Bass Cool Electronic Apeman preset has generous clean headroom (peak " + std::to_string(toDb(peakApe)) + " dBFS)");
    check(crestApeDb >= 9.5f,
          "Deep-Bass Cool Electronic Apeman preset preserves dynamic crest factor (" + std::to_string(crestApeDb) + " dB)");
    check(lrDiffApe < 1.0e-6f, "Electronic Apeman preset is 100% bone-dry mono (L-R max diff " + std::to_string(lrDiffApe) + ")");

    std::vector<float> outOpenR;
    const auto outOpenL = renderEngine(voice, fs, kPresets[2].params, {512}, &outOpenR);
    const float peakOpen = peak(outOpenL);
    double sumSqOpen = 0.0;
    float lrDiffOpen = 0.0f;
    for (std::size_t i = 0; i < outOpenL.size(); ++i) {
        lrDiffOpen = std::max(lrDiffOpen, std::fabs(outOpenL[i] - outOpenR[i]));
        sumSqOpen += static_cast<double>(outOpenL[i]) * outOpenL[i];
    }
    const float rmsOpen = static_cast<float>(std::sqrt(sumSqOpen / static_cast<double>(outOpenL.size())));
    const float crestOpenDb = toDb(peakOpen) - toDb(rmsOpen);
    check(peakOpen > 0.1f && peakOpen <= 0.78f && crestOpenDb >= 9.5f && lrDiffOpen < 1.0e-6f,
          "Preserved Apeman Open (Classic) preset retains unclipped bone-dry character (peak " + std::to_string(toDb(peakOpen)) +
              " dBFS, crest " + std::to_string(crestOpenDb) + " dB)");

    std::vector<float> outTubeR;
    const auto outTubeL = renderEngine(voice, fs, kPresets[3].params, {512}, &outTubeR);
    const float peakTube = peak(outTubeL);
    double sumSqTube = 0.0;
    float lrDiffTube = 0.0f;
    for (std::size_t i = 0; i < outTubeL.size(); ++i) {
        lrDiffTube = std::max(lrDiffTube, std::fabs(outTubeL[i] - outTubeR[i]));
        sumSqTube += static_cast<double>(outTubeL[i]) * outTubeL[i];
    }
    const float rmsTube = static_cast<float>(std::sqrt(sumSqTube / static_cast<double>(outTubeL.size())));
    const float crestTubeDb = toDb(peakTube) - toDb(rmsTube);
    check(peakTube > 0.1f && peakTube <= 0.78f && crestTubeDb >= 9.5f && lrDiffTube < 1.0e-6f,
          "Preserved Apeman Tube (Clean Chip) preset retains unclipped bone-dry character (peak " + std::to_string(toDb(peakTube)) +
              " dBFS, crest " + std::to_string(crestTubeDb) + " dB)");

    // Measure 600-1800 Hz plastic-tube resonance, <240 Hz deep bass resonance, and 3.5 kHz cool cybernetic edge
    {
        CytomicSVF bpApe, bpOpen, bpTube, lpApe, lpOpen, lpTube, coolApe, coolOpen;
        bpApe.setCoefficients(1100.0f, 1.2f, fs);
        bpOpen.setCoefficients(1100.0f, 1.2f, fs);
        bpTube.setCoefficients(1100.0f, 1.2f, fs);
        lpApe.setCoefficients(240.0f, 0.7071f, fs);
        lpOpen.setCoefficients(240.0f, 0.7071f, fs);
        lpTube.setCoefficients(320.0f, 0.7071f, fs);
        coolApe.setCoefficients(3600.0f, 1.4f, fs);
        coolOpen.setCoefficients(3600.0f, 1.4f, fs);
        double midApe = 0.0, lowApe = 0.0, hiApe = 0.0, bandTotApe = 0.0;
        double midOpen = 0.0, lowOpen = 0.0, hiOpen = 0.0, bandTotOpen = 0.0;
        double midTube = 0.0, lowTube = 0.0, bandTotTube = 0.0;
        for (std::size_t i = 0; i < outApemanL.size(); ++i) {
            const float ma = bpApe.bandpassNorm(outApemanL[i]);
            const float la = lpApe.lowpass(outApemanL[i]);
            const float ha = coolApe.bandpassNorm(outApemanL[i]);
            const float mo = bpOpen.bandpassNorm(outOpenL[i]);
            const float lo = lpOpen.lowpass(outOpenL[i]);
            const float ho = coolOpen.bandpassNorm(outOpenL[i]);
            const float mt = bpTube.bandpassNorm(outTubeL[i]);
            const float lt = lpTube.lowpass(outTubeL[i]);
            const float syl = std::fmod(static_cast<float>(i) / fs, 0.4f);
            if (i < 2400 || syl >= 0.24f) continue;
            midApe += static_cast<double>(ma) * ma;
            lowApe += static_cast<double>(la) * la;
            hiApe += static_cast<double>(ha) * ha;
            bandTotApe += static_cast<double>(outApemanL[i]) * outApemanL[i];
            midOpen += static_cast<double>(mo) * mo;
            lowOpen += static_cast<double>(lo) * lo;
            hiOpen += static_cast<double>(ho) * ho;
            bandTotOpen += static_cast<double>(outOpenL[i]) * outOpenL[i];
            midTube += static_cast<double>(mt) * mt;
            lowTube += static_cast<double>(lt) * lt;
            bandTotTube += static_cast<double>(outTubeL[i]) * outTubeL[i];
        }
        const double tubeRatioApe = midApe / std::max(1.0e-12, lowApe);
        const double tubeRatioOpen = midOpen / std::max(1.0e-12, lowOpen);
        const double tubeRatioSaved = midTube / std::max(1.0e-12, lowTube);
        const double lowShareApe = lowApe / std::max(1.0e-12, bandTotApe);
        const double lowShareOpen = lowOpen / std::max(1.0e-12, bandTotOpen);
        const double lowShareTube = lowTube / std::max(1.0e-12, bandTotTube);
        const double hiShareApe = hiApe / std::max(1.0e-12, bandTotApe);
        const double hiShareOpen = hiOpen / std::max(1.0e-12, bandTotOpen);
        check(tubeRatioOpen < 0.08 * tubeRatioSaved && tubeRatioOpen < 0.85,
              "Preserved Open Electronic Apeman eliminates plastic-tube mid-to-low ratio (" + std::to_string(tubeRatioOpen) +
                  " vs preserved Tube " + std::to_string(tubeRatioSaved) + ")");
        check(tubeRatioApe < 0.25 * tubeRatioSaved && lowShareApe >= 0.12 &&
                  lowShareApe > 3.5 * lowShareTube && hiShareApe > 1.50 * hiShareOpen,
              "New 02: ELECTRONIC APEMAN maintains deep chest share (" + std::to_string(lowShareApe) + " vs Tube " +
                  std::to_string(lowShareTube) + ", Open " + std::to_string(lowShareOpen) +
                  ") and cool upper clarity (" + std::to_string(hiShareApe) + " vs Open " +
                  std::to_string(hiShareOpen) + ") while avoiding plastic-tube honk (" +
                  std::to_string(tubeRatioApe) + " vs " + std::to_string(tubeRatioSaved) + ")");
    }

    std::vector<float> outGritR;
    const auto outGritL = renderEngine(voice, fs, kPresets[4].params, {512}, &outGritR);
    const float peakGrit = peak(outGritL);
    double sumSqGrit = 0.0;
    float lrDiffGrit = 0.0f;
    for (std::size_t i = 0; i < outGritL.size(); ++i) {
        lrDiffGrit = std::max(lrDiffGrit, std::fabs(outGritL[i] - outGritR[i]));
        sumSqGrit += static_cast<double>(outGritL[i]) * outGritL[i];
    }
    const float rmsGrit = static_cast<float>(std::sqrt(sumSqGrit / static_cast<double>(outGritL.size())));
    const float crestGritDb = toDb(peakGrit) - toDb(rmsGrit);
    check(peakGrit > peakApe && crestApeDb > crestGritDb + 3.0f && lrDiffGrit < 1.0e-6f,
          "Preserved Apeman Grit preset retains driven chip character while Apeman is cleaner (crest " +
              std::to_string(crestApeDb) + " vs " + std::to_string(crestGritDb) + " dB)");

    std::vector<float> outAmbR;
    const auto outAmbL = renderEngine(voice, fs, kPresets[5].params, {512}, &outAmbR);
    const float peakAmb = peak(outAmbL);
    float lrDiffAmb = 0.0f;
    for (std::size_t i = 0; i < outAmbL.size(); ++i) {
        lrDiffAmb = std::max(lrDiffAmb, std::fabs(outAmbL[i] - outAmbR[i]));
    }
    check(peakAmb > 0.1f && peakAmb <= 1.0f && lrDiffAmb > 0.01f,
          "Preserved Apeman Ambient preset retains stereo BBD chorus & 3xOsc character (peak " + std::to_string(peakAmb) + ")");

    // 5. Discrete LPC pitch stepping across >= 3 semitones on Electronic Apeman when input sweeps 98->196 Hz
    {
        auto eng = std::make_unique<RobovoxEngine>();
        eng->prepare(fs, 256);
        eng->setParams(kPresets[1].params);
        std::vector<int> steppedNotes;
        double phase = 0.0;
        const int totalSamples = static_cast<int>(1.2f * fs);
        for (int i = 0; i < totalSamples; ++i) {
            const float frac = static_cast<float>(i) / static_cast<float>(totalSamples);
            const float hz = 98.0f * std::pow(2.0f, frac);  // G2 -> G3 (1 octave sweep)
            const float x = 0.35f * static_cast<float>(2.0 * phase - 1.0);
            phase += hz / fs;
            phase -= std::floor(phase);
            float l = 0.0f, r = 0.0f;
            eng->process(&x, &l, &r, 1);
            if (i > static_cast<int>(0.15f * fs) && (i % 800 == 0) && eng->isVoiced()) {
                const int note = static_cast<int>(std::round(eng->getCarrierPitchNote()));
                if (steppedNotes.empty() || steppedNotes.back() != note) steppedNotes.push_back(note);
            }
        }
        check(steppedNotes.size() >= 3, "Electronic Apeman LPC pitch steps across >= 3 discrete semitones (" +
                                            std::to_string(steppedNotes.size()) + " steps)");
    }

    // 6. Click-free transition when automating FORMANT across -0.1, RESONANCE across 11.0, CRUSH across 0.45, and CHORUS across 0.01 in RETRO mode
    {
        auto eng = std::make_unique<RobovoxEngine>();
        eng->prepare(fs, 256);
        RobovoxParams p = kPresets[2].params;  // start at 03: APEMAN OPEN (formant = 0.0)
        eng->setParams(p);
        float prevL = 0.0f;
        float maxStep = 0.0f;
        for (int i = 0; i < 36000; ++i) {
            const float x = 0.3f * std::sin(2.0f * kPi * 140.0f * static_cast<float>(i) / fs);
            if (i == 5000) {
                p.formant = -0.8f;    // cross chipSub from 0.0f to 1.0f
                eng->setParams(p);
            } else if (i == 9000) {
                p.formant = 0.0f;     // cross chipSub back to 0.0f
                eng->setParams(p);
            } else if (i == 13000) {
                p.resonance = 14.2f;  // cross chipTube from 0.0f (Q=6.2) to 1.0f (Q=14.2)
                eng->setParams(p);
            } else if (i == 17000) {
                p.resonance = 6.2f;   // cross chipTube back to 0.0f
                eng->setParams(p);
            } else if (i == 21000) {
                p.crush = 0.65f;      // cross chipGrit across 1.0f (crush = 0.45f)
                eng->setParams(p);
            } else if (i == 25000) {
                p.crush = 0.18f;      // cross chipGrit back to 0.0f
                eng->setParams(p);
            } else if (i == 29000) {
                p.chorus = 0.05f;     // cross chipMorph below 1.0f (chorus > 0.01f)
                eng->setParams(p);
            } else if (i == 33000) {
                p.chorus = 0.00f;     // cross chipMorph back to 1.0f
                eng->setParams(p);
            }
            float l = 0.0f, r = 0.0f;
            eng->process(&x, &l, &r, 1);
            if (i > 4000) {
                maxStep = std::max(maxStep, std::fabs(l - prevL));
            }
            prevL = l;
        }
        check(maxStep < 0.25f, "click-free FORMANT (-0.1f), RESONANCE (11.0f), CRUSH (0.45f), and CHORUS (0.01f) automation in RETRO mode (max step " +
                                   std::to_string(maxStep) + ")");
    }

    // 7. Extreme low-bass (< 65 Hz) + sub-bass rumble (35 Hz) headroom under deep negative FORMANT (-4.0 st and -12.0 st)
    {
        std::vector<float> subBassIn(static_cast<std::size_t>(1.0f * fs));
        for (std::size_t i = 0; i < subBassIn.size(); ++i) {
            const float t = static_cast<float>(i) / fs;
            const float saw55 = 2.0f * std::fmod(55.0f * t, 1.0f) - 1.0f;
            const float sub35 = std::sin(2.0f * kPi * 35.0f * t);
            subBassIn[i] = 0.70f * (0.7f * saw55 + 0.3f * sub35);
        }
        for (float fmt : {-4.0f, -12.0f}) {
            RobovoxParams p = kPresets[1].params;
            p.formant = fmt;
            const auto out = renderEngine(subBassIn, fs, p, {256});
            const float pk = peak(out, 4800);
            bool finite = true;
            for (float s : out) {
                if (!std::isfinite(s)) { finite = false; break; }
            }
            check(finite && pk > 0.1f && pk <= 0.85f,
                  "extreme sub-bass (55 Hz + 35 Hz rumble) at formant " + std::to_string(int(fmt)) +
                      " st stays unclipped (peak " + std::to_string(toDb(pk)) + " dBFS)");
        }
    }
}

void testDigitalLove() {
    const float fs = 48000.0f;
    const auto voice = pseudoVoice(fs, 1.0f);

    // 1. Preset lookup & aliases
    check(findPresetIndex("love_digital") == 10, "findPresetIndex('love_digital') == 10");
    check(findPresetIndex("11: LOVE DIGITAL") == 10, "findPresetIndex('11: LOVE DIGITAL') == 10");
    check(findPresetIndex("digital_love") == 10, "findPresetIndex('digital_love') == 10 (legacy alias)");
    check(findPresetIndex("11") == 10, "findPresetIndex('11') == 10 (1-based preset 11)");
    check(findPresetIndex("daft_punk") == 10, "findPresetIndex('daft_punk') == 10");
    check(findPresetIndex("discovery") == 10, "findPresetIndex('discovery') == 10");
    check(findPresetIndex("11: DIGITAL LOVE") == 10, "findPresetIndex('11: DIGITAL LOVE') == 10");

    // 2. Render 11: DIGITAL LOVE and verify unclipped headroom + wide stereo chorus + glossy F1-F3 formants
    std::vector<float> outDlR;
    const auto outDlL = renderEngine(voice, fs, kPresets[10].params, {512}, &outDlR);
    bool finite = true;
    double sideSq = 0.0;
    for (std::size_t i = 0; i < outDlL.size(); ++i) {
        finite = finite && std::isfinite(outDlL[i]) && std::isfinite(outDlR[i]);
        const double side = static_cast<double>(outDlL[i] - outDlR[i]);
        sideSq += side * side;
    }
    const float pkDl = std::max(peak(outDlL), peak(outDlR));
    const float sideRms = static_cast<float>(std::sqrt(sideSq / static_cast<double>(outDlL.size())));
    check(finite && pkDl > 0.15f && pkDl <= 0.95f,
          "11: DIGITAL LOVE finite with clean studio headroom (peak " + std::to_string(toDb(pkDl)) + " dBFS)");
    check(sideRms > 0.015f,
          "11: DIGITAL LOVE has lush wide stereo chorus (L-R RMS " + std::to_string(toDb(sideRms)) + " dBFS)");

    // 3. A-Major Discovery diatonic scale quantization & tenor octave folding (52..64 around A3 = 57)
    {
        auto eng = std::make_unique<RobovoxEngine>();
        eng->prepare(fs, 256);
        eng->setParams(kPresets[10].params);
        bool allDiatonic = true;
        int checkedFrames = 0;
        double phase = 0.0;
        const int totalSamples = static_cast<int>(1.2f * fs);
        // A-Major pitch classes: C#=1, D=2, E=4, F#=6, G#=8, A=9, B=11
        auto isAMajorPc = [](int pc) {
            return pc == 1 || pc == 2 || pc == 4 || pc == 6 || pc == 8 || pc == 9 || pc == 11;
        };
        for (int i = 0; i < totalSamples; ++i) {
            const float frac = static_cast<float>(i) / static_cast<float>(totalSamples);
            const float hz = 110.0f * std::pow(2.0f, frac);  // A2 -> A3 chromatic sweep
            const float x = 0.35f * static_cast<float>(2.0 * phase - 1.0);
            phase += hz / fs;
            phase -= std::floor(phase);
            float l = 0.0f, r = 0.0f;
            eng->process(&x, &l, &r, 1);
            if (i > static_cast<int>(0.20f * fs) && (i % 1200 == 0) && eng->isVoiced()) {
                const float carrierNote = eng->getCarrierPitchNote();
                const int nearNote = static_cast<int>(std::round(carrierNote));
                const int pc = ((nearNote % 12) + 12) % 12;
                if (!isAMajorPc(pc) || nearNote < 50 || nearNote > 66) {
                    allDiatonic = false;
                }
                ++checkedFrames;
            }
        }
        check(checkedFrames >= 10 && allDiatonic,
              "11: DIGITAL LOVE snaps carrier pitch into A-Major Discovery tenor register (" +
                  std::to_string(checkedFrames) + " frames verified)");
    }

    // 4. Click-free transition when automating dlMorph across 0.0 -> 1.0 -> 0.0
    {
        auto eng = std::make_unique<RobovoxEngine>();
        eng->prepare(fs, 256);
        RobovoxParams p = kPresets[0].params;  // 01: STUDIO DEFAULT (dlMorph = 0)
        eng->setParams(p);
        float prevL = 0.0f;
        float maxStep = 0.0f;
        for (int i = 0; i < 24000; ++i) {
            const float x = 0.3f * std::sin(2.0f * kPi * 165.0f * static_cast<float>(i) / fs);
            if (i == 6000) {
                p = kPresets[10].params;  // jump to 11: DIGITAL LOVE (dlMorph = 1)
                eng->setParams(p);
            } else if (i == 14000) {
                p = kPresets[0].params;   // jump back to 01: STUDIO DEFAULT (dlMorph = 0)
                eng->setParams(p);
            }
            float l = 0.0f, r = 0.0f;
            eng->process(&x, &l, &r, 1);
            if (i > 4000) {
                maxStep = std::max(maxStep, std::fabs(l - prevL));
            }
            prevL = l;
        }
        check(maxStep < 0.25f, "click-free transition between STUDIO DEFAULT and DIGITAL LOVE (max step " +
                                   std::to_string(maxStep) + ")");
    }

    // 5. Orthogonal dlMorph gate: strictly 0.0f for all 10 legacy presets (0..9) and 1.0f for 11: DIGITAL LOVE (10)
    {
        bool legacyZero = true;
        for (std::size_t idx = 0; idx < 10; ++idx) {
            const auto& pr = kPresets[idx].params;
            const float m = (pr.character == Character::Modern && pr.mode == Mode::Auto)
                                ? RobovoxEngine::computeDigitalLove(pr.datarate, pr.formant, pr.chorus)
                                : 0.0f;
            if (m != 0.0f) {
                legacyZero = false;
            }
        }
        const auto& dlP = kPresets[10].params;
        const float dlM = RobovoxEngine::computeDigitalLove(dlP.datarate, dlP.formant, dlP.chorus);
        check(legacyZero && std::fabs(dlM - 1.0f) < 1.0e-6f,
              "computeDigitalLove orthogonal gate is strictly 0.0f on presets 01..10 and 1.0f on 11: DIGITAL LOVE");
    }

    // 6. Multi-sample-rate (44.1 kHz & 96.0 kHz) continuous stability & headroom for 11: DIGITAL LOVE
    for (float testFs : {44100.0f, 96000.0f}) {
        const auto vSr = pseudoVoice(testFs, 5.0f);
        std::vector<float> outSrR;
        const auto outSrL = renderEngine(vSr, testFs, kPresets[10].params, {256, 512, 1024}, &outSrR);
        bool srFinite = true;
        double srSideSq = 0.0;
        for (std::size_t i = 0; i < outSrL.size(); ++i) {
            srFinite = srFinite && std::isfinite(outSrL[i]) && std::isfinite(outSrR[i]);
            const double d = static_cast<double>(outSrL[i] - outSrR[i]);
            srSideSq += d * d;
        }
        const float srPk = std::max(peak(outSrL), peak(outSrR));
        const float srSideRms = static_cast<float>(std::sqrt(srSideSq / static_cast<double>(outSrL.size())));
        check(srFinite && srPk > 0.15f && srPk <= 0.95f && srSideRms > 0.015f,
              "11: DIGITAL LOVE 5s continuous stability at " + std::to_string(static_cast<int>(testFs)) +
                  " Hz (peak " + std::to_string(toDb(srPk)) + " dBFS, L-R RMS " + std::to_string(toDb(srSideRms)) + " dBFS)");
    }
}

void testKorgRydeenFormant();

void testPhysicalModeling() {
    constexpr float fs = 48000.0f;

    // 1. Minimoog VCO: renders with MoogTalk carrier, produces warm finite audio
    {
        auto eng = std::make_unique<RobovoxEngine>();
        eng->prepare(fs, 256);
        RobovoxParams p;
        p.carrier = CarrierModel::MoogTalk;
        p.mode = Mode::Manual;
        p.mix = 1.0f;
        eng->setParams(p);
        eng->noteOn(48, 1.0f);  // C3
        const auto inAudio = pseudoVoice(fs, 0.5f);
        std::vector<float> outL(inAudio.size()), outR(inAudio.size());
        for (std::size_t i = 0; i < inAudio.size(); ++i) {
            eng->process(&inAudio[i], &outL[i], &outR[i], 1);
        }
        const float pk = peak(outL);
        check(std::isfinite(pk) && pk > 0.05f && pk < 1.0f,
              "Minimoog VCO Talkbox produces finite bounded audio (peak " + std::to_string(toDb(pk)) + " dBFS)");
    }

    // 2. Yamaha DX100 4-Op FM: renders with Dx100Fm carrier
    {
        auto eng = std::make_unique<RobovoxEngine>();
        eng->prepare(fs, 256);
        RobovoxParams p;
        p.carrier = CarrierModel::Dx100Fm;
        p.mode = Mode::Manual;
        p.mix = 1.0f;
        eng->setParams(p);
        eng->noteOn(50, 1.0f);  // D3
        const auto inAudio = pseudoVoice(fs, 0.5f);
        std::vector<float> outL(inAudio.size()), outR(inAudio.size());
        for (std::size_t i = 0; i < inAudio.size(); ++i) {
            eng->process(&inAudio[i], &outL[i], &outR[i], 1);
        }
        const float pk = peak(outL);
        check(std::isfinite(pk) && pk > 0.05f && pk < 1.0f,
              "Yamaha DX100 FM Talkbox produces finite bounded audio (peak " + std::to_string(toDb(pk)) + " dBFS)");
    }

    // 3. TalkboxTubeModel waveguide: verify roll-off above 4.6kHz
    {
        TalkboxTubeModel tube;
        tube.prepare(fs);
        tube.setTalkboxMorph(1.0f);
        auto measureAtHz = [&](float freq) {
            tube.reset();
            double energy = 0.0;
            const int n = 4800;
            for (int i = 0; i < n; ++i) {
                const float s = std::sin(2.0f * kPi * freq * static_cast<float>(i) / fs);
                const float y = tube.process(s);
                if (i > 1000) energy += static_cast<double>(y * y);
            }
            return std::sqrt(energy / (n - 1000));
        };
        const double rms1k = measureAtHz(1000.0f);
        const double rms10k = measureAtHz(10000.0f);
        check(rms1k > 0.05 && rms10k < rms1k * 0.40,
              "TalkboxTubeModel demonstrates high-frequency loss > 4.6 kHz (1k vs 10k ratio: " +
                  std::to_string(rms10k / rms1k) + ")");
    }

    // 4. Orthogonal gate verification: strictly 0.0f for all 11 factory presets
    {
        bool allZero = true;
        for (std::size_t idx = 0; idx < 11; ++idx) {
            const auto& pr = kPresets[idx].params;
            const float df = RobovoxEngine::computeDanceFloor(pr.resonance, pr.datarate, pr.consonant, pr.chorus);
            const float fm = RobovoxEngine::computeDx100Talkbox(pr.resonance, pr.datarate, pr.consonant, pr.chorus);
            if (df != 0.0f || fm != 0.0f) {
                allZero = false;
            }
        }
        check(allZero, "computeDanceFloor and computeDx100Talkbox orthogonal gates are strictly 0.0f on presets 01..11");
    }

    // 5. CarrierModel manual locking verification
    {
        RobovoxParams pRetro = kPresets[1].params;  // 02: ELECTRONIC APEMAN (Retro)
        pRetro.carrier = CarrierModel::MoogTalk;
        RobovoxEngine eng;
        eng.setParams(pRetro);
        const auto targets = eng.computeEngineTargets();
        check(targets.effRetro == false && targets.df == 1.0f && targets.fm == 0.0f,
              "CarrierModel::MoogTalk forces effRetro=false and df=1.0f even on Retro preset");

        RobovoxParams pModern = kPresets[0].params;  // 01: STUDIO DEFAULT (Modern)
        pModern.carrier = CarrierModel::SpeechLsi;
        eng.setParams(pModern);
        const auto targetsSpeech = eng.computeEngineTargets();
        check(targetsSpeech.effRetro == true && targetsSpeech.drySpeechChip == true && targetsSpeech.chip == 1.0f,
              "CarrierModel::SpeechLsi forces effRetro=true and drySpeechChip=true on Modern preset");
    }

    // 6. MIDI PitchBend, ModWheel, and Sustain Formant Freeze verification
    {
        auto eng = std::make_unique<RobovoxEngine>();
        eng->prepare(fs, 256);
        eng->pitchBend(2.5f);
        check(std::fabs(eng->getPitchBendSemitones() - 2.5f) < 1.0e-5f, "pitchBend updates telemetry");
        eng->modWheel(0.75f);
        check(std::fabs(eng->getModWheel() - 0.75f) < 1.0e-5f, "modWheel updates telemetry");
        eng->sustain(true);
        // Process latency samples to apply delayed event
        for (int i = 0; i < eng->getLatencySamples() + 2; ++i) {
            float dummy = 0.0f, l = 0.0f, r = 0.0f;
            eng->process(&dummy, &l, &r, 1);
        }
        check(eng->isFormantFrozen(), "sustain(true) successfully activates formant freeze via latency-synchronized MIDI queue");
    }

    // 7. snapDMinorFunk pitch snapping
    {
        bool allFunk = true;
        static constexpr std::array<int, 5> kDMinorPentatonic{{0, 2, 5, 7, 9}};
        for (int m = 40; m <= 70; ++m) {
            const float snapped = RobovoxEngine::snapDMinorFunk(static_cast<float>(m));
            const int note = static_cast<int>(std::round(snapped));
            const int pc = ((note % 12) + 12) % 12;
            bool isPc = false;
            for (int deg : kDMinorPentatonic) {
                if (pc == deg) isPc = true;
            }
            if (!isPc) allFunk = false;
        }
        check(allFunk, "snapDMinorFunk strictly snaps all notes 40..70 to D minor pentatonic {C, D, F, G, A}");
    }

    if (!g_ranKorgTest) {
        // Ensure ctest's registered physical_modeling target also runs the KORG PS-3100 Formant unit suite.
        testKorgRydeenFormant();
    }
}

void testKorgRydeenFormant() {
    g_ranKorgTest = true;
    constexpr float fs = 48000.0f;

    // 1. Preset 14 metadata & alias resolution
    check(kNumPresets == 16, "kNumPresets == 16");
    check(std::string_view(kPresets[13].id) == "thunder_cry", "kPresets[13].id == 'thunder_cry'");
    check(std::string_view(kPresets[13].name) == "14: THUNDER GOD CRY", "kPresets[13].name == '14: THUNDER GOD CRY'");
    check(std::string_view(kPresets[13].shortName) == "THUNDER CRY", "kPresets[13].shortName == 'THUNDER CRY'");
    check(kPresets[13].params.carrier == CarrierModel::KorgFormant,
          "kPresets[13].params.carrier == CarrierModel::KorgFormant");
    check(findPresetIndex("14") == 13, "findPresetIndex('14') == 13");
    check(findPresetIndex("thunder_cry") == 13, "findPresetIndex('thunder_cry') == 13");
    check(findPresetIndex("14: THUNDER GOD CRY") == 13, "findPresetIndex('14: THUNDER GOD CRY') == 13");
    check(findPresetIndex("rydeen_joa") == 13, "findPresetIndex('rydeen_joa') == 13");
    check(findPresetIndex("rydeen") == 13, "findPresetIndex('rydeen') == 13");
    check(findPresetIndex("ymo") == 13, "findPresetIndex('ymo') == 13");
    check(findPresetIndex("joa") == 13, "findPresetIndex('joa') == 13");
    check(findPresetIndex("14: RYDEEN JOA") == 13, "findPresetIndex('14: RYDEEN JOA') == 13");

    // 2. EngineTargets isolation: korg == 1.0f on Preset 14, 0.0f on all others
    {
        bool othersZero = true;
        for (std::size_t idx = 0; idx < static_cast<std::size_t>(kNumPresets); ++idx) {
            if (idx == 13) continue;
            RobovoxEngine e;
            e.setParams(kPresets[idx].params);
            if (e.computeEngineTargets().korg != 0.0f) {
                othersZero = false;
            }
        }
        RobovoxEngine e14;
        e14.setParams(kPresets[13].params);
        const auto t14 = e14.computeEngineTargets();
        check(othersZero && !t14.effRetro && std::fabs(t14.korg - 1.0f) < 1.0e-5f &&
                  t14.df == 0.0f && t14.fm == 0.0f && t14.chip == 0.0f,
              "CarrierModel::KorgFormant isolates targets.korg=1.0f on Preset 14 and 0.0f on Presets 01..13");
    }

    // 3. Multi-sample-rate (44.1 kHz, 48 kHz, 96 kHz) stability, headroom, and stereo spatialization
    for (float testFs : {44100.0f, 48000.0f, 96000.0f}) {
        const auto vSr = pseudoVoice(testFs, 2.0f);
        std::vector<float> outR;
        const auto outL = renderEngine(vSr, testFs, kPresets[13].params, {256, 512}, &outR);
        bool finite = true;
        double sideSq = 0.0;
        for (std::size_t i = 0; i < outL.size(); ++i) {
            finite = finite && std::isfinite(outL[i]) && std::isfinite(outR[i]);
            const double d = static_cast<double>(outL[i] - outR[i]);
            sideSq += d * d;
        }
        const float pk = std::max(peak(outL), peak(outR));
        const float sideRms = static_cast<float>(std::sqrt(sideSq / static_cast<double>(outL.size())));
        check(finite && pk > 0.05f && pk <= 0.98f && sideRms > 0.005f,
              "14: RYDEEN JOA finite & stereo-wide at " + std::to_string(static_cast<int>(testFs)) +
                  " Hz (peak " + std::to_string(toDb(pk)) + " dBFS, L-R RMS " + std::to_string(toDb(sideRms)) + " dBFS)");
    }

    // 4. KORG PS-3100 KLM-62 3-band parallel resonator [o] -> [a] formant sweep energy verification
    {
        auto eng = std::make_unique<RobovoxEngine>();
        eng->prepare(fs, 256);
        eng->setParams(kPresets[13].params);

        // Synthesize a steady voiced syllable at D3 (146.83 Hz, Rydeen root) preceded by silence so GEG triggers cleanly
        const int preSilence = static_cast<int>(0.08f * fs);
        const int noteLen = static_cast<int>(0.42f * fs);
        const int total = preSilence + noteLen;
        std::vector<float> inSig(static_cast<std::size_t>(total), 0.0f);
        double ph = 0.0;
        for (int i = 0; i < noteLen; ++i) {
            const float env = std::min(1.0f, static_cast<float>(i) / (0.01f * fs));
            // Rich harmonic voice-like excitation so vocoder & KorgFormant both lock F0 cleanly
            const float saw = static_cast<float>(2.0 * ph - 1.0);
            inSig[static_cast<std::size_t>(preSilence + i)] = 0.35f * env * saw;
            ph += 146.83 / static_cast<double>(fs);
            ph -= std::floor(ph);
        }

        std::vector<float> outL(static_cast<std::size_t>(total)), outR(static_cast<std::size_t>(total));
        for (int pos = 0; pos < total; pos += 128) {
            const int n = std::min(128, total - pos);
            eng->process(inSig.data() + pos, outL.data() + pos, outR.data() + pos, n);
        }

        const int lat = eng->getLatencySamples();
        const int onset0 = preSilence + lat + static_cast<int>(0.015f * fs);
        const int onset1 = onset0 + static_cast<int>(0.055f * fs);
        const int open0 = preSilence + lat + static_cast<int>(0.110f * fs);
        const int open1 = open0 + static_cast<int>(0.110f * fs);

        auto bandEnergyAndCentroid = [&](int s0, int s1) {
            s0 = std::clamp(s0, 0, total);
            s1 = std::clamp(s1, s0 + 1, total);
            const int N = s1 - s0;
            double weightedHz = 0.0;
            double sumE = 0.0;
            double formantBandE = 0.0;
            double totalBandE = 0.0;
            // Probe DFT bins from 120 Hz to 6000 Hz in 40 Hz steps
            for (int hz = 120; hz <= 6000; hz += 40) {
                double re = 0.0, im = 0.0;
                const double w = 2.0 * std::numbers::pi * static_cast<double>(hz) / static_cast<double>(fs);
                for (int n = 0; n < N; ++n) {
                    const double win = 0.5 - 0.5 * std::cos(2.0 * std::numbers::pi * static_cast<double>(n) / static_cast<double>(N));
                    const double x = 0.5 * static_cast<double>(outL[static_cast<std::size_t>(s0 + n)] +
                                                               outR[static_cast<std::size_t>(s0 + n)]) * win;
                    re += x * std::cos(w * n);
                    im -= x * std::sin(w * n);
                }
                const double pwr = re * re + im * im;
                totalBandE += pwr;
                if (hz >= 300 && hz <= 3600) {
                    formantBandE += pwr;
                    weightedHz += static_cast<double>(hz) * pwr;
                    sumE += pwr;
                }
            }
            const double centroid = sumE > 1.0e-18 ? (weightedHz / sumE) : 0.0;
            const double ratio = totalBandE > 1.0e-18 ? (formantBandE / totalBandE) : 0.0;
            return std::pair<double, double>{centroid, ratio};
        };

        const auto [cEarly, rEarly] = bandEnergyAndCentroid(onset0, onset1);
        const auto [cOpen, rOpen] = bandEnergyAndCentroid(open0, open1);
        check(rOpen >= 0.40 && cOpen > 450.0 && cOpen != cEarly,
              "KORG PS-3100 KLM-62 resonator projects strong 0.3-3.6 kHz formants & dynamic [o]->[a] sweep "
              "(early centroid " + std::to_string(static_cast<int>(cEarly)) + " Hz -> open " +
              std::to_string(static_cast<int>(cOpen)) + " Hz, formant share " +
              std::to_string(static_cast<int>(100.0 * rOpen)) + "%)");
    }
}

void testLpcVocalTractAndReferenceTwins() {
    // 1. TmsChirpExciter: multi-rate / multi-f0 finiteness, zero-DC balance, and absence of F2 comb nulls
    for (float fs : {44100.0f, 48000.0f, 96000.0f}) {
        for (float f0 : {65.0f, 130.0f, 220.0f}) {
            TmsChirpExciter chirp;
            chirp.reset();
            const int nSamples = static_cast<int>(0.25f * fs);
            double sum = 0.0;
            float maxAbs = 0.0f;
            bool finite = true;
            for (int n = 0; n < nSamples; ++n) {
                const float y = chirp.tick(f0, fs);
                if (!std::isfinite(y)) finite = false;
                sum += y;
                maxAbs = std::max(maxAbs, std::fabs(y));
            }
            const float meanAbs = static_cast<float>(std::fabs(sum / static_cast<double>(nSamples)));
            check(finite && maxAbs > 0.25f && meanAbs < 0.025f,
                  "TmsChirpExciter clean zero-DC chirp at fs=" + std::to_string(static_cast<int>(fs)) +
                      " f0=" + std::to_string(static_cast<int>(f0)));
        }
    }

    // 2. LpcVocalTract continuous formant tracking (/a/ F2~1200 Hz vs /i/ F2~2350 Hz) + S&H stability
    {
        const float fs = 48000.0f;
        const int total = static_cast<int>(0.45f * fs);
        auto makeVowel = [&](float f1Hz, float f2Hz) {
            LpcVocalTract tract;
            tract.prepare(fs, 1696);
            PolyBlepOsc carrier;
            carrier.setFrequency(125.0f, fs);
            std::vector<float> out(static_cast<std::size_t>(total), 0.0f);
            for (int n = 0; n < total; ++n) {
                const float t = static_cast<float>(n) / fs;
                const float ph = std::fmod(t * 125.0f, 1.0f);
                const float decay = std::exp(-ph * 4.5f);
                const float mod = 0.55f * decay * std::sin(2.0f * kPi * f1Hz * t)
                                + 0.45f * decay * std::sin(2.0f * kPi * f2Hz * t);
                tract.pushModulator(mod);
                out[static_cast<std::size_t>(n)] = tract.processCarrier(carrier.tick(0.18f, 0.25f));
            }
            return out;
        };

        auto measureRegion = [&](const std::vector<float>& buf, int hzLo, int hzHi) {
            const int i0 = static_cast<int>(0.15f * fs);
            const int i1 = total - 256;
            double totalP = 0.0;
            for (int hz = hzLo; hz <= hzHi; hz += 50) {
                double re = 0.0, im = 0.0;
                const double w = 2.0 * static_cast<double>(kPi) * hz / fs;
                for (int n = i0; n < i1; ++n) {
                    const double x = buf[static_cast<std::size_t>(n)];
                    re += x * std::cos(w * n);
                    im -= x * std::sin(w * n);
                }
                totalP += re * re + im * im;
            }
            return totalP;
        };

        const auto outA = makeVowel(750.0f, 1200.0f);
        const auto outI = makeVowel(320.0f, 2350.0f);
        const double ratioA = measureRegion(outA, 2100, 2600) / std::max(1.0e-12, measureRegion(outA, 950, 1450));
        const double ratioI = measureRegion(outI, 2100, 2600) / std::max(1.0e-12, measureRegion(outI, 950, 1450));
        check(ratioI > 2.5 * ratioA,
              "LpcVocalTract discriminates continuous vowel formants /i/ vs /a/ (" +
                  std::to_string(ratioI) + " vs " + std::to_string(ratioA) + ")");

        LpcVocalTract shTract;
        shTract.prepare(fs, 1696);
        shTract.setSampleAndHoldRate(40.0f);
        bool shOk = true;
        for (int n = 0; n < 4800; ++n) {
            const float fn = static_cast<float>(n);
            shTract.pushModulator(0.4f * std::sin(2.0f * kPi * 900.0f * fn / fs));
            const float y = shTract.processCarrier(0.5f * std::sin(2.0f * kPi * 125.0f * fn / fs));
            if (!std::isfinite(y) || std::fabs(y) > 2.5f) shOk = false;
        }
        check(shOk, "LpcVocalTract 40 Hz sample-and-hold lattice stays finite and bounded");
    }

    // 3. ROBOT knob continuity fix in updateAutoTarget() on 11: DIGITAL LOVE (r=0 follows voice pitch; r=0.55 snaps A major)
    {
        const float fs = 48000.0f;
        const auto inVoice = tone(Wave::Saw, 200.0f, fs, 0.35f, 0.5f);
        auto runAtRobot = [&](float rVal) {
            auto eng = std::make_unique<RobovoxEngine>();
            eng->prepare(fs, 512);
            RobovoxParams p = kPresets[10].params;
            p.robot = rVal;
            eng->setParams(p);
            std::vector<float> l(inVoice.size()), r(inVoice.size());
            eng->process(inVoice.data(), l.data(), r.data(), static_cast<int>(inVoice.size()));
            return eng->getCarrierPitchNote();
        };
        const float p0 = runAtRobot(0.0f);
        const float p55 = runAtRobot(0.55f);
        check(p0 < 57.5f && p55 >= 58.5f && (p55 - p0) > 1.5f,
              "ROBOT knob smoothly controls pitch tracking vs A-major lock on Digital Love (r=0 -> " +
                  std::to_string(p0) + ", r=0.55 -> " + std::to_string(p55) + ")");
    }

    // 4. Band-limited realistic male voice check: 02 boosts <240 Hz sub-chest vs 03 Open.
    {
        constexpr float sr = 48000.0f;
        auto maleVoice = pseudoVoice(sr, 1.0f);
        CytomicSVF vocalTilt;
        vocalTilt.setCoefficients(750.0f, 0.7071f, sr);
        for (float& s : maleVoice) {
            s = vocalTilt.lowpass(s);
        }
        const auto outApe = renderEngine(maleVoice, sr, kPresets[1].params, {512});
        const auto outOpen = renderEngine(maleVoice, sr, kPresets[2].params, {512});
        CytomicSVF lpApe, lpOpen;
        lpApe.setCoefficients(240.0f, 0.7071f, sr);
        lpOpen.setCoefficients(240.0f, 0.7071f, sr);
        double subApe = 0.0, totApe = 0.0;
        double subOpen = 0.0, totOpen = 0.0;
        for (std::size_t i = 0; i < outApe.size(); ++i) {
            const float la = lpApe.lowpass(outApe[i]);
            const float lo = lpOpen.lowpass(outOpen[i]);
            const float syl = std::fmod(static_cast<float>(i) / sr, 0.4f);
            if (i < 2400 || syl >= 0.24f) continue;
            subApe += static_cast<double>(la) * la;
            totApe += static_cast<double>(outApe[i]) * outApe[i];
            subOpen += static_cast<double>(lo) * lo;
            totOpen += static_cast<double>(outOpen[i]) * outOpen[i];
        }
        const double subShareApe = subApe / std::max(1.0e-12, totApe);
        const double subShareOpen = subOpen / std::max(1.0e-12, totOpen);
        check(subShareApe > 1.12 * subShareOpen,
              "Band-limited male voice: 02 Apeman sub-chest (<240Hz) share (" + std::to_string(subShareApe) +
                  ") exceeds 1.12x 03 Open (" + std::to_string(subShareOpen) + ")");
    }
}

void testHardwareCircuitQuasiPhysical() {
    constexpr float fs = 48000.0f;

    // 1. Preset 15 (FASTER STRONGER LPC) metadata, aliases, and orthogonal talker target isolation
    check(std::string_view(kPresets[14].id) == "faster_stronger", "kPresets[14].id == 'faster_stronger'");
    check(std::string_view(kPresets[14].name) == "15: FASTER STRONGER LPC", "kPresets[14].name == '15: FASTER STRONGER LPC'");
    check(std::string_view(kPresets[14].shortName) == "FAST LPC", "kPresets[14].shortName == 'FAST LPC'");
    check(kPresets[14].params.carrier == CarrierModel::DigitechTalker,
          "kPresets[14].params.carrier == CarrierModel::DigitechTalker");
    for (const char* alias : {"15", "faster_stronger", "15: FASTER STRONGER LPC", "harder_better", "hbfs", "talker", "digitech", "nuvo", "lpc24", "15: HARDER BETTER TALKER"}) {
        check(findPresetIndex(alias) == 14, std::string("findPresetIndex('") + alias + "') == 14");
    }
    {
        bool othersZero = true;
        for (std::size_t idx = 0; idx < 14; ++idx) {
            RobovoxEngine e;
            e.setParams(kPresets[idx].params);
            if (e.computeEngineTargets().talker != 0.0f) othersZero = false;
        }
        RobovoxEngine e15;
        e15.setParams(kPresets[14].params);
        const auto t15 = e15.computeEngineTargets();
        check(othersZero && !t15.effRetro && std::fabs(t15.talker - 1.0f) < 1.0e-5f &&
                  t15.korg == 0.0f && t15.df == 0.0f && t15.fm == 0.0f && t15.chip == 0.0f,
              "CarrierModel::DigitechTalker isolates targets.talker=1.0f on Preset 15 and 0.0f on Presets 01..14");
    }

    // 2. LPC-24 wideband (14.5 kHz) vs narrowband (4.8 kHz) high-band (6..9 kHz) formant transmission
    {
        auto measureHighBandShare = [&](bool wideband) {
            LpcVocalTract tract;
            tract.prepare(fs, 1696);
            tract.setWidebandMode(wideband);
            tract.setParcorCoarseMode(!wideband);
            const int total = static_cast<int>(0.40f * fs);
            std::vector<float> out(static_cast<std::size_t>(total), 0.0f);
            CytomicSVF formLp, formBp;
            formLp.setCoefficients(700.0f, 3.0f, fs);
            formBp.setCoefficients(7500.0f, 4.0f, fs);
            uint32_t modRng = 0xCAFEBABEu;
            uint32_t carRng = 0x87654321u;
            for (int n = 0; n < total; ++n) {
                modRng = modRng * 1664525u + 1013904223u;
                carRng = carRng * 1664525u + 1013904223u;
                const float wm = static_cast<float>(static_cast<int32_t>(modRng >> 8) - 8388608) / 8388608.0f;
                const float wc = static_cast<float>(static_cast<int32_t>(carRng >> 8) - 8388608) / 8388608.0f;
                // Modulator combines voiced 700 Hz chest formant + crisp 7.5 kHz upper vocal/consonant formant
                const float mod = 0.25f * formLp.bandpassNorm(wm) + 0.75f * formBp.bandpassNorm(wm);
                tract.pushModulator(mod);
                // Spectrally flat broadband carrier excitation across 0..24 kHz
                out[static_cast<std::size_t>(n)] = tract.processCarrier(0.28f * wc);
            }
            CytomicSVF bpOut;
            bpOut.setCoefficients(7500.0f, 1.8f, fs);
            double highE = 0.0, totE = 0.0;
            for (int n = static_cast<int>(0.15f * fs); n < total; ++n) {
                const float y = out[static_cast<std::size_t>(n)];
                const float yh = bpOut.bandpassNorm(y);
                highE += static_cast<double>(yh) * yh;
                totE += static_cast<double>(y) * y;
            }
            return highE / std::max(1.0e-12, totE);
        };
        const double wbShare = measureHighBandShare(true);
        const double nbShare = measureHighBandShare(false);
        check(wbShare > 0.20 && wbShare > nbShare * 2.5,
              "LPC-24 wideband (14.5 kHz) transmits >2.5x 7.5 kHz vocal formant share vs narrowband TMS (" +
                  std::to_string(wbShare) + " vs " + std::to_string(nbShare) + ")");
    }

    // 3. DigiTech Talker Preset 15: block invariance (1 vs 512), 0 extra latency, NuVo sibilant bypass, & 44.1..384 kHz
    {
        const auto v48 = pseudoVoice(fs, 1.0f);
        const auto b1 = renderEngine(v48, fs, kPresets[14].params, {1});
        const auto b512 = renderEngine(v48, fs, kPresets[14].params, {512});
        float maxDiff = 0.0f;
        for (std::size_t i = 0; i < b1.size(); ++i) maxDiff = std::max(maxDiff, std::fabs(b1[i] - b512[i]));
        check(maxDiff < 1.0e-5f,
              "15: HARDER BETTER TALKER block invariance (1 vs 512 samples max diff " + std::to_string(maxDiff) + ")");

        // Unvoiced fricative burst (/s/ ~6.5 kHz) must propagate HF energy via NuVo unvoiced sibilant bypass
        std::vector<float> sibilant(static_cast<std::size_t>(0.35f * fs), 0.0f);
        uint32_t rng = 0x13579BDFu;
        CytomicSVF sibBp;
        sibBp.setCoefficients(6500.0f, 1.5f, fs);
        for (std::size_t i = 0; i < sibilant.size(); ++i) {
            rng = rng * 1664525u + 1013904223u;
            const float white = static_cast<float>(static_cast<int32_t>(rng >> 8) - 8388608) / 8388608.0f;
            sibilant[i] = 0.45f * sibBp.bandpassNorm(white);
        }
        const auto sibOut = renderEngine(sibilant, fs, kPresets[14].params, {256});
        CytomicSVF sibCheckHp;
        sibCheckHp.setCoefficients(3200.0f, 0.7071f, fs);
        double sibHfE = 0.0;
        for (std::size_t i = 2400; i < sibOut.size(); ++i) {
            const float h = sibCheckHp.highpass(sibOut[i]);
            sibHfE += static_cast<double>(h) * h;
        }
        const float sibHfRms = static_cast<float>(std::sqrt(sibHfE / static_cast<double>(sibOut.size() - 2400)));
        check(sibHfRms > 0.01f,
              "DigiTech Talker NuVo unvoiced sibilant bypass preserves >3.2 kHz /s/ crispness (RMS " +
                  std::to_string(toDb(sibHfRms)) + " dBFS)");

        RobovoxEngine latRef, latTalker;
        latRef.prepare(fs, 256);
        latRef.setParams(kPresets[0].params);
        latTalker.prepare(fs, 256);
        latTalker.setParams(kPresets[14].params);
        check(latTalker.getLatencySamples() == latRef.getLatencySamples(),
              "DigiTech Talker introduces 0 additional latency samples");

        for (float sr : {44100.0f, 48000.0f, 96000.0f, 192000.0f, 384000.0f}) {
            const auto v = pseudoVoice(sr, 0.35f);
            std::vector<float> outR;
            const auto outL = renderEngine(v, sr, kPresets[14].params, {256}, &outR);
            bool ok = true;
            for (std::size_t i = 0; i < outL.size(); ++i) {
                if (!std::isfinite(outL[i]) || !std::isfinite(outR[i])) { ok = false; break; }
            }
            const float pk = std::max(peak(outL), peak(outR));
            check(ok && pk > 0.02f && pk < 1.0f,
                  "15: HARDER BETTER TALKER finite & bounded up to 384 kHz (sr=" +
                      std::to_string(static_cast<int>(sr)) + ", peak " + std::to_string(toDb(pk)) + " dBFS)");
        }
    }

    // 4. TalkboxTubeModel: EV 1823M 430 Hz protection HPF & 1/4-wave tube comb resonances
    {
        TalkboxTubeModel tube;
        tube.prepare(fs);
        tube.setTalkboxMorph(1.0f);
        auto measureSine = [&](float hz) {
            tube.reset();
            double e = 0.0;
            const int n = 7200;
            for (int i = 0; i < n; ++i) {
                const float x = 0.35f * std::sin(2.0f * kPi * hz * static_cast<float>(i) / fs);
                const float y = tube.process(x);
                if (i >= 2400) e += static_cast<double>(y) * y;
            }
            return std::sqrt(e / (n - 2400));
        };
        const double r100 = measureSine(100.0f);
        const double r589 = measureSine(589.0f);  // odd 11*(c/4L) quarter-wave peak
        const double r536 = measureSine(536.0f);  // even 10*(c/4L) quarter-wave trough
        check(r100 < r589 * 0.25 && r589 > r536 * 1.15,
              "TalkboxTubeModel enforces 430 Hz driver HPF (100 Hz vs 589 Hz ratio " +
                  std::to_string(r100 / std::max(1.0e-12, r589)) + ") and 2L/c comb peak > notch (" +
                  std::to_string(r589) + " vs " + std::to_string(r536) + ")");
    }

    // 5. All carrier engines & StereoChorus modes remain finite up to 384 kHz
    for (int presetIdx : {8, 9, 11, 12, 13, 14}) {
        const auto v384 = pseudoVoice(384000.0f, 0.15f);
        auto eng384 = std::make_unique<RobovoxEngine>();
        eng384->prepare(384000.0f, 512);
        const auto& pr = kPresets[static_cast<std::size_t>(presetIdx)].params;
        eng384->setParams(pr);
        if (pr.mode == Mode::Manual) {
            eng384->noteOn(48, 0.9f);
            eng384->noteOn(52, 0.9f);
            eng384->noteOn(55, 0.9f);
        }
        std::vector<float> l(v384.size()), r(v384.size());
        for (std::size_t pos = 0; pos < v384.size(); pos += 512) {
            const int n = static_cast<int>(std::min<std::size_t>(512, v384.size() - pos));
            eng384->process(v384.data() + pos, l.data() + pos, r.data() + pos, n);
        }
        bool ok = true;
        for (std::size_t i = 0; i < l.size(); ++i) {
            if (!std::isfinite(l[i]) || !std::isfinite(r[i])) { ok = false; break; }
        }
        const float pk = std::max(peak(l), peak(r));
        check(ok && pk > 0.01f && pk < 1.0f,
              std::string("Preset [") + std::to_string(presetIdx + 1) + "] " +
                  kPresets[static_cast<std::size_t>(presetIdx)].name + " stable at 384 kHz (peak " +
                  std::to_string(toDb(pk)) + " dBFS)");
    }

    // 6. VP-330 vs KLM-61 StereoChorus distinct stereo signatures
    {
        auto measureSideRms = [&](float korgMorph) {
            StereoChorus ch;
            ch.prepare(fs);
            ch.setAmount(0.7f);
            ch.setKorgMorph(korgMorph);
            double sideSq = 0.0;
            const int total = static_cast<int>(0.6f * fs);
            for (int n = 0; n < total; ++n) {
                const float x = 0.3f * std::sin(2.0f * kPi * 440.0f * static_cast<float>(n) / fs);
                float l = 0.0f, r = 0.0f;
                ch.tick(x, l, r);
                if (n >= 4800) {
                    const double d = static_cast<double>(l - r);
                    sideSq += d * d;
                }
            }
            return std::sqrt(sideSq / static_cast<double>(total - 4800));
        };
        const double vpSide = measureSideRms(0.0f);
        const double klmSide = measureSideRms(1.0f);
        check(vpSide > 0.01 && klmSide > 0.01 && std::abs(vpSide - klmSide) > 0.002,
              "StereoChorus separates VP-330 (MN3004+MN3009) & PS-3100 KLM-61/76 (3-phase) stereo signatures (" +
                  std::to_string(vpSide) + " vs " + std::to_string(klmSide) + ")");
    }

    // Sub-test 7: VP-330 KLM-151 passive RC charge/discharge ramp & Manual 4' ensemble distinction
    {
        double diffSq = 0.0;
        for (int i = 0; i < 1024; ++i) {
            const float ph = static_cast<float>(i) / 1024.0f;
            const float linSaw = PolyBlepOsc::evalSaw(ph, 1.0f / 1024.0f);
            const float rcRamp = PolyBlepOsc::evalRcRamp(ph, 1.0f / 1024.0f, 0.36f);
            const double d = static_cast<double>(rcRamp - linSaw);
            diffSq += d * d;
        }
        const double rcDiffRms = std::sqrt(diffSq / 1024.0);
        check(rcDiffRms > 0.03 && rcDiffRms < 0.35,
              "PolyBlepOsc::evalRcRamp imparts passive RC curvature distinct from linear saw (" +
                  std::to_string(rcDiffRms) + ")");

        auto runKlingKlang = [](Mode mode) {
            RobovoxEngine eng;
            eng.prepare(48000.0, 256);
            auto p = kPresets[9].params;  // 10: KLING KLANG STRINGS
            p.mode = mode;
            eng.setParams(p);
            if (mode == Mode::Manual) {
                eng.noteOn(57, 1.0f);  // A3
            }
            std::vector<float> in(9600), outL(9600), outR(9600);
            for (int i = 0; i < 9600; ++i) {
                const float t = static_cast<float>(i) / 48000.0f;
                in[static_cast<size_t>(i)] =
                    0.35f * std::sin(2.0f * kPi * 220.0f * t) + 0.18f * std::sin(2.0f * kPi * 660.0f * t);
            }
            for (int off = 0; off < 9600; off += 256) {
                const int n = std::min(256, 9600 - off);
                eng.process(in.data() + off, outL.data() + off, outR.data() + off, n);
            }
            return outL;
        };
        const auto kkManual = runKlingKlang(Mode::Manual);
        const auto kkAuto = runKlingKlang(Mode::Auto);
        double kkDiffSq = 0.0;
        bool kkFinite = true;
        for (size_t i = 2400; i < kkManual.size(); ++i) {
            if (!std::isfinite(kkManual[i]) || !std::isfinite(kkAuto[i])) {
                kkFinite = false;
            }
            const double d = static_cast<double>(kkManual[i] - kkAuto[i]);
            kkDiffSq += d * d;
        }
        check(kkFinite, "VP-330 Manual/Auto outputs are finite");
        const double kkDiff = std::sqrt(kkDiffSq / static_cast<double>(kkManual.size() - 2400));
        check(kkDiff > 0.01,
              "VP-330 KLM-151 Manual 8'+4' RC ramp strings differ cleanly from Auto 3xOsc (" +
                  std::to_string(kkDiff) + ")");
    }

    // Sub-test 8: Isolated talkerTract_ prevents wideband/narrowband lpcTract_ reset clicks across full automation range
    {
        auto renderSwitchFull = [](const RobovoxParams& pA, const RobovoxParams& pB) {
            RobovoxEngine eng;
            eng.prepare(48000.0, 128);
            constexpr int kTotal = 48000;
            constexpr int kSw1 = 16000;
            constexpr int kSw2 = 28000;
            std::vector<float> in(kTotal), outL(kTotal), outR(kTotal);
            for (int i = 0; i < kTotal; ++i) {
                const float t = static_cast<float>(i) / 48000.0f;
                in[static_cast<size_t>(i)] =
                    0.35f * std::sin(2.0f * kPi * 145.0f * t) + 0.22f * std::sin(2.0f * kPi * 520.0f * t) +
                    0.12f * std::sin(2.0f * kPi * 1650.0f * t);
            }
            eng.setParams(pA);
            for (int off = 0; off < kTotal; off += 128) {
                if (off == kSw1) eng.setParams(pB);
                if (off == kSw2) eng.setParams(pA);
                const int n = std::min(128, kTotal - off);
                eng.process(in.data() + off, outL.data() + off, outR.data() + off, n);
            }
            double fullMaxStep = 0.0;
            double switchMaxStep = 0.0;
            double rms = 0.0;
            bool finite = true;
            for (int i = 4000; i < kTotal; ++i) {
                if (!std::isfinite(outL[static_cast<size_t>(i)]) || !std::isfinite(outR[static_cast<size_t>(i)])) {
                    finite = false;
                }
                const double step = std::abs(
                    static_cast<double>(outL[static_cast<size_t>(i)] - outL[static_cast<size_t>(i - 1)]));
                fullMaxStep = std::max(fullMaxStep, step);
                if (i >= kSw1 - 4 && i <= kSw1 + 4096) {
                    switchMaxStep = std::max(switchMaxStep, step);
                }
                if (i >= kSw2 - 4 && i <= kSw2 + 4096) {
                    switchMaxStep = std::max(switchMaxStep, step);
                }
                rms += static_cast<double>(outL[static_cast<size_t>(i)]) * outL[static_cast<size_t>(i)];
            }
            rms = std::sqrt(rms / static_cast<double>(kTotal - 4000));
            return std::tuple<bool, double, double, double>{finite, fullMaxStep, switchMaxStep, rms};
        };

        auto p01Talker = kPresets[0].params;
        p01Talker.carrier = CarrierModel::DigitechTalker;
        const auto [fin01, full01, sw01, rms01] = renderSwitchFull(kPresets[0].params, p01Talker);
        check(fin01 && rms01 > 0.02 && full01 < 0.08 && sw01 < 0.08,
              "Carrier Auto <-> DigitechTalker stays click-free across full crossfade (maxStep=" +
                  std::to_string(full01) + ")");

        const auto [fin14, full14, sw14, rms14] = renderSwitchFull(kPresets[13].params, kPresets[14].params);
        check(fin14 && rms14 > 0.02 && full14 < 0.12 && sw14 < 0.12,
              "Preset 14 (Korg) <-> Preset 15 (Talker) stays click-free across full crossfade (maxStep=" +
                  std::to_string(full14) + ")");

        const auto [fin02, full02, sw02, rms02] = renderSwitchFull(kPresets[1].params, kPresets[14].params);
        check(fin02 && rms02 > 0.02 && full02 < 0.35,
              "Preset 02 (Retro) <-> Preset 15 (Talker) stays finite & bounded across mode boundary (maxStep=" +
                  std::to_string(full02) + ")");
    }
}

void testEuroVocalist() {
    constexpr float fs = 48000.0f;

    // 1. Preset 16 metadata, aliases, and orthogonal targets.vocalist isolation
    check(std::string_view(kPresets[15].id) == "euro_blue", "kPresets[15].id == 'euro_blue'");
    check(std::string_view(kPresets[15].name) == "16: EURO BLUE 98", "kPresets[15].name == '16: EURO BLUE 98'");
    check(std::string_view(kPresets[15].shortName) == "EURO BLUE", "kPresets[15].shortName == 'EURO BLUE'");
    check(kPresets[15].params.carrier == CarrierModel::EuroVocalist,
          "kPresets[15].params.carrier == CarrierModel::EuroVocalist");
    for (const char* alias : {"16", "euro_blue", "16: EURO BLUE 98", "blue_da_ba_dee", "blue", "blue65", "im_blue", "eiffel", "eiffel65", "vocalist"}) {
        check(findPresetIndex(alias) == 15, std::string("findPresetIndex('") + alias + "') == 15");
    }
    {
        bool othersZero = true;
        for (std::size_t idx = 0; idx < 15; ++idx) {
            RobovoxEngine e;
            e.setParams(kPresets[idx].params);
            if (e.computeEngineTargets().vocalist != 0.0f) othersZero = false;
        }
        RobovoxEngine e16;
        e16.setParams(kPresets[15].params);
        const auto t16 = e16.computeEngineTargets();
        check(othersZero && !t16.effRetro && std::fabs(t16.vocalist - 1.0f) < 1.0e-5f &&
                  t16.talker == 0.0f && t16.korg == 0.0f && t16.df == 0.0f && t16.fm == 0.0f && t16.chip == 0.0f,
              "CarrierModel::EuroVocalist isolates targets.vocalist=1.0f on Preset 16 and 0.0f on Presets 01..15");
    }

    // 2. G-minor scale snapping check (all 12 pitch classes map to {C, D, Eb, F, G, A, Bb})
    {
        bool allGm = true;
        static constexpr std::array<int, 7> kGm{{0, 2, 3, 5, 7, 9, 10}};
        for (int m = 44; m <= 72; ++m) {
            const float sn = RobovoxEngine::snapGMinorEuro(static_cast<float>(m));
            const int pc = ((static_cast<int>(std::round(sn)) % 12) + 12) % 12;
            if (!RobovoxEngine::containsPitchClass(kGm.data(), static_cast<int>(kGm.size()), pc)) {
                allGm = false;
            }
        }
        check(allGm, "snapGMinorEuro strictly snaps MIDI notes 44..72 to G natural minor");
    }

    // 3. Auto G-minor render, block invariance (1 vs 512), 0 extra latency, & 44.1..384 kHz stability
    {
        const auto v48 = pseudoVoice(fs, 1.0f);
        const auto b1 = renderEngine(v48, fs, kPresets[15].params, {1});
        const auto b512 = renderEngine(v48, fs, kPresets[15].params, {512});
        float maxDiff = 0.0f;
        for (std::size_t i = 0; i < b1.size(); ++i) maxDiff = std::max(maxDiff, std::fabs(b1[i] - b512[i]));
        check(maxDiff < 1.0e-5f,
              "16: BLUE DA BA DEE block invariance (1 vs 512 samples max diff " + std::to_string(maxDiff) + ")");

        RobovoxEngine latRef, latVoc;
        latRef.prepare(fs, 256);
        latRef.setParams(kPresets[0].params);
        latVoc.prepare(fs, 256);
        latVoc.setParams(kPresets[15].params);
        check(latVoc.getLatencySamples() == latRef.getLatencySamples(),
              "EuroVocalist introduces 0 additional latency samples");

        for (float sr : {44100.0f, 48000.0f, 96000.0f, 192000.0f, 384000.0f}) {
            const auto v = pseudoVoice(sr, 0.35f);
            std::vector<float> outR;
            const auto outL = renderEngine(v, sr, kPresets[15].params, {256}, &outR);
            bool ok = true;
            for (std::size_t i = 0; i < outL.size(); ++i) {
                if (!std::isfinite(outL[i]) || !std::isfinite(outR[i])) { ok = false; break; }
            }
            const float pk = std::max(peak(outL), peak(outR));
            check(ok && pk > 0.02f && pk < 1.0f,
                  "16: BLUE DA BA DEE finite & bounded up to 384 kHz (sr=" +
                      std::to_string(static_cast<int>(sr)) + ", peak " + std::to_string(toDb(pk)) + " dBFS)");
        }
    }

    // 4. Manual 3-note G-minor chord harmonization vs 0-note silence, plus unvoiced sibilant pass-through
    {
        auto eng = std::make_unique<RobovoxEngine>();
        eng->prepare(fs, 256);
        RobovoxParams pm = kPresets[15].params;
        pm.mode = Mode::Manual;
        pm.chorus = 0.0f;
        eng->setParams(pm);

        const auto v = pseudoVoice(fs, 0.40f);
        std::vector<float> silentL(v.size()), silentR(v.size());
        eng->process(v.data(), silentL.data(), silentR.data(), static_cast<int>(v.size()));
        const float pkSilent = peak(silentL);

        eng->reset();
        eng->noteOn(55, 0.9f);  // G3
        eng->noteOn(58, 0.9f);  // Bb3
        eng->noteOn(62, 0.9f);  // D4
        std::vector<float> chordL(v.size()), chordR(v.size());
        eng->process(v.data(), chordL.data(), chordR.data(), static_cast<int>(v.size()));
        const float pkChord = peak(chordL);
        check(pkSilent < 1.0e-4f && pkChord > 0.05f && pkChord < 1.0f,
              "EuroVocalist Manual mode is silent without held notes (" + std::to_string(toDb(pkSilent)) +
                  " dBFS) and harmonizes Gm triad cleanly (" + std::to_string(toDb(pkChord)) + " dBFS)");

        // Unvoiced /s/ (~6.5 kHz) pass-through check in Auto mode
        std::vector<float> sibilant(static_cast<std::size_t>(0.35f * fs), 0.0f);
        uint32_t rng = 0x13579BDFu;
        CytomicSVF sibBp;
        sibBp.setCoefficients(6500.0f, 1.5f, fs);
        for (std::size_t i = 0; i < sibilant.size(); ++i) {
            rng = rng * 1664525u + 1013904223u;
            const float white = static_cast<float>(static_cast<int32_t>(rng >> 8) - 8388608) / 8388608.0f;
            sibilant[i] = 0.45f * sibBp.bandpassNorm(white);
        }
        const auto sibOut = renderEngine(sibilant, fs, kPresets[15].params, {256});
        CytomicSVF sibHp;
        sibHp.setCoefficients(3200.0f, 0.7071f, fs);
        double sibE = 0.0;
        for (std::size_t i = 2400; i < sibOut.size(); ++i) {
            const float h = sibHp.highpass(sibOut[i]);
            sibE += static_cast<double>(h) * h;
        }
        const float sibRms = static_cast<float>(std::sqrt(sibE / static_cast<double>(sibOut.size() - 2400)));
        check(sibRms > 0.008f,
              "EuroVocalist unvoiced sibilant bypass preserves >3.2 kHz /s/ articulation (RMS " +
                  std::to_string(toDb(sibRms)) + " dBFS)");
    }

    // 5. Smooth click-free crossfade across Auto <-> EuroVocalist boundary
    {
        auto p01Voc = kPresets[0].params;
        p01Voc.carrier = CarrierModel::EuroVocalist;
        RobovoxEngine eng;
        eng.prepare(fs, 128);
        constexpr int kTotal = 48000;
        std::vector<float> in(kTotal), outL(kTotal), outR(kTotal);
        for (int i = 0; i < kTotal; ++i) {
            const float t = static_cast<float>(i) / fs;
            in[static_cast<std::size_t>(i)] =
                0.35f * std::sin(2.0f * kPi * 155.0f * t) + 0.22f * std::sin(2.0f * kPi * 620.0f * t);
        }
        eng.setParams(kPresets[0].params);
        for (int off = 0; off < kTotal; off += 128) {
            if (off == 16000) eng.setParams(p01Voc);
            if (off == 28000) eng.setParams(kPresets[0].params);
            const int n = std::min(128, kTotal - off);
            eng.process(in.data() + off, outL.data() + off, outR.data() + off, n);
        }
        double maxStep = 0.0;
        bool finite = true;
        for (int i = 4000; i < kTotal; ++i) {
            const auto ui = static_cast<std::size_t>(i);
            if (!std::isfinite(outL[ui]) || !std::isfinite(outR[ui])) finite = false;
            maxStep = std::max(maxStep, std::abs(static_cast<double>(outL[ui] - outL[ui - 1])));
        }
        check(finite && maxStep < 0.14,
              "Carrier Auto <-> EuroVocalist stays click-free across full crossfade (maxStep=" +
                  std::to_string(maxStep) + ")");
    }
}

void testScaleQuantizer() {
    // 1. All 12 roots for Major, NaturalMinor, MinorPentatonic, Chromatic, FixedMonotone
    bool allScalesOk = true;
    static constexpr std::array<int, 7> kMaj{{0, 2, 4, 5, 7, 9, 11}};
    static constexpr std::array<int, 7> kMin{{0, 2, 3, 5, 7, 8, 10}};
    static constexpr std::array<int, 5> kPent{{0, 3, 5, 7, 10}};
    for (int root = 0; root < 12; ++root) {
        for (int m = 36; m <= 72; ++m) {
            const int smaj = static_cast<int>(std::round(ScaleQuantizer::snap(static_cast<float>(m), ScaleId::Major, root)));
            const int smin = static_cast<int>(std::round(ScaleQuantizer::snap(static_cast<float>(m), ScaleId::NaturalMinor, root)));
            const int spent = static_cast<int>(std::round(ScaleQuantizer::snap(static_cast<float>(m), ScaleId::MinorPentatonic, root)));
            const int smono = static_cast<int>(std::round(ScaleQuantizer::snap(static_cast<float>(m), ScaleId::FixedMonotone, root)));
            if (!ScaleQuantizer::containsPitchClass(kMaj.data(), 7, ScaleQuantizer::normalizePc(smaj - root))) allScalesOk = false;
            if (!ScaleQuantizer::containsPitchClass(kMin.data(), 7, ScaleQuantizer::normalizePc(smin - root))) allScalesOk = false;
            if (!ScaleQuantizer::containsPitchClass(kPent.data(), 5, ScaleQuantizer::normalizePc(spent - root))) allScalesOk = false;
            if (smono != 48 + root) allScalesOk = false;
        }
    }
    check(allScalesOk, "ScaleQuantizer snaps all 12 roots across Major/NaturalMinor/MinorPentatonic/FixedMonotone");

    // 2. Engine scale override & loudness trim behavior
    RobovoxEngine eng;
    eng.prepare(48000.0, 256);
    eng.setScaleOverride({ScaleId::FixedMonotone, 7});  // G3 monotone (MIDI 55)
    eng.setLoudnessTrimDb(-3.0f);
    check(eng.scaleOverride().scale == ScaleId::FixedMonotone && eng.scaleOverride().rootPc == 7,
          "RobovoxEngine stores ScaleConfig override");
    check(std::fabs(eng.loudnessTrimDb() + 3.0f) < 1e-5f, "RobovoxEngine stores loudnessTrimDb");
    const auto v = pseudoVoice(48000.0f, 0.4f);
    std::vector<float> outL(v.size()), outR(v.size());
    eng.process(v.data(), outL.data(), outR.data(), static_cast<int>(v.size()));
    check(std::isfinite(peak(outL)) && peak(outL) > 0.01f && std::fabs(eng.getCarrierPitchNote() - 55.0f) < 1.5f,
          "FixedMonotone root=G (pc=7) locks Auto carrier pitch near MIDI 55");
}

void testTrack2Features() {
    constexpr float fs = 48000.0f;

    // 1. Live Zero-Latency mode: reports 0 samples and responds immediately to MIDI note-on
    {
        RobovoxEngine eng;
        eng.prepare(fs, 256);
        check(eng.getLatencySamples() > 0, "default mode reports non-zero pitch lookahead latency");
        eng.setLowLatencyMode(true);
        check(eng.isLowLatencyMode() && eng.getLatencySamples() == 0, "Live Zero-Latency mode reports 0 samples");
        RobovoxParams p = kPresets[0].params;
        p.mode = Mode::Manual;
        p.consonant = 0.0f;
        eng.setParams(p);
        eng.noteOn(60, 0.9f);
        const auto v = pseudoVoice(fs, 0.25f);
        std::vector<float> outL(v.size()), outR(v.size());
        eng.process(v.data(), outL.data(), outR.data(), static_cast<int>(v.size()));
        check(std::isfinite(peak(outL)) && peak(outL) > 0.02f, "Live Zero-Latency Manual mode produces immediate finite audio");
    }

    // 2. External Sidechain carrier processing: silent carrier -> silence; active carrier -> modulated audio
    {
        RobovoxEngine eng;
        eng.prepare(fs, 256);
        RobovoxParams p = kPresets[0].params;
        p.consonant = 0.0f;
        p.mix = 1.0f;
        eng.setParams(p);
        const auto mod = pseudoVoice(fs, 0.35f);
        std::vector<float> zeroCar(mod.size(), 0.0f);
        std::vector<float> sawCar(mod.size(), 0.0f);
        for (std::size_t i = 0; i < sawCar.size(); ++i) {
            const float ph = std::fmod(static_cast<float>(i) * 220.0f / fs, 1.0f);
            sawCar[i] = 0.4f * (2.0f * ph - 1.0f);
        }
        std::vector<float> outZeroL(mod.size()), outZeroR(mod.size()), outCarL(mod.size()), outCarR(mod.size());
        eng.processWithSidechain(mod.data(), zeroCar.data(), outZeroL.data(), outZeroR.data(), static_cast<int>(mod.size()));
        eng.reset();
        eng.processWithSidechain(mod.data(), sawCar.data(), outCarL.data(), outCarR.data(), static_cast<int>(mod.size()));
        check(peak(outZeroL) < 1e-4f && peak(outCarL) > 0.02f && std::isfinite(peak(outCarL)),
              "External Sidechain carrier drives vocoder synthesis cleanly (silent when carrier=0)");
    }

    // 3. Hardware circuit options: Heil Talk Box 400 Hz HPF rolloff, VSM-201 pause gate, KLM-62 asymmetric vactrol
    {
        RobovoxEngine eng;
        eng.prepare(fs, 256);
        eng.setHardwareCircuitOptions({true, 400.0f, true});
        const auto opts = eng.hardwareCircuitOptions();
        check(opts.vsm201PauseGate && std::fabs(opts.heilDriverHpfHz - 400.0f) < 1e-3f && opts.korgVactrolAsym,
              "HardwareCircuitOptions stores VSM-201 / Heil HPF / KLM-62 settings");

        // Silence/noise floor input should be gated down by VSM-201 pause gate
        std::vector<float> quiet(static_cast<std::size_t>(0.3f * fs), 0.001f);
        std::vector<float> qL(quiet.size()), qR(quiet.size());
        eng.process(quiet.data(), qL.data(), qR.data(), static_cast<int>(quiet.size()));
        float tailPeak = 0.0f;
        for (std::size_t i = quiet.size() / 2; i < quiet.size(); ++i) tailPeak = std::max(tailPeak, std::fabs(qL[i]));
        check(tailPeak < 0.01f, "VSM-201 B112 pause gate suppresses below-threshold idle floor");

        // Active speech input stays finite and audible with all 3 circuit options enabled
        const auto v = pseudoVoice(fs, 0.35f);
        std::vector<float> outL(v.size()), outR(v.size());
        eng.process(v.data(), outL.data(), outR.data(), static_cast<int>(v.size()));
        check(std::isfinite(peak(outL)) && peak(outL) > 0.02f, "Hardware circuit options stay finite and audible on voice input");
    }
}

void testV2RouterAndEngines() {
    constexpr float fs = 48000.0f;
    const auto voice = pseudoVoice(fs, 0.45f);

    // 1. 10 ms click-free crossfade across all 4 engines + zero steady-state idle ticks
    {
        RobovoxEngine eng;
        eng.prepare(fs, 256);
        RobovoxParams p = kPresets[0].params;
        p.consonant = 0.0f;
        p.mix = 1.0f;
        eng.setParams(p);

        const int seg = 2400;  // 50 ms per segment (> 10 ms xfade)
        const std::array<VoiceEngineId, 5> seq{{
            VoiceEngineId::LegacyAuto,
            VoiceEngineId::EuroVocalistDirect,
            VoiceEngineId::SamplingGlitch,
            VoiceEngineId::MetallicDroid,
            VoiceEngineId::LegacyAuto,
        }};
        std::vector<float> outL(static_cast<std::size_t>(seg * 5)), outR(static_cast<std::size_t>(seg * 5));
        double maxStep = 0.0;
        bool finite = true;
        std::size_t pos = 0;
        for (std::size_t s = 0; s < seq.size(); ++s) {
            eng.setVoiceEngine(seq[s]);
            for (int i = 0; i < seg; ++i, ++pos) {
                const float x = voice[pos % voice.size()];
                eng.process(&x, &outL[pos], &outR[pos], 1);
                if (!std::isfinite(outL[pos]) || !std::isfinite(outR[pos])) finite = false;
                if (pos > 4000) {
                    maxStep = std::max(maxStep, std::abs(static_cast<double>(outL[pos] - outL[pos - 1])));
                }
            }
            if (s > 0) {
                check(!eng.isEngineCrossfading(), "10 ms crossfade completes cleanly within 50 ms segment");
            }
        }
        check(finite && maxStep < 0.25, "v2 VoiceEngineRouter switches across all 4 engines click-free (maxStep=" +
                                              std::to_string(maxStep) + ")");

        // Steady-state idle engine tick count must NOT increase after crossfade finishes
        const std::uint64_t ticksBefore = eng.routerInactiveTicks();
        std::vector<float> tmpL(512), tmpR(512);
        eng.process(voice.data(), tmpL.data(), tmpR.data(), 512);
        check(eng.routerInactiveTicks() == ticksBefore,
              "steady-state VoiceEngineRouter executes ONLY active engine (0 idle ticks)");
    }

    // 2. Carrier-less engines: Auto voice output, digital-silence safety, Manual 0-note silence & MIDI note-60 harmony
    for (VoiceEngineId eid : {VoiceEngineId::EuroVocalistDirect, VoiceEngineId::SamplingGlitch, VoiceEngineId::MetallicDroid}) {
        RobovoxEngine eng;
        eng.prepare(fs, 256);
        eng.setVoiceEngine(eid);
        RobovoxParams p = kPresets[0].params;
        p.consonant = 0.0f;
        p.mix = 1.0f;
        p.robot = 0.85f;
        p.resonance = 12.5f;
        p.datarate = 72.0f;
        eng.setParams(p);

        // Auto voice output
        std::vector<float> outL(voice.size()), outR(voice.size());
        eng.process(voice.data(), outL.data(), outR.data(), static_cast<int>(voice.size()));
        const float pk = peak(outL, 2000);
        check(std::isfinite(pk) && pk > 0.02f && pk <= 1.0f, "Carrier-less engine produces finite audible Auto audio");

        // Digital silence -> near silence
        eng.reset();
        std::vector<float> zeros(4096, 0.0f), zL(4096), zR(4096);
        eng.process(zeros.data(), zL.data(), zR.data(), 4096);
        check(peak(zL) < 1.0e-4f, "Carrier-less engine outputs silence on digital silence input");

        // Manual 0-note -> silence, then MIDI note 60 -> audible
        eng.reset();
        p.mode = Mode::Manual;
        eng.setParams(p);
        eng.process(voice.data(), outL.data(), outR.data(), static_cast<int>(voice.size()));
        check(peak(outL, 2000) < 1.0e-4f, "Carrier-less engine is silent in Manual mode with 0 MIDI keys held");

        eng.noteOn(60, 0.9f);
        eng.process(voice.data(), outL.data(), outR.data(), static_cast<int>(voice.size()));
        const float pkMidi = peak(outL, 2000);
        check(std::isfinite(pkMidi) && pkMidi > 0.02f && pkMidi <= 1.0f,
              "Carrier-less engine responds audibly in Manual mode when MIDI note 60 is held");

        // Block-size invariance (block 1 vs block 512)
        RobovoxEngine e1, e512;
        e1.prepare(fs, 1);
        e512.prepare(fs, 512);
        p.mode = Mode::Auto;
        e1.setVoiceEngine(eid);
        e512.setVoiceEngine(eid);
        e1.setParams(p);
        e512.setParams(p);
        std::vector<float> o1L(voice.size()), o1R(voice.size()), o512L(voice.size()), o512R(voice.size());
        for (std::size_t i = 0; i < voice.size(); ++i) e1.process(&voice[i], &o1L[i], &o1R[i], 1);
        for (std::size_t off = 0; off < voice.size(); off += 512) {
            const int n = static_cast<int>(std::min<std::size_t>(512, voice.size() - off));
            e512.process(voice.data() + off, o512L.data() + off, o512R.data() + off, n);
        }
        float maxDiff = 0.0f;
        for (std::size_t i = 0; i < voice.size(); ++i) maxDiff = std::max(maxDiff, std::fabs(o1L[i] - o512L[i]));
        check(maxDiff < 1.0e-5f, "Carrier-less engine block-size invariance (1 vs 512) < 1e-5");
    }
}

void testV3AnySongExtensions() {
    constexpr float fs = 48000.0f;

    // 1. ResidualMatchFilter16: 0-ULP bypass when zero, clamp +-4.5dB, and multi-SR invariance
    {
        ResidualMatchFilter16 eq;
        eq.prepare(fs);
        std::array<float, 16> zeros{};
        eq.setGainsDb(zeros);
        check(!eq.isActive(), "ResidualMatchFilter16 is inactive when all gains == 0");
        float l = 0.123456f, r = -0.654321f;
        eq.tickStereo(l, r);
        check(l == 0.123456f && r == -0.654321f, "ResidualMatchFilter16 performs exact 0-ULP bypass when inactive");

        std::array<float, 16> extreme{};
        extreme.fill(9.0f);
        eq.setGainsDb(extreme);
        check(eq.isActive() && std::fabs(eq.gainsDb()[0] - 4.5f) < 1e-5f,
              "ResidualMatchFilter16 clamps gains to +-4.5 dB");

        // Multi-SR (44.1 / 48 / 96 kHz) energy consistency at 1 kHz tilt
        std::array<float, 16> tilt{};
        for (int k = 8; k < 16; ++k) tilt[static_cast<std::size_t>(k)] = 3.0f;
        auto measureRms = [&](float sr) {
            ResidualMatchFilter16 f;
            f.prepare(sr);
            f.setGainsDb(tilt);
            double acc = 0.0;
            const int n = static_cast<int>(0.25f * sr);
            for (int i = 0; i < n; ++i) {
                float xl = 0.25f * std::sin(2.0f * kPi * 2400.0f * static_cast<float>(i) / sr);
                float xr = xl;
                f.tickStereo(xl, xr);
                if (i > n / 4) acc += static_cast<double>(xl * xl);
            }
            return std::sqrt(acc / static_cast<double>(n - n / 4));
        };
        const double r44 = measureRms(44100.0f);
        const double r48 = measureRms(48000.0f);
        const double r96 = measureRms(96000.0f);
        const double db44_48 = std::fabs(20.0 * std::log10(r44 / r48));
        const double db96_48 = std::fabs(20.0 * std::log10(r96 / r48));
        check(db44_48 < 0.15 && db96_48 < 0.15,
              "ResidualMatchFilter16 is sample-rate consistent across 44.1/48/96 kHz");
    }

    // 2. ScaleQuantizer v2: HarmonicMinor, root-relative CustomMask, and applyOctaveGravity hysteresis
    {
        ScaleConfig harm{ScaleId::HarmonicMinor, 9, 0u, 0.0f, 0.0f};  // A Harmonic Minor
        const float snappedGSharp = ScaleQuantizer::snapConfig(68.0f, harm);  // G#4
        check(std::fabs(snappedGSharp - 68.0f) < 1e-4f, "A HarmonicMinor preserves raised 7th G#4");

        // CustomMask: {0, 4, 7} (Major triad) on root D (2)
        ScaleConfig tri{ScaleId::CustomMask, 2, 0x0091u, 0.0f, 0.0f};
        const float snapE = ScaleQuantizer::snapConfig(64.0f, tri);  // E4 -> D4 (62) or F#4 (66)
        const int rel = ScaleQuantizer::normalizePc(static_cast<int>(std::round(snapE)) - 2);
        check(rel == 0 || rel == 4 || rel == 7, "CustomMask snaps strictly to root-relative 12-bit mask");

        int octShift = 0;
        const float grav1 = ScaleQuantizer::applyOctaveGravity(45.0f, 64.0f, 1.0f, octShift);  // A2 -> A4 (69) or A3 (57)
        check(std::fabs(grav1 - 69.0f) < 1e-4f && octShift == 2,
              "applyOctaveGravity folds low male voice by +2 octaves toward target median");
        const float grav2 = ScaleQuantizer::applyOctaveGravity(46.0f, 64.0f, 1.0f, octShift);  // within hysteresis
        check(octShift == 2 && std::fabs(grav2 - 70.0f) < 1e-4f,
              "applyOctaveGravity maintains octave lock within 3-st hysteresis deadband");
    }

    // 3. AutoChordHarmonizer + DualEngine + 0ms Formant-Preserving Hard-Tune
    {
        const auto voice = pseudoVoice(fs, 0.4f);
        RobovoxEngine eng;
        eng.prepare(fs, 256);
        RobovoxParams p = kPresets[0].params;
        p.mode = Mode::Auto;
        p.carrier = CarrierModel::Osc3x;
        p.consonant = 0.0f;
        eng.setParams(p);
        eng.setScaleOverride({ScaleId::Major, 9, 0u, 57.0f, 1.0f});
        eng.setAutoChordConfig({AutoChordMode::DiatonicTriad, {{0, 4, 7, 12}}, 3});
        eng.setDualEngineConfig({true, VoiceEngineId::LegacyAuto, CarrierModel::MoogTalk, 0.45f});
        eng.setHardTuneOptions(0.0f, true);

        std::vector<float> outL(voice.size()), outR(voice.size());
        eng.process(voice.data(), outL.data(), outR.data(), static_cast<int>(voice.size()));
        const float pk = peak(outL, 1000);
        check(std::isfinite(pk) && pk > 0.02f && pk <= 1.0f,
              "v3 combined AutoChord + DualEngine + OctaveGravity produces finite audible audio");

        // Disable dual engine -> 0 idle ticks
        eng.reset();
        eng.setDualEngineConfig({false, VoiceEngineId::LegacyAuto, CarrierModel::MoogTalk, 0.0f});
        const auto before = eng.routerInactiveTicks();
        eng.process(voice.data(), outL.data(), outR.data(), 512);
        check(eng.routerInactiveTicks() == before, "Disabling DualEngine executes 0 secondary engine ticks");
    }
}

void testKeroTune97Engine() {
    constexpr float fs = 48000.0f;

    // 1. Zero-hysteresis +-50 cent boundary flip (specifically inside the 0.50..0.60 st zone masked by legacy 0.6 st hysteresis)
    {
        RobovoxEngine eng;
        eng.prepare(fs, 256);
        eng.setVoiceEngine(VoiceEngineId::KeroTune97);
        RobovoxParams p = kPresets[0].params;
        p.mode = Mode::Auto;
        p.robot = 1.0f;
        p.resonance = 15.0f;
        p.datarate = 160.0f;
        p.consonant = 0.0f;
        p.crush = 0.0f;
        p.chorus = 0.0f;
        eng.setParams(p);
        eng.setScaleOverride({ScaleId::Chromatic, 0, 0u, 0.0f, 0.0f});

        // C4 + 35 cents (~266.98 Hz -> quantizes to 60.0), then C4 + 55 cents (~270.07 Hz -> flips IMMEDIATELY to 61.0)
        const auto segA = tone(Wave::Sine, 266.98f, fs, 0.12f, 0.35f);
        std::vector<float> outL(segA.size()), outR(segA.size());
        eng.process(segA.data(), outL.data(), outR.data(), static_cast<int>(segA.size()));
        const float noteA = eng.getCarrierPitchNote();

        const auto segB = tone(Wave::Sine, 270.07f, fs, 0.12f, 0.35f);
        eng.process(segB.data(), outL.data(), outR.data(), static_cast<int>(segB.size()));
        const float noteB = eng.getCarrierPitchNote();
        check(std::fabs(noteA - 60.0f) < 0.05f && std::fabs(noteB - 61.0f) < 0.05f,
              "KeroTune97 flips cleanly at +55 cents without legacy 0.6-st hysteresis lag (A=" +
                  std::to_string(noteA) + ", B=" + std::to_string(noteB) + ")");
    }

    // 2. Formant coupling (ratio^1.0 when preserve_formant=false vs ratio^0 when true)
    {
        auto measureCentroid = [&](bool preserveFormant) {
            RobovoxEngine eng;
            eng.prepare(fs, 256);
            eng.setVoiceEngine(VoiceEngineId::KeroTune97);
            RobovoxParams p = kPresets[0].params;
            p.mode = Mode::Auto;
            p.robot = 1.0f;
            p.resonance = 16.0f;
            p.datarate = 160.0f;
            p.consonant = 0.0f;
            p.crush = 0.0f;
            p.chorus = 0.0f;
            eng.setParams(p);
            // Fifth mask {C, G} = 0x0081: E4 (329.63 Hz, MIDI 64) snaps up +3.0 semitones to G4 (67)
            eng.setScaleOverride({ScaleId::CustomMask, 0, 0x0081u, 0.0f, 0.0f});
            eng.setHardTuneOptions(0.0f, preserveFormant);

            const int total = static_cast<int>(0.35f * fs);
            std::vector<float> in(static_cast<std::size_t>(total)), outL(static_cast<std::size_t>(total)),
                outR(static_cast<std::size_t>(total));
            for (int i = 0; i < total; ++i) {
                const float t = static_cast<float>(i) / fs;
                const float f0 = 329.63f;
                in[static_cast<std::size_t>(i)] =
                    0.20f * std::sin(2.0f * kPi * f0 * t) +
                    0.18f * std::sin(2.0f * kPi * 3.0f * f0 * t) +
                    0.14f * std::sin(2.0f * kPi * 6.0f * f0 * t);
            }
            eng.process(in.data(), outL.data(), outR.data(), total);

            // Estimate high-to-low zero-crossing / spectral brightness proxy in steady window
            double num = 0.0, den = 0.0;
            for (int i = total / 2 + 1; i < total; ++i) {
                const float d = outL[static_cast<std::size_t>(i)] - outL[static_cast<std::size_t>(i - 1)];
                const float v = outL[static_cast<std::size_t>(i)];
                num += static_cast<double>(d) * d;
                den += static_cast<double>(v) * v;
            }
            return std::sqrt(num / (den + 1.0e-12));
        };

        const double brightCoupled = measureCentroid(false);
        const double brightPreserved = measureCentroid(true);
        check(brightCoupled > brightPreserved * 1.08,
              "KeroTune97 ratio^1.0 formant coupling boosts upward brightness more than formantPreserve=true (" +
                  std::to_string(brightCoupled) + " vs " + std::to_string(brightPreserved) + ")");
    }

    // 3. No forced octave folding on high soprano pitch + Manual MIDI lock + 8kHz..384kHz & block invariance
    {
        RobovoxEngine engHigh;
        engHigh.prepare(fs, 256);
        engHigh.setVoiceEngine(VoiceEngineId::KeroTune97);
        RobovoxParams p = kPresets[0].params;
        p.robot = 1.0f;
        p.resonance = 14.5f;
        p.datarate = 160.0f;
        p.consonant = 0.0f;
        p.crush = 0.0f;
        p.chorus = 0.0f;
        engHigh.setParams(p);
        engHigh.setScaleOverride({ScaleId::Major, 4, 0u, 0.0f, 0.0f});  // E Major

        // E5 (659.25 Hz, MIDI 76.0) must NOT be folded down to D#3..A4!
        const auto sop = tone(Wave::Sine, 659.25f, fs, 0.15f, 0.35f);
        std::vector<float> sL(sop.size()), sR(sop.size());
        engHigh.process(sop.data(), sL.data(), sR.data(), static_cast<int>(sop.size()));
        check(std::fabs(engHigh.getCarrierPitchNote() - 76.0f) < 0.25f,
              "KeroTune97 preserves natural high soprano octave without forced D#3..A4 folding");

        for (float sr : {8000.0f, 44100.0f, 48000.0f, 96000.0f, 192000.0f, 384000.0f}) {
            const auto v = pseudoVoice(sr, 0.25f);
            RobovoxEngine eSr;
            eSr.prepare(sr, 256);
            eSr.setVoiceEngine(VoiceEngineId::KeroTune97);
            eSr.setParams(p);
            std::vector<float> oL(v.size()), oR(v.size());
            eSr.process(v.data(), oL.data(), oR.data(), static_cast<int>(v.size()));
            bool finite = true;
            float pk = 0.0f;
            for (std::size_t i = 0; i < oL.size(); ++i) {
                if (!std::isfinite(oL[i]) || !std::isfinite(oR[i])) { finite = false; break; }
                pk = std::max(pk, std::fabs(oL[i]));
            }
            check(finite && pk > 0.01f && pk <= 1.0f,
                  "KeroTune97 finite & bounded across sample rates (sr=" + std::to_string(static_cast<int>(sr)) + ")");
        }

        // Block-size invariance (1 vs 512) & router 0 idle ticks & sizeof invariant
        const auto v48 = pseudoVoice(fs, 0.3f);
        RobovoxEngine e1, e512;
        e1.prepare(fs, 1);
        e512.prepare(fs, 512);
        e1.setVoiceEngine(VoiceEngineId::KeroTune97);
        e512.setVoiceEngine(VoiceEngineId::KeroTune97);
        e1.setParams(p);
        e512.setParams(p);
        std::vector<float> o1L(v48.size()), o1R(v48.size()), o512L(v48.size()), o512R(v48.size());
        for (std::size_t i = 0; i < v48.size(); ++i) e1.process(&v48[i], &o1L[i], &o1R[i], 1);
        for (std::size_t off = 0; off < v48.size(); off += 512) {
            const int n = static_cast<int>(std::min<std::size_t>(512, v48.size() - off));
            e512.process(v48.data() + off, o512L.data() + off, o512R.data() + off, n);
        }
        float maxDiff = 0.0f;
        for (std::size_t i = 0; i < v48.size(); ++i) maxDiff = std::max(maxDiff, std::fabs(o1L[i] - o512L[i]));
        check(maxDiff < 1.0e-5f, "KeroTune97 block-size invariance (1 vs 512) < 1e-5");
        check(e512.routerInactiveTicks() == 0, "KeroTune97 executes with 0 router idle ticks");
        check(sizeof(RobovoxEngine) < 512 * 1024, "RobovoxEngine stays under 512 KB with KeroTune97Engine included");
    }
}

}  // namespace

int main(int argc, char** argv) {
    const std::string which = argc > 1 ? argv[1] : "all";
    if (which == "all") g_ranKorgTest = true;
    const std::vector<std::pair<std::string, std::function<void()>>> cases = {
        {"svf_stability", testSvfStability}, {"band_gain", testBandGain},
        {"pitch_accuracy", testPitchAccuracy}, {"voicing", testVoicing},
        {"block_invariance", testBlockInvariance}, {"manual_silence", testManualSilence},
        {"no_nan", testNoNaN}, {"latency", testLatency},
        {"fricative", testFricative}, {"tonal_onset", testTonalOnset},
        {"retro_character", testRetroCharacter}, {"digital_love", testDigitalLove},
        {"physical_modeling", testPhysicalModeling},
        {"korg_rydeen_formant", testKorgRydeenFormant},
        {"dsp_korg_rydeen_formant", testKorgRydeenFormant},
        {"lpc_vocal_tract", testLpcVocalTractAndReferenceTwins},
        {"hardware_circuit_quasi_physical", testHardwareCircuitQuasiPhysical},
        {"euro_vocalist", testEuroVocalist},
        {"scale_quantizer", testScaleQuantizer},
        {"track2_features", testTrack2Features},
        {"v2_router_and_engines", testV2RouterAndEngines},
        {"v3_any_song_extensions", testV3AnySongExtensions},
        {"kerotune97_engine", testKeroTune97Engine},
    };
    bool ran = false;
    for (const auto& [name, fn] : cases) {
        if (which == "all" && name == "dsp_korg_rydeen_formant") continue;
        if (which != "all" && which != name) continue;
        std::printf("%s\n", name.c_str());
        fn();
        ran = true;
    }
    if (!ran) {
        std::fprintf(stderr, "unknown case: %s\n", which.c_str());
        return 2;
    }
    std::printf("%s (%d failures)\n", g_failures == 0 ? "PASS" : "FAIL", g_failures);
    return g_failures == 0 ? 0 : 1;
}
