// ROBOVOX-64 v3.0 — Voice-Driven Auto-Chord Harmonizer (scale-aware 3/4-voice voicing in AUTO mode).
// Pure C++20 header-only, zero heap allocation, real-time safe.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

#include "ScaleQuantizer.h"

namespace robovox {

enum class AutoChordMode : std::uint8_t {
    Off = 0,
    Power5th = 1,
    DiatonicTriad = 2,
    Lush7th = 3,
    CustomIntervals = 4
};

struct AutoChordConfig {
    AutoChordMode mode = AutoChordMode::Off;
    std::array<int, 4> customIntervals{{0, 4, 7, 12}};
    int customCount = 3;
};

class AutoChordHarmonizer {
public:
    static int buildVoicing(float leadMidi, const ScaleConfig& scaleCfg, const AutoChordConfig& chordCfg,
                            std::array<float, 4>& outNotes) noexcept {
        outNotes.fill(leadMidi);
        if (chordCfg.mode == AutoChordMode::Off) return 1;

        if (chordCfg.mode == AutoChordMode::Power5th) {
            outNotes[0] = leadMidi;
            outNotes[1] = leadMidi + 7.0f;
            outNotes[2] = leadMidi - 12.0f;
            return 3;
        }
        if (chordCfg.mode == AutoChordMode::CustomIntervals) {
            const int n = std::clamp(chordCfg.customCount, 1, 4);
            for (int i = 0; i < n; ++i) {
                outNotes[static_cast<std::size_t>(i)] = leadMidi + static_cast<float>(chordCfg.customIntervals[static_cast<std::size_t>(i)]);
            }
            return n;
        }

        const std::uint16_t mask = ScaleQuantizer::maskForScale(scaleCfg.scale, scaleCfg.customMask12);
        const int rootPc = ScaleQuantizer::normalizePc(scaleCfg.rootPc);
        const float third = stepScaleDegree(leadMidi, mask, rootPc, 2, 4.0f);
        const float fifth = stepScaleDegree(leadMidi, mask, rootPc, 4, 7.0f);
        if (chordCfg.mode == AutoChordMode::DiatonicTriad) {
            outNotes[0] = leadMidi;
            outNotes[1] = third;
            outNotes[2] = fifth;
            return 3;
        }

        // Lush7th: bass octave + lead + diatonic 3rd + diatonic 7th
        const float seventh = stepScaleDegree(leadMidi, mask, rootPc, 6, 10.0f);
        outNotes[0] = leadMidi - 12.0f;
        outNotes[1] = leadMidi;
        outNotes[2] = third;
        outNotes[3] = seventh;
        return 4;
    }

private:
    static float stepScaleDegree(float baseMidi, std::uint16_t mask, int rootPc, int degreeSteps,
                                 float fallbackOffset) noexcept {
        int activeCount = 0;
        for (int b = 0; b < 12; ++b) {
            if ((mask & (1u << b)) != 0u) ++activeCount;
        }
        if (activeCount < 3) return baseMidi + fallbackOffset;

        const int startNote = static_cast<int>(std::round(baseMidi));
        int found = 0;
        for (int st = 1; st <= 24; ++st) {
            const int rel = ScaleQuantizer::normalizePc(startNote + st - rootPc);
            if ((mask & (1u << rel)) != 0u) {
                ++found;
                if (found == degreeSteps) return baseMidi + static_cast<float>(st);
            }
        }
        return baseMidi + fallbackOffset;
    }
};

}  // namespace robovox
