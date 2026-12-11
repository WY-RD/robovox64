# ROBOVOX-64 製品技術仕様書 (Technical Specification v3.4.1)

- **プロダクト名**: ROBOVOX-64 (Model RV-64)
- **確定バージョン**: **v3.4.1**（汎用プリセット名・キャリアラベル統一 + Windows/Linux クロスプラットフォーム対応 + `KeroTune97Engine` 1997年式ハードスナップケロボイス + 18+ Sound Preset Browser Drawer + Live Engine Preset Audition + Auto-MIDI Chord Injector + Interactive `CATALOG.html` + Bundled ONNX MDX-Net + Guided 3s My Voice Calibration Wizard + Ear-First Song-to-Robot + Carrier-Optional 4層 DSP + 16ファクトリープリセット + `.rvxprofile.json` v2 + 4スキン統合UI）
- **開発元**: Jarvis Lab (`Manufacturer: Jrvs` / `Plugin Code: Rv64` / `AU Type: aumf`)
- **対応フォーマット**: VST3 / Audio Unit (`aumf`) / Standalone App / CLI (`robovox_cli`)
- **対応環境**: macOS 12.0+ Universal Binary（Apple Silicon `arm64` + Intel `x86_64`）、サンプルレート 44.1–192 kHz、任意ブロック長（1サンプル含む）
- **上位仕様書**: [docs/MASTER_SPECIFICATION.md](./docs/MASTER_SPECIFICATION.md)

---

## 1. コアコンセプトと設計境界

**ROBOVOX-64** は、複雑なルーティングやエフェクトチェインを組むことなく、**音声入力に対してプリセットを一発選ぶだけであらゆるロボットボイスを呼び出せる特化型ボーカルプロセッサー**です。

システム全体は 2 つのプレーンを `.rvxprofile.json` v2 契約および JSONL IPC で分離した Dual-Plane 構成を取ります：
1. **Mode 1（オフライン／Out-of-Process 解析プレーン）**: `tools/robovox_profiler/ipc_daemon.py`（`--mode scan` / `slice-preview` / `profile` / `calibrate-voice`）により、同梱 `UVR-MDX-NET-Voc_FT.onnx`（`onnxruntime` 純 NumPy/SciPy MDX-Net 分離＋位相整合ボコーダー再融合、`ROBOVOX_ONNX_MODEL_PATH` 注入）を用いた高品質ボーカル分離、適応的ホットスポット抽出（`1.8s..6.0s` + `archetype`）、全スライス非整数倍音（`±3.5%`）和音判定、発話韻律同期プローブを用いたマルチストランド真性 CMA-ES 最適化、反復進化（`--evolve-profile` / `--evolve-variant` / `--nudge`）、および 3 秒自声キャリブレーション（`--user-voice` / `voice_calibration.py`）を実行。
2. **Mode 2（リアルタイム再現プレーン — Pure C++20 + JUCE 8）**: AI 推論・ヒープ確保・ロックを一切含まないゼロアロケーション DSP コアにより、DAW 上でリアルタイム変換および `-16.0 LUFS` `[MIX]`/`[STEM]` デュアルリファレンス試聴を実行。ポータブル実行時は `~/Library/Application Support/Jarvis Lab/ROBOVOX-64/profiler/` を最優先探索し（`ROBOVOX_CLI_BIN` 注入）、ハードコード絶対パスを一切含みません。

---

## 2. DSP アーキテクチャ（Carrier-Optional 4層構造）

```text
Audio Input (+ Optional Sidechain + MIDI)
  │
  ▼ [Layer 1: VoiceAnalysisBus]  (src/dsp/core/VoiceAnalysisBus.h)
  │  ├─ Lookahead Delay Alignment (AUTO: L=1696 samples @ 48kHz / Live Zero-Latency in MANUAL: 0 samples)
  │  ├─ YIN PitchDetector (60-600 Hz) + 3-Tap Median + ScaleQuantizer (12-Root)
  │  ├─ FricativeDetector (5ms frame: HF ratio + ZCR)
  │  └─ Delayed MIDI State (8-Voice Poly / Pitch Bend / CC#1 / CC#64 Formant Freeze)
  │
  ▼ [Layer 2: VoiceEngineRouter]  (src/dsp/core/VoiceEngineRouter.h)
  │  └─ std::variant Static Dispatch + 10ms Raised-Cosine Crossfade (Active Engine Only, 0% Idle CPU)
  │
  ├──► [Layer 3A: LegacyVintageEngine] (src/dsp/engines/LegacyVintageEngine.h)
  │      └─ 7 Carrier-Driven Vintage Engines (16 Factory Presets SHA256 Bit-Exact):
  │         Auto / 3xOsc (VP-330) / SpeechLSI (TMS5100+Votrax) / MoogTalk (1.6m Tube) /
  │         Dx100Fm (Alg.2) / KorgFormant (PS-3100 KLM-62) / DigitechTalker (LPC-24 NuVo) / EuroVocalist
  │
  └──► [Layer 3B: Carrier-less Direct Engines] (Zero CarrierSynth Dependency)
         ├─ EuroVocalistEngine    (4-Voice TD-PSOLA Pitch Shift + Scale Quantizer)
         ├─ SamplingGlitchEngine  (Granular / Stutter / Micro-Loop Pitch Shifter)
         ├─ MetallicDroidEngine   (Comb Resonator / Ring Modulator / AM Transceiver)
         └─ KeroTune97Engine      (Raw Autocorrelation + Zero-Hysteresis Quantizer + ratio^1.0 Resampling)
  │
  ▼ [Layer 4: PostCharacterChain]  (src/dsp/core/PostCharacterChain.h)
     └─ Consonant HPF Bleed (>2.5 kHz) ─► 12-bit DAC Crusher ─► MN3009 BBD Stereo Chorus
        ─► Dry/Wet Mix ─► tanh Soft-Clipper ─► Output Gain + Profile Loudness Trim
```

---

## 3. APVTS パラメータ仕様（全12ホスト公開パラメータ）

| Parameter ID | 表示名 | 範囲 / 選択肢 | 初期値 | フロントUI 3層感覚ラベル |
| :--- | :--- | :--- | :---: | :--- |
| `mode` | Mode | `AUTO` (0) / `MANUAL` (1) | `AUTO` | `[AUTO]` / `[MANUAL]` Push Button |
| `character` | Character | `MODERN` (0) / `RETRO` (1) | `MODERN` | `MODERN` / `RETRO` Rocker Switch |
| `carrier` | Carrier | `0..7` (`AUTO`, `3xOSC`, `CHIP LSI`, `MOOG TB`, `DX100 FM`, `KORG RES`, `DIGITECH TALKER`, `EURO VOCALIST`) | `AUTO` | 7-Engine Micro-Pills + `<` / `>` Selector |
| `robot` | Robot | `0.0 .. 1.0` | `0.80` | **ROBOT**（音程ロック強度） |
| `resonance` | Resonance | `3.0 .. 18.0` (`Q`) | `10.0` | **EDGE**（フィルター共鳴の鋭さ） |
| `datarate` | Data Rate | `10.0 .. 200.0` (`Hz`) | `40.0` | **STEP RATE**（S&H更新速度） |
| `formant` | Formant | `-12.0 .. +12.0` (`st`) | `0.0` | **VOICE SIZE**（声道の大きさ） |
| `consonant` | Consonant | `0.0 .. 1.0` | `0.25` | **CLARITY**（子音・歯擦音の明瞭度） |
| `crush` | Crush | `0.0 .. 1.0` | `0.50` | **CRUSH**（12-bit DAC ローファイ感） |
| `chorus` | Chorus | `0.0 .. 1.0` | `0.30` | **CHORUS**（BBD ステレオアンサンブル） |
| `mix` | Mix | `0.0 .. 1.0` | `1.00` | **MIX**（原音とのブレンド） |
| `output` | Output | `-24.0 .. +12.0` (`dB`) | `0.0` | **OUTPUT**（最終出力ゲイン） |

### プロファイル／セッション拡張属性（`.rvxprofile.json` v2 & Plugin State）
- `VoiceEngineId`: `LegacyAuto` / `EuroVocalistDirect` / `SamplingGlitchDirect` / `MetallicDroidDirect` / `KeroTune97` / `DualHybrid`
- `ScaleId` + `rootPc`: `AutoLegacy` / `Chromatic` / `Major` / `NaturalMinor` / `MinorPentatonic` / `FixedMonotone` / `HarmonicMinor` / `CustomMask`（0..7、12-bit `scaleMask12` + `targetMedianMidi` + 3半音ヒステリシス `octaveGravity`）
- `retuneSpeedMs` / `formantPreserve` / `autoChordMode`（`Off` / `DiatonicTriad` / `Lush7th` + `chordIntervals` / `chordIntervalCount`）
- `dualEngine` / `residualEq16Db`（16バンド `±4.5 dB` バリアント別残差EQ） / `targetBandEnv16Db` / `hasTargetBandEnv` / `localRefCacheSha256`
- `loudnessTrimDb`: `-18.0 .. +18.0 dB`
- `Live Zero-Latency`: `MANUAL` モード時のみ `getLatencySamples() == 0` へ切替可能（`AUTO` 時は YIN 先読み整合のため `1696 samples @ 48 kHz = 35.33 ms` を報告）
- `External Sidechain`: ステレオ任意バス `Carrier Sidechain`（信号検出時 `> 1e-6f`、0.5秒ホールドで外部キャリアを合成バンクへ供給）

---

## 4. ファクトリープリセット（全16種・SHA256 Bit-Exact）＆ ユーザーバンク

- **Factory Presets (`01`〜`16`)**: `src/dsp/RobovoxPresets.h`、`presets/factory_presets.json`、`presets/au/*.aupreset`、`presets/vst3/*.vstpreset` に格納。全 16 種の基準 WAV 出力（`demo_audio/presets/01_studio_default.wav` 〜 `16_blue_da_ba_dee.wav`）は SHA256 ハッシュ完全一致で回帰保護。
- **User Profiles (`U01..`)**: プライマリ格納先は `~/Library/Audio/Presets/ROBOVOX-64/User/`（環境変数 `ROBOVOX_USER_PRESETS_DIR` で上書き可）。`saveCurrentAsUserPreset` は全 v3 拡張フィールドを欠落なく永続化。初期同梱ショーケースとして `17_sampling_glitch_shred`、`18_metallic_droid_ring`、および初期オートチューン系 3 種（`19_kero_tune_1997_cher`、`20_kero_pop_2000_snap`、`21_kero_glitch_flip_max`）の `.rvxprofile.json` を提供。

---

## 5. UI 仕様（4スキン統合ラック ＋ Ear-First `SongProfilerDrawer` v3.2）

- ウィンドウサイズ通常 `760 × 420`、`[SONG LEARN]` 展開時 `760 × 580`（2x Retina 高精細レンダリング）。
- ボトムレールに `[KEY: AUTO]`（Scale / Root / Auto-Chord メニュー）、`[REF]`（`-16.0 LUFS` リファレンススライス試聴）、`[SONG LEARN]`（`SongProfilerDrawer` 開閉）を配置。
- **Guided 3s My Voice Calibration Wizard (`TelemetryDisplay::Overlay::VoiceCalWizard`)**:
  - オーバーレイ優先順位: `Explain > VoiceCalWizard > MidiWait > CandidateTree > PresetCard > None`。
  - 524×148 OLED 内に `STEP 1/3..3/3`、`"SPEAK OR SING 'AH - EE - OO - SS' FOR 3 SECONDS"`、ライブ入力レベルメーター＆カウントダウンバー、サマリー、クリック可能なピル（`[START 3S REC]` / `[LOAD WAV]` / `[ADAPT SONG]` / `[CLEAR]` / `[CLOSE]`）を描画。
  - `CaptureTarget`（`SongReference` vs `MyVoiceCalibration`）分離により、3 秒自声録音は `userPresetsDirectory()/_my_voice_calibration.wav` へ保存され、ロード中の楽曲や `live_capture.wav` を上書きしません。起動時に `_my_voice_calibration.wav` が存在すれば自動復元されます。
- **`SongProfilerDrawer` (760×160)**:
  - **ヘッダーバッジ**: `[ONNX]` / `[DSP]` 分離バックエンド表示バッジ、およびウィザードを開くクリック可能な `[MY VOICE]` / `[VOICE CAL OK]` ピルを搭載。
  - **高解像度波形＆トリム**: `waveformPeaks960`（240 フォールバック）、`[1X]` / `[4X]` / `[16X]` ズームピル＋ホイールズーム＋水平ドラッグ、タイムルーラー（`0.0s .. duration`）、ライブ再生ヘッド（`referencePlayhead01()`）、左右独立トリムハンドル（`1.0s..10.0s`）＋中央移動、クリック可能なホットスポットピル（`H1..H4` + `archetype` 表示）。
  - **Pre-Gen 試聴 & `[MIX]`/`[STEM]` デュアル参照**: `scan_ready`・ホットスポット選択・トリム確定時に `loadReferenceSliceRange()` および `startSlicePreview()`（`--mode slice-preview`）で即座にキューし、`GENERATE 4` 実行前から `PLAY [MIX]` / `PLAY [STEM]` / `STOP [REF]` で即時試聴可能。
  - **左ペイン4ボタン & `[EVOLVE]` + Ear Nudges**: `LOAD SONG`（右クリックに `MY VOICE 3S WIZARD` 含む）、`CAPTURE 10S`（右クリックに `MY VOICE 3S WIZARD` 含む）、`GENERATE 4`（メニューから `FRESH STANDARD (4 STRANDS)` / `BUNDLED ONNX + DEEP FIT` / `EVOLVE SELECTED STRAND` / Ear Nudges を選択可能）、`PLAY [MIX]` / `PLAY [STEM]` / `STOP [REF]`。
  - **4-Strand Convergence**: `strand_scores` リアルタイム表示＋クリック選択、Shift/右クリックで選択ストランドをシードに進化再最適化。
- **`PresetBrowserDrawer` (`760 × 640`, v3.3.0)**:
  - ヘッダーの `[PREVIEW]`/`[STOP]`（`{440, 7, 60, 15}`）・`[SOUNDS]`（`{502, 7, 60, 15}`）ボタンまたは `PresetSelector` 中央クリックで開閉（`SongProfilerDrawer` と排他）。右クリックで従来の `VOICE ONLY (AUTO)` / `NEEDS MIDI (MANUAL)` ポップアップメニューを表示。
  - 7カテゴリピル（`ALL`, `FAV`, `TALK & FUNK`, `80S CHIP`, `CHOIR & SYN`, `TUNE & FX`, `USER TWIN`）、`IN: ALL / VOICE / MIDI` フィルタ、リアルタイム検索ボックス、2列×4行スクロール可能なサウンドカード（`★` お気に入り星は `PropertiesFile` へ永続化）、右ペイン Sound Inspector & Transport（`[PLAY/STOP]`、再生ヘッド、`[DRY/WET]`、`[AUTO]`、`[LOOP]`、`[VOICE: EN/JA/MEL/MY]` 切替、4軸 Timbre バー `ROBOT`/`EDGE`/`SIZE`/`SPACE`、系統・日本語演奏ヒント）。
  - **Live Engine Preset Audition & Auto-MIDI Chord Injector (`RobovoxAudioProcessor`)**: 非アクティブ時は 0 ULP 完全不変。試聴時はダブルバッファ `auditionBufs_[2]` から `10ms` フェードで `monoIn_` へ供給し、`MANUAL` モードかつ外部 MIDI 未押下時は 4コード進行（`Fm9 -> DbMaj7 -> AbMaj7 -> Eb6`、0.90秒毎）を直接 `engine_` へ注入しつつ `MIDI WAIT` オーバーレイを抑止。
- **`[SKIN]` ボタン**により 4 スキンを即時切替：`Light Tweaked`（Kling Klang Silver）/ `Dark Signature`（Studio Slate）/ `Titanium Lab`（Brushed Titanium）/ `Forged Carbon`（Forged Carbon + Amber）。
- `[A/B]` トグルによる2スロット比較、ノブ操作時の `Touch-to-Explain` フッター解説、`CandidateTree` 4候補バリアント選択バー、`.rvxprofile.json` Drag & Drop 読み込みを搭載。

---

## 6. 厳格なリアルタイム制約（Real-Time Invariants）

1. **Zero Heap / Zero Lock / Zero I/O on Audio Thread**: `prepare(sampleRate, maxBlockSize)` 後に動的メモリ確保を行わない。
2. **Pure C++20 DSP Core**: `src/dsp/` 配下は JUCE および OS API 非依存。
3. **TPT-SVF Filter Stability**: すべてのフィルターに Zavalishin/Cytomic TPT 状態変数フィルターを使用。
4. **Finite Output Guard**: 出力段に `std::isfinite` ガードと `tanh` ソフトクリップを常時適用。
