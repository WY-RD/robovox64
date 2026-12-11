# ROBOVOX-64 v3.0.0 → v3.2.0 ("Bundled ONNX + My Voice Calibration") 実装・検証ウォークスルー

**ROBOVOX-64 v3.2.0** は、v3.1.0「Ear-First Song-to-Robot」を基盤に、**同梱 ONNX MDX-Net ボーカル分離（PyTorch 不要・`onnxruntime` 純 NumPy/SciPy STFT/ISTFT）** と **Guided 3s My Voice Calibration Wizard** を統合しました。

![ROBOVOX-64 v3.2.0 Song Profiler Drawer & Target Ghost](./images/audition/08_song_profiler_drawer.png)

![ROBOVOX-64 v3.2.0 Guided 3s My Voice Calibration Wizard](./images/audition/09_voice_calibration_wizard.png)

---

## 1. システム全体アーキテクチャ（v3.1 Ear-First IPC ⇄ Pure C++20 DSP）

```mermaid
flowchart LR
    AudioIn["Song Drag&Drop / 10s Capture / My Voice 3s"] --> Daemon["tools/robovox_profiler/ipc_daemon.py"]
    subgraph M1["Mode 1: Out-of-Process Ear-First Profiler (App-Support Bundle)"]
        Daemon --> S1["P1. Hotspot Scanner (960-bin + 1.8-6.0s + Archetype)"]
        S1 --> SP["slice-preview (<0.5s MIX & STEM -16 LUFS)"]
        S1 --> S2["P2. Surgical Isolate (<115Hz Suppress + 2-16Hz Comod)"]
        S2 --> S3["P3. Forensic Disentangle (Full-Slice +-3.5% Inharmonic Polyphony)"]
        S3 --> S4["P4. Prosody-Matched CMA-ES (4-Strand + 16-Band Residual EQ)"]
        S4 --> S5["P5. Objective Gate + Evolve (sigma=0.08 + 7 Ear Nudges)"]
    end
    S5 -->|"JSONL (strand_scores, archetype) + .rvxprofile.json v2"| IPC["SongProfilerClient (juce::ChildProcess)"]
    SP -->|"slice_ready (ref_mix_path / ref_stem_path)"| RefCache["Dual Ref Cache (PLAY MIX / PLAY STEM)"]
    subgraph M2["Mode 2: Pure C++20 DSP + JUCE 8 UI"]
        IPC --> UI["SongProfilerDrawer (960-bin 1X/4X/16X Zoom + Trim Handles)"]
        RefCache --> Proc["PluginProcessor (loadReferenceSliceRange + Full v3 Save)"]
        Proc --> Eng["RobovoxEngine v3.1 (CustomMask / AutoChord / DualHybrid / ResidualMatchFilter16)"]
    end
```

---

## 2. v3.1.0 機能・モジュール別実装サマリー

- **Mode 1 プロファイラ強化 (`tools/robovox_profiler/`)**:
  - `hotspot_scanner.py`: 後方互換 `waveform_peaks`（240）に加え `waveform_peaks_960`（960）を出力。ボーカルエネルギー輪郭に基づく適応ウィンドウ（`1.8s..6.0s`）とホットスポット別 `archetype`（`VOCODER` / `CHORD-VOC` / `TALKBOX` / `HARD-TUNE` / `CHIP/DROID`）を付与。
  - `surgical_isolate.py`: `<115 Hz` キック／サブベース抑圧と `2–16 Hz` 音声共変調倍音保持（`_comodulation_scores`）を追加し、ボコーダーのシンセキャリア倍音を保護。
  - `forensic_disentangle.py`: 全スライス有声フレームにわたり `k * f0(t)` の `±3.5%` 外にある非整数倍音エネルギー比から和音ポリフォニーを判定（単音ノコギリ波を誤って `DiatonicTriad` にしない）し、`anatomy` と `rationale` に `archetype` / `ear_hints` を出力。
  - `sot_loss.py` & `inverse_fit.py`: フレーム同期 `_build_prosody_matched_probe`（`--user-voice` 対応）、16 バンド対数包絡 RMSE ＋ `8–90 Hz` 変調スペクトル項を追加した `multi_resolution_sot_loss`、4 バリアント（`CLOSEST` / `BALANCED` / `HARDWARE-PURE` / `CREATIVE`）すべての `robovox_cli` 実レンダリング＆個別 `residual_eq_16_db`・`loudness_trim_db`・`match_score_pct` 算出、および `evolve_seed_variant`（`sigma=0.08` ＋ `--nudge` 7 種: `none`, `brighter`, `darker`, `more_chord`, `mono`, `tighter`, `wider`）を実装。
  - `ipc_daemon.py`: `--mode slice-preview`（`slice_ready` で `ref_mix_path` / `ref_stem_path` を返却）、`scan_ready` の `waveform_peaks_960`、`--evolve-profile` / `--evolve-variant` / `--nudge` / `--user-voice`、および `cmaes_step` / `complete` の `strand_scores` を実装。
- **Mode 2 JUCE 8 UI / 状態保存 / ポータブル配布 (`src/plugin/`, `cmake/`, `scripts/`)**:
  - `PluginProcessor.cpp`: `saveCurrentAsUserPreset` が全 v3 拡張フィールドを保持。`loadReferenceSliceRange()`（`-16.0 LUFS` 正規化）と `referencePlayhead01()` により `GENERATE 4` 前からの即時試聴に対応。
  - `SongProfilerClient.{h,cpp}` & `PluginEditor.{h,cpp}`: `startSlicePreview()`、`refStemMode_`（`MIX`/`STEM` 切替）、`strand_scores` パースを実装。`SongProfilerDrawer`（`760×160`）に `960-bin` `[1X]/[4X]/[16X]` ズーム、タイムルーラー、`1.0s..10.0s` 左右独立トリムハンドル、`H1..H4` ピル、`LOAD MY VOICE (3S)`、Shift/右クリック進化・Ear Nudges メニュー、`PLAY [MIX]`/`PLAY [STEM]`/`STOP [REF]` を統合。
  - `cmake/Plugin.cmake`, `UiSnapshotMain.cpp`, `scripts/{install,package}.sh`: `ROBOVOX_SOURCE_DIR` を撤廃し、`~/Library/Application Support/Jarvis Lab/ROBOVOX-64/profiler/` 優先探索＋ `ROBOVOX_CLI_BIN` 環境変数注入によるポータブル構成を確立。

---

## 3. 実測検証結果（v3.1.0 完了時点）

| 検証項目 | コマンド / 対象 | 実測結果 |
| :--- | :--- | :--- |
| **DSP コア & CLI CTest** | `cmake --build build && ctest --test-dir build --output-on-failure` | **20 / 20 PASSED** |
| **プラグインスイート CTest** | `cmake --build build-plugin && ctest --test-dir build-plugin --output-on-failure` | **22 / 22 PASSED**（v3.1 新規テスト含む） |
| **Any-Song Profiler Pytest** | `.venv/bin/python -m pytest tests/test_any_song_profiler.py -v` | **7 passed** (`7.98s`) |
| **ローカル絶対パス監査** | ソースコード & `ROBOVOX-64.vst3` バイナリ内 `/Users/<username>` 検索 | **0 件** |
| **UI スナップショット再生成** | `robovox_ui_snapshot` (`docs/images/audition/08_song_profiler_drawer.png`) | **再生成完了** |

## 4. v3.2.0 追加モジュール・検証サマリー（Bundled ONNX + 3s My Voice Wizard）

- **Mode 1 ONNX 分離 & 自声キャリブレーション (`tools/robovox_profiler/`)**:
  - `onnx_separator.py`: `UVR-MDX-NET-Voc_FT.onnx`（`n_fft=7680`, `hop_length=1024`, `dim_f=3072`, `dim_t=256`, `compensate=1.021`）を `onnxruntime` + NumPy/SciPy のみで実行（PyTorch 非依存）。`surgical_isolate.py` が位相整合ボコーダー再融合と連動し、`complete` イベントで `isolation_backend`（`onnx_mdx_voc_ft_refusion` / `dsp`）を通知。
  - `voice_calibration.py` & `ipc_daemon.py`: `--mode calibrate-voice`（`--adapt-profile`, `--cal-json`）および `voice_calibrated` イベントを実装し、`--user-voice` によるプロファイル生成／既存プロファイル適応（`formant` / `consonant` / `residual_eq_16_db` / `loudness_trim_db`）を実現。
- **Mode 2 JUCE 8 UI & ポータブル配布 (`src/plugin/`, `scripts/`)**:
  - `SongProfilerClient.{h,cpp}`: `ROBOVOX_ONNX_MODEL_PATH` 環境変数注入、`startVoiceCalibration()` / `setUserVoiceFile()` / `clearUserVoiceCalibration()`、起動時 `_my_voice_calibration.wav` 自動復元、`--user-voice` 自動付与を実装。
  - `PluginEditor.{h,cpp}`: `TelemetryDisplay::Overlay::VoiceCalWizard`（優先順位 `Explain > VoiceCalWizard > MidiWait > CandidateTree > PresetCard > None`）、`CaptureTarget`（`SongReference` vs `MyVoiceCalibration`）分離、`SongProfilerDrawer` ヘッダーの `[ONNX]`/`[DSP]` ＆ `[MY VOICE]`/`[VOICE CAL OK]` バッジを実装。
  - `scripts/{package,install}.sh`: `UVR-MDX-NET-Voc_FT.onnx` 同梱および `$PROFILER_DST/.venv`（`numpy`, `scipy`, `onnxruntime`）自動構築・検証を追加。
