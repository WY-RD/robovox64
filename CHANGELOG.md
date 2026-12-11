# Changelog

All notable changes to **ROBOVOX-64** are documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

---

## [3.4.1] - 2026-12-12

### Changed
- **Generic Yet Evocative Preset & UI Naming**:
  - Renamed factory presets `02`–`16` and their exported `.aupreset` / `.vstpreset` slugs to trademark-safe, generic era/synthesis names while preserving recognizable sonic lineage (e.g., `02: CYBER PRIMATE`, `08: TECHNO BISTRO 86`, `09: PHONEME IC-01 RAW`, `10: DUSSELDORF STRINGS`, `11: LOVE DIGITAL`, `12: FUNK FLOOR TB`, `13: MAINFRAME LOVE FM`, `14: THUNDER GOD CRY`, `15: FASTER STRONGER LPC`, `16: EURO BLUE 98`).
  - Renamed showcase profile `19` to `19_kero_tune_1997_hard.rvxprofile.json` (`KERO 97 HARD`) and sanitized profile rationales and `PresetCatalogMeta.h` descriptions.
  - Updated APVTS `Carrier` choices and front-panel UI badges/pills to generic hardware-archetype labels (`ANALOG TB`, `4-OP FM`, `3-BAND RES`, `LPC-24 TALK`, `SPEECH LSI`, `KEROTUNE 97 (HARD SNAP)`).
  - Updated `README.md`, `README.ja.md`, `CATALOG.md`, `CATALOG.html`, `SPECIFICATION.md`, and `docs/MASTER_SPECIFICATION.md` to `v3.4.1`.

### Fixed & Preserved
- **100% DSP Bit-Exact Invariance**: Zero DSP parameter changes; all 16 golden factory preset WAV hashes remain SHA256 identical.
- **100% Backward Compatibility**: Preserved all legacy preset IDs/aliases in `findPresetIndex()`, CLI flags, internal C++ enums, and `.rvxprofile.json` `engine_id` schema values so existing DAW sessions and user profiles recall identically.

### Added
- **Cross-Platform Multi-OS Distribution (Windows x64 & Linux x86_64)**:
  - Full MSVC (`windows-latest`, 8 MB `/STACK:8388608`, C++20 `std::numbers::pi`) and GCC/Ninja (`ubuntu-24.04`, Xvfb UI snapshot testing) cross-platform CMake & OS-native path support.
  - Dedicated OS installers: `scripts/install_windows.ps1` and `scripts/install_linux.sh`.
  - Automated GitHub Actions multi-OS release workflow (`.github/workflows/release.yml`).
- Added this `CHANGELOG.md` covering the full release history from `v1.0.0` to `v3.4.1`.

---

## [3.4.0] - 2026-12-11

### Added
- **`KeroTune97Engine` (`VoiceEngineId::KeroTune97 = 4`)**:
  - New Layer 3 Carrier-less direct engine (`src/dsp/KeroTune97.h`, `src/dsp/engines/KeroTune97Engine.h`) implementing raw normalized autocorrelation F0 tracking (zero median filter, zero hysteresis), instant 0 ms staircase pitch snapping, clean 80 Hz protective HPF, and direct `ratio^1.0` formant-coupled Hermite resampling with pitch-synchronous short splice.
  - Added 3 showcase `.rvxprofile.json` v2 profiles (`19 KERO TUNE 97`, `20 KERO POP 2000`, `21 KERO GLITCH MAX`), CLI `--engine kerotune97`, and `CARRIER` menu item 13 with `[KEROTUNE 97]` badge and Touch-to-Explain knob guidance.
  - Added `dsp_kerotune97_engine` CTest suite (DSP 21/21) and `testKeroTune97ProfileAndState` plugin test (Plugin 23/23).
- **Multi-OS Release Packages**: Added Windows x64 (`ROBOVOX-64-v3.4.0-Windows-x64.zip`) and Linux x86_64 (`ROBOVOX-64-v3.4.0-Linux-x86_64.tar.gz`) CI release builds alongside macOS Universal DMG/ZIP.

---

## [3.3.0] - 2026-12-11

### Added
- **18+ Sound Preset Browser Drawer (`760x640`)**:
  - Added `PresetCatalogMeta.h` with 7 sound categories (`ALL`, `FAV`, `TALK & FUNK`, `80S CHIP`, `CHOIR & SYN`, `TUNE & FX`, `USER TWIN`), `IN: ALL / VOICE / MIDI` filter, live text search, persistent `★` favorites, and 4-axis timbre meters (`ROBOT`, `EDGE`, `VOICE SIZE`, `SPACE`).
- **Mic-Free Live Engine Preset Audition**:
  - Built-in real-time audition bar (`EN TALK`, `JA VOCAL`, `MEL SING`, `MY 3S`), automatic 4-chord MIDI injector for `MANUAL` presets, `DRY`/`WET` instant compare, and header `[PREVIEW]` / `[SOUNDS]` buttons.
- **Interactive Sound Catalog**: Added `CATALOG.html` and `CATALOG.md` with synchronized Dry/Wet A/B browser auditioning.

---

## [3.2.0] - 2026-12-11

### Added
- **Bundled Zero-PyTorch ONNX Vocal Isolation**: Integrated `UVR-MDX-NET-Voc_FT.onnx` via `onnxruntime` (with automatic zero-dependency Mid/Side harmonic fallback) and portable `.venv` provisioning in `scripts/install.sh`.
- **Guided 3-Second My-Voice Calibration Wizard (`VoiceCalWizard`)**: Added `--mode calibrate-voice`, isolated `CaptureTarget::MyVoiceCalibration`, and automatic voice timbre/sibilance adaptation.

---

## [3.1.0] - 2026-12-11

### Added
- **Ear-First Song-to-Robot Workflow**:
  - Pre-generation slice audition with `-16.0 LUFS` `[MIX]` / `[STEM]` dual reference playback.
  - 960-bin high-resolution waveform with `1X / 4X / 16X` zoom, independent Left/Right trim handles (`1.0s–10.0s`), and auto-detected robot hotspots (`H1..H4`).
  - Prosody-matched internal probe (`_build_prosody_matched_probe`), per-variant CMA-ES + 16-band residual EQ fitting, inharmonicity-aware chord detection, `[EVOLVE]` mutation, and 7 one-click ear nudges.
  - Full v3 field persistence in `saveCurrentAsUserPreset()` and portable App-Support profiler bundling (zero hardcoded local source paths).

---

## [3.0.0] - 2026-12-10

### Added
- **Any-Song Robot Twin Architecture**:
  - Unified 6-stage out-of-process Python profiler (`tools/robovox_profiler/`: `audio_io.py`, `hotspot_scanner.py`, `surgical_isolate.py`, `forensic_disentangle.py`, `sot_loss.py` 1D 2-Wasserstein Spectral Optimal Transport, `inverse_fit.py` CMA-ES, `verify_gate.py`, `ipc_daemon.py`).
  - JUCE 8 `SongProfilerClient` (`juce::ChildProcess` + JSONL IPC) and collapsible `SongProfilerDrawer` (`760x420 <-> 760x580`) with multi-format audio drag-and-drop, 10s live DAW capture, `[REF]` loudness-matched comparison, and 16-band Target Ghost LED overlay.
  - Mode 2 Pure C++20 DSP extensions: `ResidualMatchFilter16` (`±4.5 dB` SR-adaptive TPT Peaking EQ with 0-ULP bypass), `ScaleQuantizer` v2 (`HarmonicMinor` / 12-bit `CustomMask` / octave gravity), `AutoChordHarmonizer`, and `DualEngineConfig` hybrid blending.
  - `.rvxprofile.json` v2 schema and self-contained DAW session serialization (`embeddedProfileJson` inside `getStateInformation()`).

---

## [2.0.0] - 2026-12-10

### Added
- **Carrier-Optional 4-Layer Pure C++20 DSP Framework**:
  - Layer 1 `VoiceAnalysisBus` (YIN F0, `ScaleQuantizer`, fricative detection, lookahead / zero-latency alignment).
  - Layer 2 `VoiceEngineRouter` (`std::variant` zero-heap static dispatch with 10 ms raised-cosine crossfade and 0% CPU for inactive engines).
  - Layer 3 Pluggable Engines: `LegacyVintageEngine` (maintaining 16/16 SHA256 bit-exact invariance) plus 3 Carrier-less direct engines (`EuroVocalistEngine`, `SamplingGlitchEngine`, `MetallicDroidEngine`) and showcase profiles `17` & `18`.
  - Layer 4 `PostCharacterChain` (consonant HPF bleed, 12-bit DAC crush, MN3009 BBD chorus, soft-clipper, loudness trim).

---

## [1.2.0] - 2026-12-10

### Added
- `.rvxprofile.json` v1 boundary contract schema, `UserPresetManager` user bank, `CandidateTree` 4-variant selector overlay, `[A/B]` comparison, and `scripts/analyze_to_profile.py`.
- External Sidechain input bus and Live Zero-Latency mode (0-sample latency in `MANUAL` mode).
- Standalone `ScaleQuantizer` module and 4 hardware-inspired UI skins (`Light Tweaked`, `Dark Signature`, `Titanium Lab`, `Forged Carbon`) with 3-layer Touch-to-Explain labels.

---

## [1.1.0] - 2026-11-25

### Added
- Expanded factory catalog to 16 Bit-Exact SHA256-locked presets with 7 quasi-physical carrier/tract models: PolyBLEP `3xOsc` + divide-down strings, vintage speech LSI, analog VCO + 1.6 m vinyl tube talkbox, 4-Op FM talkbox, 3-band parallel vactrol formant resonator, 24-order all-pole LPC wideband talker, and 4-voice TD-PSOLA pitch-quantized harmonizer.
- Automated `.aupreset` / `.vstpreset` / `factory_presets.json` export pipeline and full E2E VST3 / AU / CLI parity test suite.

---

## [1.0.0] - 2026-11-15

### Added
- Initial standalone C++20 DSP core (`CytomicSVF` Andy Simper TPT-SVF 16-band analysis/synthesis filter bank, `PitchDetector` YIN F0, `FricativeDetector`, `Effects` BBD chorus & 12-bit DAC crusher), offline `robovox_cli`, and JUCE 8 VST3 / AU / Standalone plugin suite.
