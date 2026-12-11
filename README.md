<div align="center">

# ROBOVOX-64

### *"I want THAT robot voice from THAT song!"*

**Vintage-to-Modern Robot Voice Synthesizer, Multi-Engine Effector & Any-Song Robot Voice Forge**  
**VST3 · AU · Standalone App · Pure C++20 CLI**

**English** | [日本語 (README.ja.md)](./README.ja.md) | [Changelog](./CHANGELOG.md) | [Preset Sound Catalog](./CATALOG.md) | [Technical Specification](./SPECIFICATION.md) | [Docs Hub](./docs/README.md)

[![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](./LICENSE)
[![C++20 Zero-Alloc DSP](https://img.shields.io/badge/DSP-Pure%20C%2B%2B20%20Zero--Alloc-00b894.svg)](#architecture-offline-intelligence--zero-allocation-real-time-dsp)
[![Formats](https://img.shields.io/badge/Formats-VST3%20%7C%20AU%20%7C%20Standalone%20%7C%20CLI-6c5ce7.svg)](#quick-start-macos-build-install--cli)
[![Platform](https://img.shields.io/badge/macOS-Universal%20(arm64%20%2B%20x86__64)-black.svg)](#quick-start-macos-build-install--cli)
[![Presets](https://img.shields.io/badge/Factory%20Presets-16%20Era%20Voices%20%2B%20Song%20Forge-e17055.svg)](#2-browse--16-hardware-modeled-era-presets--mic-free-audition)

<img src="./docs/images/audition/02_skin_dark_signature.png" alt="ROBOVOX-64 Dark Signature UI" width="880" />

</div>

---

## Why I Built ROBOVOX-64: *"I Want THAT Robot Voice from THAT Song!"*

> I love vocoders. When I was 12 years old and heard **Yellow Magic Orchestra's *"Technopolis"*** for the very first time, that robotic **"TOKIO"** voice hit me like lightning — and I have never forgotten that thrill. Ever since, I have been captivated by robot voices.
>
> **Kraftwerk, Zapp & Roger, Daft Punk...** *(strictly speaking, Zapp used a talkbox rather than a vocoder!)*  
> For years, I wanted a dedicated plugin built specifically to recreate the robot voices from classic tracks like these.
>
> ***"I want the robot voice from THAT part of THAT song!"***  
> I know you can get there by endlessly patching and tweaking generic tools. But I built ROBOVOX-64 because I wanted a way to reach that exact sound **far more intuitively, directly, and effortlessly**.

**ROBOVOX-64** turns that obsession into two instant workflows on a single vocal track:

1. **Extract & Forge from Any Song (`[SONG LEARN]`)** — Drop in a track (or capture 10 seconds from your DAW), highlight the exact robot phrase you love, and let the 6-stage acoustic profiler forge playable variants (`CLOSEST` / `BALANCED` / `HARDWARE` / `CREATIVE`) plus a 16-band residual EQ match.
2. **Call Up Iconic Era Voices in One Click (`[BROWSE]`)** — Audition 16 hardware-modeled factory presets (from 1979 3-band vactrol resonators and 80s Dusseldorf speech chips to analog tube talkboxes, 24-order wideband talkers, and 90s Euro-cyber TD-PSOLA) — even without plugging in a mic or MIDI keyboard.

---

## Two Direct Ways to Get *"That Song's Robot Voice"*

### 1. `[SONG LEARN]` — Ear-First Song-to-Robot Forge

<div align="center">
  <img src="./docs/images/audition/08_song_profiler_drawer.png" alt="ROBOVOX-64 Song Profiler Drawer" width="840" />
</div>

- **Drop Any Audio or Capture Live**: Drag and drop `.wav`, `.mp3`, `.flac`, `.m4a`, or `.aiff` directly onto the drawer — or capture 10 seconds of live DAW audio (`CAPTURE 10S`).
- **Pinpoint the Exact Phrase**: Inspect the 960-bin waveform at `1X / 4X / 16X` zoom, drag independent Left/Right trim handles (`1.0s–10.0s`), or jump straight to auto-detected robot hotspots (`H1..H4`).
- **Pre-Generation `[MIX]` / `[STEM]` Audition**: Listen at `-16.0 LUFS` to compare the original mix against the isolated vocal stem before forging.
- **Zero-PyTorch ONNX Isolation & $\mathcal{W}_2^2$ CMA-ES Optimization**:
  - Built-in `UVR-MDX-NET-Voc_FT.onnx` vocal separation via `onnxruntime` (with automatic zero-dependency Mid/Side harmonic fallback).
  - Prosody-matched internal probe + Spectral Optimal Transport ($\mathcal{W}_2^2$) 4-strand CMA-ES + 16-band `±4.5 dB` `ResidualMatchFilter16`.
  - Produces 4 playable candidates (`CLOSEST`, `BALANCED`, `HARDWARE`, `CREATIVE`) with `[EVOLVE]` mutations and 5 one-click ear nudges (`BRIGHTER`, `TIGHTER`, `MORE ROBOT`, `WIDER`, `TALKBOX`).
- **3-Second My-Voice Calibration Wizard**: Adapt any forged profile to *your* own voice timbre and sibilance in 3 seconds (`--mode calibrate-voice`).

<div align="center">
  <img src="./docs/images/audition/09_voice_calibration_wizard.png" alt="3-Second My-Voice Calibration Wizard" width="760" />
</div>

---

### 2. `[BROWSE]` — 16 Hardware-Modeled Era Presets & Mic-Free Audition

<div align="center">
  <img src="./docs/images/audition/10_preset_browser_drawer.png" alt="ROBOVOX-64 Preset Browser Drawer" width="840" />
</div>

- **Audition Without Mic or MIDI**: Built-in real-time preview bar (`EN TALK`, `JA VOCAL`, `MEL SING`, `MY 3S`), automatic 4-chord MIDI injector for `MANUAL` presets, and instant `DRY` / `WET` compare.
- **Fast Sound Discovery**: 7 curated categories, `IN: ALL / VOICE / MIDI` filter, instant text search, `★` favorites persisted across sessions, and 4-axis timbre bars.
- **Self-Contained DAW Recall**: Forged `.rvxprofile.json` v2 profiles are serialized inside `getStateInformation()`, so DAW projects recall identically even if external JSON files are moved.

#### 16 Factory Presets (Bit-Exact SHA256 Verified)

| # | Preset | Mode | Modeled Hardware / Engine | Sonic Character |
| :-: | :--- | :---: | :--- | :--- |
| `01` | `STUDIO DEFAULT` | `AUTO` | PolyBLEP `3xOsc` 16-Band | Clean studio vocoder baseline |
| `02` | `CYBER PRIMATE` | `AUTO` | `SpeechLsi` (80s Sub-Chest LPC) | Classic dry 80s mechanical speech |
| `03` | `PRIMATE OPEN` | `AUTO` | `SpeechLsi` + Wide Formant | Open, articulate retro robot |
| `04` | `PRIMATE TUBE` | `AUTO` | `SpeechLsi` + Tube Resonance | Warm analog-driven speech chip |
| `05` | `PRIMATE GRIT` | `AUTO` | `SpeechLsi` + 12-Bit DAC Crush | Crunchy vintage lo-fi chip grit |
| `06` | `PRIMATE AMBIENT` | `AUTO` | `Osc3x` + BBD Stereo Chorus | Wide, lush 80s stereo shimmer |
| `07` | `PRIMATE VOCODER (MIDI)` | `MANUAL` | `Osc3x` Polyphonic | Playable chord vocoder via MIDI |
| `08` | `TECHNO BISTRO 86` | `AUTO` | `Osc3x` 1986 Studio Matrix | Crisp, glassy Dusseldorf electro |
| `09` | `PHONEME IC-01 RAW` | `AUTO` | `SpeechLsi` Raw Formant Pulse | Nasal, buzzing early speech IC |
| `10` | `DUSSELDORF STRINGS` | `MANUAL` | `Osc3x` (1979 Divide-Down Choir) | Lush choir-string vocoder pad |
| `11` | `LOVE DIGITAL` | `MANUAL` | `Osc3x` Tenor Harmonies | Warm A-major French-house lead |
| `12` | `FUNK FLOOR TB` | `AUTO` | `ANALOG TB` (3-VCO + 1.6m Tube) | Syrupy funk talkbox vowel bite |
| `13` | `MAINFRAME LOVE FM` | `MANUAL` | `4-OP FM` (Glassy 4-Op Tube) | Percussive FM electro talkbox |
| `14` | `THUNDER GOD CRY` | `AUTO` | `3-BAND RES` (1979 3-Band Vactrol) | Resonant 70s vactrol synth voice |
| `15` | `FASTER STRONGER LPC` | `AUTO` | `LPC-24 TALK` (24-Order LPC) | Ultra-intelligible wideband talker |
| `16` | `EURO BLUE 98` | `AUTO` | `EURO VOCALIST` (4-Voice TD-PSOLA) | Stepped late-90s Euro-cyber vocal |

> Plus **4 Carrier-Optional Direct Engines** selectable live in the `CARRIER` menu, CLI (`--engine`), or `[SONG LEARN]`: `EuroVocalist` (TD-PSOLA), `SamplingGlitch` (granular/stutter micro-loop), `MetallicDroid` (comb resonator + ring modulator), and **`KeroTune97`** (1997-style raw autocorrelation, zero-hysteresis 0ms staircase snap & `ratio^1.0` formant flip, with 3 `.rvxprofile.json` showcases: `19_kero_tune_1997_hard`, `20_kero_pop_2000_snap`, `21_kero_glitch_flip_max`).

---

## 4 Hardware-Inspired Skins

Switch skins live with `[SKIN]`, inspect any knob in plain terms with `Touch-to-Explain` (`VOICE SIZE` / `CLARITY` / `STEP RATE`), and monitor pitch/formant contours with the real-time `Target Ghost` overlay.

| Dark Signature | Forged Carbon |
| :---: | :---: |
| <img src="./docs/images/audition/02_skin_dark_signature.png" alt="Dark Signature Skin" width="420" /> | <img src="./docs/images/audition/06_skin_forged_carbon.png" alt="Forged Carbon Skin" width="420" /> |
| **Titanium Lab** | **Light Tweaked** |
| <img src="./docs/images/audition/05_skin_titanium_lab.png" alt="Titanium Lab Skin" width="420" /> | <img src="./docs/images/audition/01_skin_light_tweaked.png" alt="Light Tweaked Skin" width="420" /> |

---

## Architecture: Offline Intelligence + Zero-Allocation Real-Time DSP

ROBOVOX-64 strictly separates **offline acoustic analysis** from **real-time audio thread execution**:

```mermaid
flowchart LR
    Song["Reference Song or 10s DAW Capture"] --> Mode1["Mode 1: Python Profiler (ONNX Stem + W2^2 CMA-ES)"]
    Mode1 --> Profile[".rvxprofile.json v2 (4 Variants + 16-Band Residual EQ)"]
    Profile --> Mode2["Mode 2: Pure C++20 Zero-Alloc DSP Engine"]
    Voice["Live Vocal / Mic / Sidechain"] --> Mode2
    Midi["Optional MIDI Chords (0-Sample Latency)"] --> Mode2
    Mode2 --> Out["VST3 / AU / Standalone / CLI Output"]
```

- **Mode 1 (`tools/robovox_profiler/`)**: Offline Python worker running ONNX vocal isolation, hotspot scoring, MDL scale/octave-gravity estimation, and $\mathcal{W}_2^2$ CMA-ES optimization.
- **Mode 2 (`src/dsp/`)**: Header-only, zero-allocation C++20 DSP core (`Andy Simper TPT-SVF` 16-band bank, `YIN` F0 tracker, 7 carrier models, 4 carrier-less engines incl. `KeroTune97`, `ResidualMatchFilter16`, and `PostCharacterChain`) guaranteeing sample-identical output across VST3, AU, Standalone, and CLI.

---

## Quick Start (macOS Build, Install & CLI)

### Option A: Pure C++20 DSP & CLI Only (Zero External Dependencies)

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DROBOVOX_BUILD_PLUGIN=OFF
cmake --build build
ctest --test-dir build --output-on-failure   # 21/21 Passed
```

### Option B: Full Plugin Suite (VST3 / AU / Standalone + Song Profiler)

1. Bootstrap **JUCE 8.0.10** (`external/JUCE`), `.venv`, and optionally the ONNX vocal-separation model (`--with-onnx`):

```bash
./scripts/bootstrap_deps.sh --with-onnx
```

2. Build, test, and install into macOS DAW folders (`~/Library/Audio/Plug-Ins/{VST3,Components}`):

```bash
cmake -S . -B build-plugin -G Ninja -DCMAKE_BUILD_TYPE=Release -DROBOVOX_BUILD_PLUGIN=ON
cmake --build build-plugin
ctest --test-dir build-plugin --output-on-failure   # 23/23 Passed

./scripts/install.sh
auval -v aumf Rv64 Jrvs
```

3. Run the full E2E & Python verification suite:

```bash
./tests/run_e2e.sh --skip-build
.venv/bin/python -m pytest tests/test_wav_analysis.py tests/test_any_song_profiler.py -v
```

### CLI Quick Examples

```bash
# List all 16 factory presets
build/robovox_cli --presets

# Apply iconic era presets
build/robovox_cli --in voice.wav --out thunder.wav --preset thunder_cry --normalize-input -12
build/robovox_cli --in voice.wav --out faster.wav --preset faster_stronger --normalize-input -12
build/robovox_cli --in voice.wav --out euro_blue.wav --preset euro_blue --normalize-input -12

# Carrier-Optional direct engines (auto | euro_direct | glitch | droid)
build/robovox_cli --in voice.wav --out glitch.wav --engine glitch --datarate 18 --robot 1.0
build/robovox_cli --in voice.wav --out droid.wav --engine droid --resonance 15 --formant -3

# Forge a .rvxprofile.json directly from a reference track
.venv/bin/python scripts/analyze_to_profile.py \
  --in reference_robot.wav \
  --out ~/Library/Audio/Presets/ROBOVOX-64/User/my_robot.rvxprofile.json \
  --name "MY ROBOT VOICE"
```

---

## Maintenance Policy

> I do not plan to provide ongoing maintenance for this project (such as triaging Issues or reviewing/merging Pull Requests).
>
> Please feel free to **fork this repository** and reshape it into whatever ideal robot-voice instrument you imagine! It is published under the **MIT License**, so modify, experiment, and redistribute freely.

---

## License & Notices

- **MIT License** — See [LICENSE](./LICENSE) for full terms covering all source code, presets, Python tools, and scripts in this repository.
- **JUCE 8 Note** — `external/JUCE` is not included in this repository (`./scripts/bootstrap_deps.sh` clones JUCE `8.0.10` locally). If you compile and distribute VST3/AU/Standalone binaries linked against JUCE 8, ensure compliance with Raw Material Software's JUCE 8 license terms (GNU AGPLv3 or a JUCE Personal/Indie/Pro license). The pure C++20 DSP core (`src/dsp/`) and `robovox_cli` (`-DROBOVOX_BUILD_PLUGIN=OFF`) have zero JUCE dependencies.
- **Trademark & Audio Notice** — All artist, song, and hardware product names cited in documentation or preset homages belong to their respective owners and are used purely for sound-design reference. No copyrighted commercial audio recordings are included in this repository.
