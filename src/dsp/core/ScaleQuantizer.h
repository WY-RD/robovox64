// ROBOVOX-64 — Pure C++20 data-driven scale quantizer (zero heap allocation, real-time safe).
#pragma once

#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>

namespace robovox {

enum class ScaleId : std::uint8_t {
    AutoLegacy = 0,       // Preserves exact v1.1.0 per-engine hardcoded scales for all 16 factory presets
    Chromatic = 1,        // 12-TET semitone grid
    Major = 2,            // Diatonic major (Ionian)
    NaturalMinor = 3,     // Natural minor (Aeolian)
    MinorPentatonic = 4,  // 5-note minor pentatonic
    FixedMonotone = 5,    // Locked monotone on C3 + rootPc
    HarmonicMinor = 6,    // Harmonic minor {0, 2, 3, 5, 7, 8, 11}
    CustomMask = 7        // Arbitrary root-relative 12-bit pitch-class mask
};

struct ScaleConfig {
    ScaleId scale = ScaleId::AutoLegacy;
    int rootPc = 0;                 // 0=C, 1=C#, ..., 11=B
    std::uint16_t customMask12 = 0; // Root-relative 12-bit mask (bit 0 = rootPc)
    float targetMedianMidi = 0.0f;  // 0=disabled; 36..84=reference song median MIDI
    float octaveGravity = 0.0f;     // 0..1 auto-octave folding toward targetMedianMidi
};

class ScaleQuantizer {
public:
    static constexpr int normalizePc(int pc) noexcept {
        return ((pc % 12) + 12) % 12;
    }

    static bool containsPitchClass(const int* degs, int count, int pc) noexcept {
        for (int i = 0; i < count; ++i) {
            if (degs[i] == pc) return true;
        }
        return false;
    }

    static float snapToScale(float midiNote, const int* degs, int count, int maxOffset) noexcept {
        const int rounded = static_cast<int>(std::round(midiNote));
        int bestNote = rounded;
        int bestDist = 99;
        for (int offset = -maxOffset; offset <= maxOffset; ++offset) {
            const int cand = rounded + offset;
            const int pc = normalizePc(cand);
            if (containsPitchClass(degs, count, pc) && std::abs(offset) < bestDist) {
                bestDist = std::abs(offset);
                bestNote = cand;
            }
        }
        return static_cast<float>(bestNote);
    }

    static float snap(float midiNote, ScaleId scale, int rootPc) noexcept {
        const int root = normalizePc(rootPc);
        switch (scale) {
            case ScaleId::Chromatic:
            case ScaleId::AutoLegacy:
                return std::round(midiNote);
            case ScaleId::FixedMonotone:
                return 48.0f + static_cast<float>(root);
            case ScaleId::Major: {
                static constexpr std::array<int, 7> kMajor{{0, 2, 4, 5, 7, 9, 11}};
                return snapRelative(midiNote, kMajor.data(), static_cast<int>(kMajor.size()), root, 2);
            }
            case ScaleId::NaturalMinor: {
                static constexpr std::array<int, 7> kMinor{{0, 2, 3, 5, 7, 8, 10}};
                return snapRelative(midiNote, kMinor.data(), static_cast<int>(kMinor.size()), root, 2);
            }
            case ScaleId::MinorPentatonic: {
                static constexpr std::array<int, 5> kMinPent{{0, 3, 5, 7, 10}};
                return snapRelative(midiNote, kMinPent.data(), static_cast<int>(kMinPent.size()), root, 3);
            }
            case ScaleId::HarmonicMinor: {
                static constexpr std::array<int, 7> kHarmMin{{0, 2, 3, 5, 7, 8, 11}};
                return snapRelative(midiNote, kHarmMin.data(), static_cast<int>(kHarmMin.size()), root, 2);
            }
            case ScaleId::CustomMask:
                return std::round(midiNote);
        }
        return std::round(midiNote);
    }

    static std::uint16_t maskForScale(ScaleId scale, std::uint16_t customMask12 = 0) noexcept {
        switch (scale) {
            case ScaleId::Major: return 0x0AB5u;          // {0,2,4,5,7,9,11}
            case ScaleId::NaturalMinor: return 0x05ADu;   // {0,2,3,5,7,8,10}
            case ScaleId::MinorPentatonic: return 0x04A9u;// {0,3,5,7,10}
            case ScaleId::HarmonicMinor: return 0x09ADu;  // {0,2,3,5,7,8,11}
            case ScaleId::FixedMonotone: return 0x0001u;  // {0}
            case ScaleId::CustomMask: {
                const std::uint16_t masked = static_cast<std::uint16_t>(customMask12 & 0x0FFFu);
                return masked != 0u ? masked : 0x0FFFu;
            }
            case ScaleId::AutoLegacy:
            case ScaleId::Chromatic:
            default: return 0x0FFFu;
        }
    }

    static float snapMask12(float midiNote, std::uint16_t mask12, int rootPc) noexcept {
        const std::uint16_t activeMask = maskForScale(ScaleId::CustomMask, mask12);
        const int root = normalizePc(rootPc);
        const int rounded = static_cast<int>(std::round(midiNote));
        for (int dist = 0; dist <= 6; ++dist) {
            for (const int sign : {0, -1, 1}) {
                if (dist == 0 && sign != 0) continue;
                if (dist > 0 && sign == 0) continue;
                const int cand = rounded + sign * dist;
                const int rel = normalizePc(cand - root);
                if ((activeMask & (1u << rel)) != 0u) return static_cast<float>(cand);
            }
        }
        return static_cast<float>(rounded);
    }

    static float snapConfig(float midiNote, const ScaleConfig& cfg) noexcept {
        if (cfg.scale == ScaleId::CustomMask) return snapMask12(midiNote, cfg.customMask12, cfg.rootPc);
        return snap(midiNote, cfg.scale, cfg.rootPc);
    }

    // Folds input speaker F0 by whole octaves toward targetMedianMidi with a 3-semitone hysteresis deadband.
    static float applyOctaveGravity(float midiNote, float targetMedianMidi, float gravity, int& lastOctaveShift) noexcept {
        const float g = std::clamp(gravity, 0.0f, 1.0f);
        if (g <= 0.01f || targetMedianMidi < 24.0f) {
            lastOctaveShift = 0;
            return midiNote;
        }
        const float current = midiNote + 12.0f * static_cast<float>(lastOctaveShift);
        if (std::fabs(current - targetMedianMidi) > 9.0f) {
            lastOctaveShift = std::clamp(static_cast<int>(std::round((targetMedianMidi - midiNote) / 12.0f)), -3, 3);
        }
        const float shiftSt = (g >= 0.5f) ? (12.0f * static_cast<float>(lastOctaveShift))
                                          : (12.0f * static_cast<float>(lastOctaveShift) * (g * 2.0f));
        return midiNote + shiftSt;
    }

private:
    static float snapRelative(float midiNote, const int* intervals, int count, int rootPc, int maxOffset) noexcept {
        const int rounded = static_cast<int>(std::round(midiNote));
        int bestNote = rounded;
        int bestDist = 99;
        for (int offset = -maxOffset; offset <= maxOffset; ++offset) {
            const int cand = rounded + offset;
            const int rel = normalizePc(cand - rootPc);
            if (containsPitchClass(intervals, count, rel) && std::abs(offset) < bestDist) {
                bestDist = std::abs(offset);
                bestNote = cand;
            }
        }
        return static_cast<float>(bestNote);
    }
};

}  // namespace robovox
