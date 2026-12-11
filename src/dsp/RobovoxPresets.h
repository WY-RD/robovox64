// ROBOVOX-64 — Factory presets (Karl Bartos "Electronic Apeman", Kraftwerk "Electric Cafe", Votrax SC-01).
// Pure C++20, zero heap allocation, shared by DSP engine, CLI, and JUCE AudioProcessor/Editor.
#pragma once

#include <array>
#include <cctype>
#include <string_view>

#include "RobovoxEngine.h"

namespace robovox {

struct RobovoxPreset {
    const char* id;
    const char* name;
    const char* shortName;
    RobovoxParams params;
};

inline constexpr int kNumPresets = 16;

inline constexpr std::array<RobovoxPreset, kNumPresets> kPresets{{
    // 0: Default studio auto vocoder (maintains exact APVTS startup parameter parity)
    {
        "default",
        "01: STUDIO DEFAULT",
        "DEFAULT",
        RobovoxParams{
            Mode::Auto,
            Character::Modern,
            0.80f,   // robot
            10.0f,   // resonance (Q)
            40.0f,   // datarate (Hz)
            0.0f,    // formant (st)
            0.25f,   // consonant
            0.50f,   // crush
            0.30f,   // chorus
            1.00f,   // mix
            0.0f     // output (dB)
        }
    },
    // 1: Karl Bartos "Electronic Apeman" — Deep Sub-Chest Resonance + Cold Mechanical Precision Speech Chip (Zero Plastic Tube)
    {
        "apeman",
        "02: ELECTRONIC APEMAN",
        "APEMAN",
        RobovoxParams{
            Mode::Auto,
            Character::Retro,
            0.97f,   // robot: cold quartz-locked robotic step cadence anchored on deep B2/C3 register
            6.8f,    // resonance: focused open vocal-tract definition (Q=6.8, chipTube=0, zero plastic tube ringing)
            26.0f,   // datarate: crisp ~26 Hz cold digital state-machine S&H frame stepping
            -0.70f,  // formant: -70 cents deep android sub-chest resonance (activates phase-locked sub-bass chamber)
            0.40f,   // consonant: razor-sharp cold cybernetic sibilant articulation
            0.22f,   // crush: cold 20.5 kHz / 12.2-bit clocked digital DAC sheen with zero VCA clipping (chipGrit=0)
            0.00f,   // chorus: 0% (BONE-DRY mono speech chip, zero BBD reflection/reverb)
            1.00f,   // mix: 100% wet
            0.0f     // output (dB): authoritative deep level (~-3.5 dBFS peak, zero tanh clipping)
        }
    },
    // 2: Open Direct "Electronic Apeman" — Natural Vocal-Tract Speech Chip (Zero Plastic Tube Hump)
    {
        "apeman_open",
        "03: APEMAN OPEN (CLASSIC)",
        "APEMAN OPEN",
        RobovoxParams{
            Mode::Auto,
            Character::Retro,
            0.96f,   // robot: hard data-entry monotone/stepped speech-chip pitch
            6.2f,    // resonance: natural vocal-tract bandwidth (Q=6.2), zero comb-filter ringing or plastic tube hollowness
            28.0f,   // datarate: discrete ~28 Hz LPC frame-rate stepping with staccato gating
            0.0f,    // formant: 0.0 st natural vocal tract length
            0.38f,   // consonant: crisp open sibilant articulation
            0.18f,   // crush: clean 14-bit unclipped speech-chip DAC (chipGrit = 0, zero VCA distortion)
            0.00f,   // chorus: 0% (BONE-DRY mono speech chip, single-osc glottal pulse)
            1.00f,   // mix: 100% wet
            0.5f     // output (dB): balanced open loudness
        }
    },
    // 3: Clean Tube-Resonant Chip "Electronic Apeman" (Speak & Spell / MacinTalk Clean LPC Resonator)
    {
        "apeman_tube",
        "04: APEMAN TUBE (CLEAN CHIP)",
        "APEMAN TUBE",
        RobovoxParams{
            Mode::Auto,
            Character::Retro,
            0.96f,   // robot: hard data-entry monotone/stepped speech-chip pitch
            13.2f,   // resonance: focused nasal/plastic LPC formant peaks without single-harmonic whistle
            28.0f,   // datarate: discrete ~28 Hz LPC frame-rate stepping with staccato gating
            +0.7f,   // formant: +70 cents nasal Macintosh alien / Speak & Spell plastic resonator
            0.36f,   // consonant: crisp dry sibilant articulation without harsh clipping
            0.18f,   // crush: clean 14-bit unclipped speech-chip DAC (chipGrit = 0)
            0.00f,   // chorus: 0% (BONE-DRY mono speech chip)
            1.00f,   // mix: 100% wet
            0.2f     // output (dB)
        }
    },
    // 4: Bone-Dry Gritty Chip "Electronic Apeman" (Driven Vintage 10-bit Speech LSI)
    {
        "apeman_grit",
        "05: APEMAN GRIT (CHIP)",
        "APEMAN GRIT",
        RobovoxParams{
            Mode::Auto,
            Character::Retro,
            0.96f,   // robot: hard data-entry monotone/stepped speech-chip pitch
            14.4f,   // resonance: sharp nasal/plastic LPC & switched-capacitor formant peaks
            28.0f,   // datarate: discrete ~28 Hz LPC frame-rate stepping with staccato gating
            +0.7f,   // formant: +70 cents nasal Macintosh alien / Speak & Spell plastic resonator
            0.38f,   // consonant: crisp dry sibilant articulation without room wash
            0.62f,   // crush: vintage speech-chip 8/10-bit low-clock DAC texture (chipGrit = 1.0)
            0.00f,   // chorus: 0% (BONE-DRY mono speech chip)
            1.00f,   // mix: 100% wet
            0.9f     // output (dB)
        }
    },
    // 5: Karl Bartos "Electronic Apeman" Ambient 3xOsc Studio Mix
    {
        "apeman_ambient",
        "06: APEMAN AMBIENT (3xOSC)",
        "APEMAN AMB",
        RobovoxParams{
            Mode::Auto,
            Character::Retro,
            0.95f,   // robot: hard data-entry monotone/stepped register
            11.8f,   // resonance: articulate metallic/plastic peaks without comb ringing
            34.0f,   // datarate: discrete phoneme-by-phoneme S&H stepping
            -1.0f,   // formant: -100 cents authoritative Bartos android chest resonance
            0.40f,   // consonant: boosted whispered U87 high-pass sibilance + noise bleed
            0.48f,   // crush: 12-bit / 24 kHz anti-aliased vintage DAC texture
            0.28f,   // chorus: short 15-21 ms stereo ambience
            1.00f,   // mix: 100% wet
            1.4f     // output (dB)
        }
    },
    // 6: "Electronic Apeman" Chorus / Melodic MIDI Polyphonic Vocoder (3x Osc sub-saw + detuned pulse)
    {
        "apeman_midi",
        "07: APEMAN VOCODER (MIDI)",
        "APEMAN MIDI",
        RobovoxParams{
            Mode::Manual,
            Character::Retro,
            0.90f,   // robot
            10.8f,   // resonance: balanced chordal vowel clarity
            42.0f,   // datarate
            -0.6f,   // formant (-60 cents)
            0.38f,   // consonant
            0.40f,   // crush
            0.36f,   // chorus: stereo ensemble width
            1.00f,   // mix
            1.4f     // output (dB)
        }
    },
    // 7: Kraftwerk "Electric Cafe" 1986 ("Musique Non Stop" / "Boing Boom Tschak" / "The Telephone Call")
    {
        "electric_cafe",
        "08: ELECTRIC CAFE 1986",
        "ELEC CAFE",
        RobovoxParams{
            Mode::Auto,
            Character::Retro,
            0.86f,   // robot: stepped electro pitch inflection
            10.6f,   // resonance: punchy midrange filterbank
            48.0f,   // datarate: tight staccato articulation
            -0.4f,   // formant (-40 cents)
            0.44f,   // consonant: crisp T/K/S/P percussive sibilants
            0.36f,   // crush: crisp 12-bit Fairlight/Synclavier-era DAC
            0.34f,   // chorus: Dimension-D style stereo width
            1.00f,   // mix
            1.4f     // output (dB)
        }
    },
    // 8: Pure Kling Klang Robovox / Votrax SC-01 Hardware Speech Chip (+180 cents small plastic speaker)
    {
        "votrax_raw",
        "09: VOTRAX SC-01 RAW",
        "VOTRAX RAW",
        RobovoxParams{
            Mode::Auto,
            Character::Retro,
            1.00f,   // robot: 100% flat monotone data entry
            14.0f,   // resonance: sharp switched-capacitor formant peaks
            26.0f,   // datarate: ~70 bps phoneme cadence
            +1.8f,   // formant: +180 cents small plastic speaker cabinet character
            0.36f,   // consonant
            0.70f,   // crush: gritty vintage DAC
            0.00f,   // chorus: bone-dry hardware chip output
            1.00f,   // mix
            0.6f     // output (dB)
        }
    },
    // 9: Lush Polyphonic Singing Vocoder Choir (Roland VP-330 8'+4' Divide-Down Strings + MN3004 Ensemble)
    {
        "kling_klang",
        "10: KLING KLANG STRINGS",
        "KK STRINGS",
        RobovoxParams{
            Mode::Manual,
            Character::Modern,
            0.80f,   // robot
            7.6f,    // resonance: silky un-ringing polyphonic vowel blend
            145.0f,  // datarate: smooth continuous singing envelope
            +0.2f,   // formant: gentle airy lift (keeps computeDigitalLove == 0.0f)
            0.32f,   // consonant: articulate choir sibilants
            0.14f,   // crush: pure studio console warmth (zero S&H aliasing)
            0.58f,   // chorus: lush dual-rate 3-tap VP-330 stereo ensemble
            1.00f,   // mix
            0.6f     // output (dB)
        }
    },
    // 10: Daft Punk "Digital Love" (2001 Discovery) — Glossy French-Touch Diatonic Vocalist + Talkbox-Saw Vocoder
    {
        "digital_love",
        "11: DIGITAL LOVE",
        "DIGI LOVE",
        RobovoxParams{
            Mode::Auto,
            Character::Modern,
            0.55f,   // robot: quantized A-Major Discovery melodic steps in bright tenor register
            7.4f,    // resonance: sweet vocal-synth talkbox formant articulation
            185.0f,  // datarate: smooth high-speed French-Touch vocal envelope tracking
            +1.1f,   // formant: +110 cents glossy Discovery vocal-tract sheen (activates dlMorph = 1.0)
            0.30f,   // consonant: silky sibilant intelligibility without harsh hiss
            0.14f,   // crush: warm French-Touch studio tape glow (zero S&H decimation)
            0.52f,   // chorus: lush wide stereo Juno/Vocalist ensemble chorus
            1.00f,   // mix: 100% wet
            1.0f     // output (dB)
        }
    },
    // 11: Zapp & Roger Troutman "Dance Floor" (1982 Zapp II) — Minimoog VCO + EV 1823M + 1.6m Vinyl Tube Talkbox
    {
        "dance_floor",
        "12: DANCE FLOOR",
        "DANCE FLOOR",
        RobovoxParams{
            Mode::Auto,
            Character::Modern,
            0.92f,   // robot: heavy funk pitch-snapping to D-minor pentatonic (D-F-G-A-C)
            11.8f,   // resonance: punchy acoustic horn throat bite without narrow comb ringing
            112.0f,  // datarate: fast jaw-articulation tracking
            -0.2f,   // formant: -20 cents chest-cavity resonance + tube formant shift
            0.42f,   // consonant: crisp dental sibilant articulation for talkbox word clarity
            0.28f,   // crush: UREI 1176LN compression saturation
            0.00f,   // chorus: 0% bone-dry center mono talkbox lead
            1.00f,   // mix: 100% wet
            0.4f,    // output (dB)
            CarrierModel::MoogTalk  // Engine 1
        }
    },
    // 12: Kraftwerk / Zapp "Computer Love FM" — Yamaha DX100 4-Op FM Talkbox Saw + 1.6m Vinyl Tube Talkbox
    {
        "computer_love",
        "13: COMPUTER LOVE FM",
        "COMP LOVE",
        RobovoxParams{
            Mode::Auto,
            Character::Modern,
            0.88f,   // robot: crystalline quartz FM pitch cadence
            13.4f,   // resonance: glassy high-definition FM vowel resonance
            148.0f,  // datarate: ultra-responsive FM transient tracking
            +0.3f,   // formant: +30 cents airy metallic vowel shift
            0.38f,   // consonant: bright electronic consonant bite
            0.20f,   // crush: clean analog console saturation
            0.20f,   // chorus: subtle dimensional ensemble sheen
            1.00f,   // mix: 100% wet
            0.6f,    // output (dB)
            CarrierModel::Dx100Fm   // Engine 2
        }
    },
    // 13: YMO "Rydeen" (1979 Solid State Survivor) — Haruomi Hosono KORG PS-3100 KLM-62 Formant Cry ("Joa!")
    {
        "rydeen_joa",
        "14: RYDEEN JOA",
        "RYDEEN JOA",
        RobovoxParams{
            Mode::Auto,
            Character::Modern,
            0.86f,   // robot: heroic Dm / F-major Rydeen scale lock around F3 (174.6 Hz) + GEG onset scoop
            8.8f,    // resonance: expressive 3-band KLM-62 vactrol formant peak focus
            165.0f,  // datarate: responsive syllable envelope tracking [o] -> [a] sweep
            +0.4f,   // formant: +40 cents bright 1979 Alfa Studio 'A' PS-3100 resonator voicing
            0.36f,   // consonant: crisp /dz/ ("Jo-") palatal-alveolar onset burst
            0.16f,   // crush: warm analog multi-track tape saturation (zero S&H aliasing)
            0.56f,   // chorus: lush PS-3100 Ensemble + Sansui QS-1 quadrature stereo phase swirl
            1.00f,   // mix: 100% wet
            1.4f,    // output (dB)
            CarrierModel::KorgFormant  // Engine 5
        }
    },
    // 14: Daft Punk "Harder, Better, Faster, Stronger" (2001 Discovery) — DigiTech Talker (ADSP-2186 24-Order LPC NuVo)
    {
        "harder_better",
        "15: HARDER BETTER TALKER",
        "HBFS TALKER",
        RobovoxParams{
            Mode::Auto,
            Character::Modern,
            0.88f,   // robot: crisp Discovery F#m / C#3 talker pitch step lock
            10.2f,   // resonance: clean ADSP-2186 vocal-tract pole focus
            175.0f,  // datarate: fast 44.1/48 kHz NuVo syllable tracking
            +0.15f,  // formant: +15 cents French-Touch talker articulation lift
            0.34f,   // consonant: balanced >2.8 kHz NuVo sibilant bypass articulation
            0.18f,   // crush: TI PCM3001E 18-bit clean studio converter sheen
            0.16f,   // chorus: tight studio width preserving punchy HBFS transient clarity
            1.00f,   // mix: 100% wet
            0.8f,    // output (dB)
            CarrierModel::DigitechTalker  // Engine 6
        }
    },
    // 15: Eiffel 65 "Blue (Da Ba Dee)" (1998 Eurodance) — DigiTech MIDI Vocalist / IVL TD-PSOLA Harmonizer
    {
        "blue_da_ba_dee",
        "16: BLUE DA BA DEE",
        "BLUE 65",
        RobovoxParams{
            Mode::Auto,
            Character::Modern,
            0.88f,   // robot: instant staircase snap to G natural minor (G-A-Bb-C-D-Eb-F) around Bb3
            11.5f,   // resonance: 1.05 kHz / 2.25 kHz nasal Eurodance cyber-pop vocal focus
            180.0f,  // datarate: crisp real-time Vocalist pitch tracking
            +1.6f,   // formant: +160 cents IVL time-domain brightness / nasal formant lift
            0.42f,   // consonant: intelligible unvoiced /s/ /t/ /b/ /d/ bypass clarity
            0.16f,   // crush: 1998 BlissCo studio 16-bit digital sheen without harsh crunch
            0.48f,   // chorus: tight Eurodance stereo vocal doubling width
            1.00f,   // mix: 100% wet
            +4.2f,   // output (dB)
            CarrierModel::EuroVocalist  // Engine 7
        }
    }
}};

inline bool iequalsAscii(std::string_view a, std::string_view b) noexcept {
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i]))) {
            return false;
        }
    }
    return true;
}

inline bool icontainsAscii(std::string_view haystack, std::string_view needle) noexcept {
    if (needle.empty() || needle.size() > haystack.size()) return false;
    for (std::size_t i = 0; i + needle.size() <= haystack.size(); ++i) {
        if (iequalsAscii(haystack.substr(i, needle.size()), needle)) return true;
    }
    return false;
}

// Finds preset index (0 .. kNumPresets-1) by numeric index ("0".."9" or "10".."16" as 1-based), id, alias, or substring; returns -1 if not found.
inline int findPresetIndex(std::string_view query) noexcept {
    if (query.empty()) return -1;
    if (query.size() == 1 && query[0] >= '0' && query[0] <= '9') {
        const int idx = query[0] - '0';
        return idx < kNumPresets ? idx : -1;
    }
    if (query == "10" && kNumPresets >= 10) {
        return 9;
    }
    if ((query == "11" || iequalsAscii(query, "daft_punk") || iequalsAscii(query, "daft punk") ||
         iequalsAscii(query, "discovery") || iequalsAscii(query, "digi_love")) && kNumPresets >= 11) {
        return 10;
    }
    if ((query == "12" || iequalsAscii(query, "dance_floor") || iequalsAscii(query, "dance floor") ||
         iequalsAscii(query, "zapp") || iequalsAscii(query, "roger") || iequalsAscii(query, "troutman")) && kNumPresets >= 12) {
        return 11;
    }
    if ((query == "13" || iequalsAscii(query, "computer_love") || iequalsAscii(query, "computer love") ||
         iequalsAscii(query, "fm_talkbox") || iequalsAscii(query, "comp_love")) && kNumPresets >= 13) {
        return 12;
    }
    if ((query == "14" || iequalsAscii(query, "rydeen_joa") || iequalsAscii(query, "rydeen joa") ||
         iequalsAscii(query, "rydeen") || iequalsAscii(query, "ymo") || iequalsAscii(query, "joa") ||
         iequalsAscii(query, "ps3100") || iequalsAscii(query, "korg")) && kNumPresets >= 14) {
        return 13;
    }
    if ((query == "15" || iequalsAscii(query, "harder_better") || iequalsAscii(query, "harder better") ||
         iequalsAscii(query, "hbfs") || iequalsAscii(query, "talker") || iequalsAscii(query, "digitech") ||
         iequalsAscii(query, "digitech_talker") || iequalsAscii(query, "nuvo") || iequalsAscii(query, "lpc24")) && kNumPresets >= 15) {
        return 14;
    }
    if ((query == "16" || iequalsAscii(query, "blue_da_ba_dee") || iequalsAscii(query, "blue da ba dee") ||
         iequalsAscii(query, "blue") || iequalsAscii(query, "blue65") || iequalsAscii(query, "im_blue") ||
         iequalsAscii(query, "im blue") || iequalsAscii(query, "i'm blue") || iequalsAscii(query, "eiffel") ||
         iequalsAscii(query, "eiffel65") || iequalsAscii(query, "eiffel_65") || iequalsAscii(query, "da_ba_dee") ||
         iequalsAscii(query, "vocalist")) && kNumPresets >= 16) {
        return 15;
    }
    if (iequalsAscii(query, "apeman_open") || iequalsAscii(query, "apeman open") ||
        iequalsAscii(query, "apeman_direct") || iequalsAscii(query, "apeman direct") ||
        iequalsAscii(query, "open_chip") || iequalsAscii(query, "apeman_classic")) {
        return 2;
    }
    if (iequalsAscii(query, "apeman_clean") || iequalsAscii(query, "apeman clean") || iequalsAscii(query, "clean_chip")) {
        return 3;
    }
    for (int i = 0; i < kNumPresets; ++i) {
        if (iequalsAscii(query, kPresets[static_cast<std::size_t>(i)].id) ||
            iequalsAscii(query, kPresets[static_cast<std::size_t>(i)].shortName) ||
            iequalsAscii(query, kPresets[static_cast<std::size_t>(i)].name)) {
            return i;
        }
    }
    for (int i = 0; i < kNumPresets; ++i) {
        if (icontainsAscii(kPresets[static_cast<std::size_t>(i)].name, query) ||
            icontainsAscii(kPresets[static_cast<std::size_t>(i)].id, query)) {
            return i;
        }
    }
    return -1;
}

}  // namespace robovox
