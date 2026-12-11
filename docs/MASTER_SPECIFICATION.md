# ROBOVOX-64 マスター仕様書 ＆ 次世代バージョンアップ基礎構造定義書

- **文書種別**: Master Product Specification & Foundational Architecture Baseline
- **対象プロダクト**: **ROBOVOX-64** (Vintage Voice-Input Robot Vocoder & Multi-Engine Voice Suite — VST3 / AU / Standalone / CLI)
- **確定バージョン**: **`v3.4.1` Production Locked**（汎用プリセット名・キャリアラベル統一 + macOS/Windows/Linux クロスプラットフォーム配布 + `KeroTune97Engine` + 18+ Sound Preset Browser Drawer + Live Engine Preset Audition + Auto-MIDI Chord Injector + Interactive `CATALOG.html` + Bundled ONNX MDX-Net + Guided 3s My Voice Calibration Wizard + Ear-First Song-to-Robot + Carrier-Optional 4層 DSP + 16ファクトリープリセット + 4 Carrier-less Direct エンジン + `.rvxprofile.json` v2 + 4スキン統合UI + ポータブル App-Support バンドル）
- **実装・検証済み構成**: `v1.1.0` ベースライン → `v1.2.0` → `v2.0.0` → `v3.0.0` → `v3.1.0` → `v3.2.0` → `v3.3.0` → `v3.4.0` → **`v3.4.1`**（汎用プリセット名・UI キャリア表記刷新＆マルチ OS リリース自動化）
- **確定日**: 2026-12-11

---

## 1. プロダクト・コンセプト確定仕様（Core Concept, 4 Pillars & Non-Goals）

### 1.1 コアコンセプト
> **「複雑なエフェクトチェインも、面倒なルーティングも不要。声を入れてプリセットを一発選ぶだけであらゆるロボットボイスを呼び出せ、さらに『参照曲・音声の解析』から自分だけの再現プリセットを自動生成・微調整できる、ロボットボイス特化型エフェクター。」**

既存VST市場の網羅調査（[vst_effector_architecture_and_schematics_report.md](./VST_AND_HARDWARE_SCHEMATICS_RESEARCH.md)）により、既存の商用プラグインは「生成専用ボコーダー（VocalSynth 2 / OVox / ORANGE VOCODER IV 等）」か「一般シンセ逆推定（Synplant 2 Genopatch）」か「ミックス支援（Nectar 4 Audiolens）」かに分断されており、**「参照楽曲のロボット声を解析し、編集可能なマルチエンジン・プリセットとして即座に生成・演奏できるプラグイン」は存在しない** ことが確定しています。ROBOVOX-64 はこの市場空白を埋める唯一無二のプロダクトとして定義します。

### 1.2 4大設計原則（Design Pillars）
1. **One-Click Instant Robot（プリセット一発完結）**: プリセットは単なるノブ値ではなく「発声エンジン・ピッチ制御・子音処理・空間処理」の完全レシピ。選んだ瞬間に完成形のロボットボイスが鳴る。
2. **Carrier-Optional Multi-Paradigm（音源非前提・多方式統合）**: シンセ音源（キャリア）で声を変調する方式（ボコーダー／トークボックス／LPC）と、音源を持たず声を直接加工する方式（TD-PSOLA／サンプリング／スタッター／リング変調）をフレームワーク上で対等に統合する。
3. **Voice-First, Zero-Routing Default × MIDI/Sidechain 拡張**: 既定の `AUTO` モードでは声を入力するだけで即鳴動し、演奏したい時だけ `MANUAL`（MIDI和音・単音）や `Sidechain`（`v1.2.0`）へシームレスに拡張できる。
4. **Unified Macro Control & Bit-Exact Trust（統一感覚語彙 × 決定的再現性）**: 内部が7エンジン以上に拡張されてもフロントパネルは感覚的な9ノブ語彙で統一し、Pure C++20 DSP により VST3 / AU / Standalone / CLI 間で完全同一・SHA256 Bit-Exact の音響を保証する。

### 1.3 非目標（Non-Goals — やらないこと）
- 汎用マルチエフェクター化（ロボットボイスに無関係な汎用リバーブ／ディレイ単体機にはしない）。
- 汎用シンセサイザー化（複雑なLFOマトリクスやオシレーター細部を強制露出しない）。
- ユーザーにパッチングを強いるモジュラー構造化（「一発プリセット」の対極）。
- 特定1曲・1アーティスト専用機への閉じ込め（名曲オマージュは強力資産としつつ総合ロボットボイス機として拡張）。

---

## 2. 全体システム・アーキテクチャ図（Dual-Plane: Mode 1 解析 × Mode 2 リアルタイム再現）

ROBOVOX-64 の全体基礎構造は、重負荷な AI 分離・逆推定を担う **Mode 1（オフライン徹底調査プレーン）** と、ゼロヒープ・リアルタイム安全な **Mode 2（C++20 再現プレーン）** を **`.rvxprofile.json` 契約** で明確に分離・接続する Dual-Plane 構造を採用します。

```mermaid
flowchart LR
    Ref["参照楽曲 / 10s Live Capture / My Voice 3s"] --> M1

    subgraph M1["Mode 1: Out-of-Process Song Profiler (App-Support Portable Bundle)"]
        R1["P1. Hotspot Scanner (960-bin + 1.8-6.0s + Archetype)"] --> R2["P2. Surgical Isolate (<115Hz Suppress + 2-16Hz Comod)"]
        R2 --> R3["P3. Forensic Disentangle (Full-Slice Inharmonic Polyphony)"]
        R3 --> R4["P4. Prosody-Matched CMA-ES (4-Strand + 16-Band Residual EQ)"]
        R4 --> R5["P5. Objective Gate + Evolve (sigma=0.08 + 7 Ear Nudges)"]
    end

    R1 -->|"slice-preview (<0.5s)"| RefDual["Dual Ref Cache (-16 LUFS MIX / STEM)"]
    R5 -->|".rvxprofile.json v2 + strand_scores"| M2

    subgraph M2["Mode 2: リアルタイム再現プレーン (Pure C++20 / JUCE 8)"]
        Bank["UserPresetManager (v3 Full-Field Save)"] --> UI["4-Skin UI + 960-bin Zoom/Trim Drawer"]
        RefDual --> UI
        InAudio["Main Vocal Input + MIDI"] --> Bus["VoiceAnalysisBus (YIN / CustomMask / OctaveGravity / Live 0-Latency)"]
        SC["External Sidechain"] --> Router
        Bus --> Router["VoiceEngineRouter (DualHybrid / AutoChord / 10ms XFade)"]
        Router --> Post["PostCharacterChain (ResidualMatchFilter16 / Bleed / Crush / BBD / Trim)"]
    end

    Post --> Out["Stereo Audio Output (VST3 / AU / Standalone / CLI)"]
```

### Mode 1 / Mode 2 境界契約（Clean Handoff Contract）
| 項目 | Mode 1（解析・学習側） | Mode 2（リアルタイムプラグイン側） |
| :--- | :--- | :--- |
| **実行環境** | オフライン CLI / ワーカー（`scripts/analyze_to_profile.py` 等） | Pure C++20 ヘッダーオンリー DSP + JUCE 8 UI |
| **AI / Python 依存** | 許容（Demucs / MDX / RoFormer / Wav2Vec2 / 最適化器） | **完全ゼロ（0% 外部推論・ヒープ確保ゼロ）** |
| **受け渡しデータ** | `.rvxprofile.json`（4候補バリアント＋選定根拠＋`scale_id`＋`loudness_trim_db`） | メッセージスレッドで読込・パースし、ロックフリーで DSP へ適用 |
| **保存先基準** | `~/Library/Audio/Presets/ROBOVOX-64/User/`（環境変数／引数で上書き可） | 左記プライマリフォルダ監視 ＋ Drag & Drop 即時読込 |

---

## 3. 現行ベースライン確定仕様（ROBOVOX-64 `v1.1.0` + 4スキン統合UI）

### 3.1 現行 C++20 DSP 信号経路（`src/dsp/RobovoxEngine.h`）

```mermaid
flowchart LR
    In["Mono/Stereo Input"] --> Yin["YIN PitchDetector + 3-Tap Median"]
    In --> Fric["FricativeDetector (ZCR + Centroid)"]
    In --> Delay["Delay Alignment (L samples)"]
    MIDI["Delayed MIDI Events (Notes / Bend / CC#1 / CC#64)"] --> Target["Auto / Manual Target + Scale Snap"]
    Yin --> Target
    Target --> Carrier["7-Engine Carrier / Direct Synth (Osc3x / SpeechLsi / MoogTalk / Dx100Fm / KorgFormant / DigitechTalker / EuroVocalist)"]
    Delay --> Vocoder["16-Band TPT-SVF Filterbank + BA662A OTA + S&H"]
    Carrier --> Vocoder
    Vocoder --> Bleed["Consonant HPF Bleed"]
    Fric --> Bleed
    Bleed --> Crush["12-bit DAC Crusher"]
    Crush --> BBD["MN3009 BBD Stereo Chorus"]
    BBD --> Out["Dry/Wet Mix + Output Gain"]
```

### 3.2 実装済み 7 エンジン一覧（`robovox::CarrierModel`）
| `CarrierModel` 値 | 名称 | 内部物理／DSPモデル | 主な参照ハードウェア／文献 |
| :---: | :--- | :--- | :--- |
| `0` | `Auto` | プリセット・ノブ値連動自動モーフィング | v1.1.0 互換自動ルーティング |
| `1` | `Osc3x` | PolyBLEP 3xOsc / VP-330 Divide-Down Strings + Ensemble | Roland VP-330 / SVC-350 |
| `2` | `SpeechLsi` | LPC声道＋チャープ励起／音素フォルマント合成 | TI TMS5100 (Speak & Spell) / Votrax SC-01 |
| `3` | `MoogTalk` | Minimoog VCO + EV 1823M + 1.6m ビニールチューブ導波管 | Minimoog + Heil Talk Box (Zapp) |
| `4` | `Dx100Fm` | 4-Op FM (Algorithm 2) + 1.6m ビニールチューブ導波管 | Yamaha DX100 + Talk Box |
| `5` | `KorgFormant` | KLM-62 3バンド並列 `HTV P873D` バクトロール＋MFBP 共鳴 | KORG PS-3100 (`KLM-62`, YMO) |
| `6` | `DigitechTalker` | 24次オールポール格子 LPC `NuVo` 広帯域＋無声歯擦音バイパス | DigiTech Talker (`ADSP-2186`) |
| `7` | `EuroVocalist` | リアルタイム4ボイス TD-PSOLA ピッチシフト＋音階クオンタイズ | DigiTech MIDI Vocalist (IVL TD-PSOLA) |

### 3.3 APVTS 全12パラメータ確定仕様（互換性固定ID）
| APVTS Parameter ID | パラメータ名 | 範囲 / 選択肢 | 初期値 | フロントUI 感覚ラベル（3層ラベル） |
| :--- | :--- | :--- | :--- | :--- |
| `mode` | Mode | `AUTO` (0) / `MANUAL` (1) | `AUTO` (0) | `[AUTO]` / `[MANUAL]` Push Button |
| `character` | Character | `MODERN` (0) / `RETRO` (1) | `MODERN` (0) | `MODERN` / `RETRO` Rocker Switch |
| `carrier` | Carrier | `0..7` (`AUTO` .. `EURO VOCALIST`) | `AUTO` (0) | 7-Engine Micro-Pills + `<` / `>` Selector |
| `robot` | Robot | `0.0 .. 1.0` (`%`) | `0.80` | **ROBOT**（音程ロック強度） |
| `resonance` | Resonance | `3.0 .. 18.0` (`Q`) | `10.0` | **EDGE**（フィルター共鳴の鋭さ） |
| `datarate` | Data Rate | `10.0 .. 200.0` (`Hz` / `SMOOTH`) | `40.0` | **STEP RATE**（S&H更新速度） |
| `formant` | Formant | `-12.0 .. +12.0` (`st`) | `0.0` | **VOICE SIZE**（声道の大きさ） |
| `consonant` | Consonant | `0.0 .. 1.0` (`%`) | `0.25` | **CLARITY**（子音・歯擦音の明瞭度） |
| `crush` | Crush | `0.0 .. 1.0` (`%`) | `0.50` | **CRUSH**（12-bit DAC ローファイ感） |
| `chorus` | Chorus | `0.0 .. 1.0` (`%`) | `0.30` | **CHORUS**（BBD ステレオアンサンブル） |
| `mix` | Mix | `0.0 .. 1.0` (`%`) | `1.00` | **MIX**（原音とのブレンド） |
| `output` | Output | `-24.0 .. +12.0` (`dB`) | `0.0` | **OUTPUT**（最終出力レベル） |

### 3.4 全16ファクトリープリセット確定一覧（SHA256 Bit-Exact 不変保証）
インデックス `0..15` は `src/dsp/RobovoxPresets.h` に `constexpr` 定義され、`.aupreset` / `.vstpreset` / `demo_audio/presets/*.wav` の SHA256 完全一致がテストで保証されています。

| Index | Preset ID | Display Name | Mode | Character | Carrier Engine |
| :---: | :--- | :--- | :---: | :---: | :--- |
| `0` | `default` | `01: STUDIO DEFAULT` | Auto | Modern | `Auto` (`Osc3x`) |
| `1` | `apeman` | `02: ELECTRONIC APEMAN` | Auto | Retro | `Auto` (`SpeechLsi`) |
| `2` | `apeman_open` | `03: APEMAN OPEN (CLASSIC)` | Auto | Retro | `Auto` (`SpeechLsi`) |
| `3` | `apeman_tube` | `04: APEMAN TUBE (CLEAN CHIP)` | Auto | Retro | `Auto` (`SpeechLsi`) |
| `4` | `apeman_grit` | `05: APEMAN GRIT (CHIP)` | Auto | Retro | `Auto` (`SpeechLsi`) |
| `5` | `apeman_ambient` | `06: APEMAN AMBIENT (3xOSC)` | Auto | Retro | `Auto` (`Osc3x`) |
| `6` | `apeman_midi` | `07: APEMAN VOCODER (MIDI)` | Manual | Retro | `Auto` (`Osc3x`) |
| `7` | `electric_cafe` | `08: ELECTRIC CAFE 1986` | Auto | Retro | `Auto` (`Osc3x`) |
| `8` | `votrax_raw` | `09: VOTRAX SC-01 RAW` | Auto | Retro | `Auto` (`SpeechLsi` + Votrax) |
| `9` | `kling_klang` | `10: KLING KLANG STRINGS` | Manual | Modern | `Auto` (`Osc3x` VP-330) |
| `10` | `digital_love` | `11: DIGITAL LOVE` | Auto | Modern | `Auto` (`Osc3x` DigitalLove) |
| `11` | `dance_floor` | `12: DANCE FLOOR` | Auto | Modern | `MoogTalk` (Engine 1) |
| `12` | `computer_love` | `13: COMPUTER LOVE FM` | Auto | Modern | `Dx100Fm` (Engine 2) |
| `13` | `rydeen_joa` | `14: RYDEEN JOA` | Auto | Modern | `KorgFormant` (Engine 5) |
| `14` | `harder_better` | `15: HARDER BETTER TALKER` | Auto | Modern | `DigitechTalker` (Engine 6) |
| `15` | `blue_da_ba_dee` | `16: BLUE DA BA DEE` | Auto | Modern | `EuroVocalist` (Engine 7) |

### 3.5 UI/UX 確定仕様（760×420・4スキン統合版）
- **4つの切替可能スキン**（ヘッダー `[SKIN]` ボタンで切替、APVTS 外の `juce::PropertiesFile` へ永続化、WCAG 2.x コントラスト検証済み）:
  - Skin 0: `KLING-KLANG PRECISION SILVER`（Opus 5.5）
  - Skin 1: `OBSIDIAN INSTRUMENT AMBER`（Opus 5.5）
  - Skin 2: `TITANIUM LAB SATIN`（Gemini 4 CARBON — セクション色分けリング＋極性脚注）
  - Skin 3: `FORGED CARBON CYBER`（Gemini 4 CARBON — 45°鍛造カーボン調背景＋3ストップ光学ストライプ）
- **UX補助機能**: `Touch-to-Explain`（操作中ノブの極性・効果・現在値を OLED に即時解説）、`Cliff-Aware`（境界域ハッチング＋磁気デテント＋フェード警告）、`Ghost Needles` + `ΔN` + `[A/B]` 比較、`MIDI KEY WAIT` レスキューガイド（点滅鍵盤アイコン）。

---

## 4. 今後のバージョンアップ基礎構造（`v1.2.0` & `v2.0.0` Extension Architecture）

### 4.1 ユーザープリセット＆解析契約基礎（`v1.2.0` 確定設計）
1. **プライマリ保存先**: macOS 標準 `~/Library/Audio/Presets/ROBOVOX-64/User/`（テスト・ポータブル実行向けに環境変数／引数で上書き可能）。
2. **`.rvxprofile.json` 構造**:
   - 1つの解析結果ファイル内に **4バリアント**（`CLOSEST` / `BALANCED` / `HARDWARE-PURE` / `CREATIVE`）を格納し、`Synplant 2 Genopatch` と同様にプラグイン内 `CandidateTree` オーバーレイで即時試聴・選択し、9つの感覚ノブで微調整した結果をユーザープリセットとして保存可能にする。
   - 各バリアントに `engine_id`, `scale_id`, `root_pc`, `loudness_trim_db`, `params`, および選定根拠 `rationale`（なぜそのエンジンが選ばれたか／ギャップフラグ）を保持する。
3. **汎用 `ScaleQuantizer`**: 現行 `RobovoxEngine.h` 内の4曲ハードコード関数を `src/dsp/core/ScaleQuantizer.h` へ分離し、12音ルート×汎用スケールをデータ駆動で適用できるようにする。
4. **External Sidechain & Live Zero-Latency**:
   - ステレオ Sidechain バスを追加し、外部シンセ／ギターを16バンドフィルターバンクへ直結可能にする。
   - `Manual`（MIDI演奏）時等に YIN 先読み遅延をバイパスする **Live Zero-Latency（`getLatencySamples() == 0`）** モードを追加する。

### 4.2 `v2.0.0` Carrier-Optional 4層基礎構造（`src/dsp/` 拡張骨格）

```mermaid
flowchart LR
    In["Audio Input + MIDI + Sidechain"] --> L1

    subgraph L1["Layer 1: VoiceAnalysisBus (共通解析バス)"]
        Align["Delay Alignment / Zero-Latency Switch"]
        Pitch["YIN F0 + ScaleQuantizer (12-Root Data-Driven)"]
        Fric["Fricative & Onset Detector"]
    end

    L1 -->|"VoiceAnalysisFrame"| L2["Layer 2: VoiceEngineRouter (std::variant + 10ms XFade)"]

    subgraph L3["Layer 3: Pluggable Voice Engines (Active Engine Only)"]
        Legacy["LegacyVintageEngine (v1.1.0 16-Preset SHA256 Compat)"]
        Direct["Carrier-less: EuroVocalist / SamplingGlitch / MetallicDroid"]
        Driven["Carrier-Driven: ClassicVocoder / Talkbox / SpeechLSI / Korg / Talker"]
        Toolbox["Optional SynthToolbox (Osc3x / Minimoog / DX100 / Glottal)"]
        Toolbox -. "必要な時のみ呼出" .-> Driven
    end

    L2 --> Legacy
    L2 --> Direct
    L2 --> Driven

    Legacy --> L4
    Direct --> L4
    Driven --> L4

    subgraph L4["Layer 4: PostCharacterChain"]
        Post["Consonant Bleed -> DAC Crush -> MN3009 BBD -> Auto-Gain Trim"]
    end

    L4 --> Out["Stereo Output"]
```

### 4.3 ハードウェア回路図知見の段階的反映ポリシー
`schematics/` に取得・検証済みの実物回路図（`Sennheiser VSM-201` / `Roland SVC-350 & VP-330` / `Korg VC-10 & PS-3100 KLM-62` / `Heil Talk Box` / `Votrax SC-01` / `TI TMS5100`）に基づく精密化（VSM-201 `B112` ポーズ検出ゲート、Heil Talk Box 260/400Hz 保護HPF、KLM-62 `HTV P873DX3` バクトロール非対称応答等）は、**明示的な新フラグ／新プリセット専用パス**として追加し、既存16ファクトリープリセットの音響を一切変更しない。

---

## 5. 承認済みバージョンアップ・ロードマップ（`v1.1.0` → `v1.2.0` → `v2.0.0`）

| バージョン | トラック / スコープ | 実装・検証済み内容（確定） | 検証ゲート実績 |
| :---: | :--- | :--- | :--- |
| **`v1.1.0`** | **確定ベースライン（済）** | 7エンジン、16プリセット（SHA256固定）、4スキン統合UI、モード1 PoC基盤 | CTest `18/18` 合格・SHA256 `16/16` 一致 |
| **`v1.2.0`** | **Track 1 + Track 2（済・commit `774589f`）** | `ScaleQuantizer` 分離、`.rvxprofile.json` スキーマ、`UserPresetManager`（`~/Library/Audio/Presets/ROBOVOX-64/User/`）、`CandidateTree`（4バリアント）、`scripts/analyze_to_profile.py`、External Sidechain バス、Live Zero-Latency（`Manual` 時 `0` サンプル遅延） | 16プリセット SHA256 完全一致・Sidechain/Zero-Latency/UserPreset CTest 合格 |
| **`v2.0.0`** | **Track 3（確定・commit `02cebf4`）** | `VoiceAnalysisBus` ＋ `VoiceEngineRouter`（`std::variant` + 10ms XFade）、`LegacyVintageEngine` 分離、Carrier-less 直結エンジン（`EuroVocalistEngine`, `SamplingGlitchEngine`, `MetallicDroidEngine`）、`PostCharacterChain` | DSP CTest **`19/19`**・Plugin CTest **`21/21`**・E2E **`68 passed`**・WAV 解析 **`10 passed`**・SHA256 **`16/16`** 完全一致 |
| **`v3.0.0`** | **Any-Song Robot Twin（確定）** | `tools/robovox_profiler` 6段パイプライン、`SongProfilerDrawer`（`760×420 ⇄ 760×580`）、`ResidualMatchFilter16`、`AutoChordHarmonizer`、`DualEngineConfig`、自己完結 DAW ステート | DSP CTest **`20/20`**・Plugin CTest **`22/22`**・E2E **`68 passed`**・Pytest **`14 passed`**・SHA256 **`16/16`** 完全一致 |
| **`v3.1.0`** | **Ear-First Song-to-Robot（確定）** | Pre-Gen Slice Audition、`[MIX]`/`[STEM]` デュアル参照、`960-bin` `1X/4X/16X` ズーム＆左右独立トリムハンドル、韻律同期プローブ（`_build_prosody_matched_probe`）、4バリアント個別 CMA-ES＆16バンド残差EQ、非整数倍音（`±3.5%`）和音判定、`[EVOLVE]`（`sigma=0.08`）＋7種 Ear Nudges、`saveCurrentAsUserPreset` 全 v3 フィールド保存、ポータブル App-Support バンドル（`ROBOVOX_SOURCE_DIR` 撤廃） | DSP CTest **`20/20`**・Plugin CTest **`22/22`**・`test_any_song_profiler.py` **`7 passed`**・ソース＆VST3バイナリ内 `/Users/<username>` リーク **0 件** |
| **`v3.2.0`** | **Bundled ONNX + 3s My-Voice Wizard（確定）** | 同梱 `UVR-MDX-NET-Voc_FT.onnx`、`--mode calibrate-voice`、`VoiceCalWizard`、`CaptureTarget` 分離、`install.sh` ポータブル `.venv` | DSP CTest **`20/20`**・Plugin CTest **`22/22`**・`test_any_song_profiler.py` **`10 passed`** |
| **`v3.3.0`** | **18+ Sound Browser & Live Audition（確定）** | `PresetCatalogMeta.h`、`PresetBrowserDrawer`（`760×640`、7カテゴリ、`★`お気に入り、4軸Timbre）、Live Engine Preset Audition + Auto-MIDI Chord Injector、ヘッダー `[PREVIEW]`/`[SOUNDS]`、`CATALOG.html` | DSP CTest **`20/20`**・Plugin CTest **`22/22`**・`testPresetBrowserAndLiveAudition` 合格・SHA256 **`16/16`** 完全一致 |
| **`v3.4.0`** | **`KeroTune97Engine` 初期 Auto-Tune（確定）** | `src/dsp/KeroTune97.h`（Raw 正規化自己相関 + Hermite `ratio^alpha` 直接リサンプリング + ショートスプライス）、`KeroTune97Engine`（`VoiceEngineId::KeroTune97 = 4`）、`19..21` ショーケース 3 種、`CARRIER` 第 13 項目 | DSP CTest **`21/21`**・Plugin CTest **`23/23`**・E2E **`68 passed`**・Pytest **`20 passed`**・SHA256 **`16/16`** 完全一致・`auval` 合格 |
| **`v3.4.1`** | **汎用プリセット名統一 ＆ マルチ OS リリース（確定）** | 全 16 ファクトリープリセット・UI キャリアラベル・プロファイル 19 の汎用名称統一（旧 ID 後方互換維持）、Windows x64 / Linux x86_64 クロスプラットフォーム配布対応 | DSP CTest **`21/21`**・Plugin CTest **`23/23`**・E2E **`68 passed`**・Pytest **`20 passed`**・SHA256 **`16/16`** 完全一致・`auval` 合格 |

---

## 6. 品質保証・ガバナンス不変条件（Verification & Compatibility Baseline）

すべてのバージョンアップは、以下の全検証を通過した場合のみ完了とみなします：
1. **DSP & Plugin CTest 100% 合格（警告ゼロ）**: `-Wall -Wextra -Wpedantic -Wshadow -Wconversion` ビルドで警告0件、`ctest --output-on-failure` 全スイート合格。
2. **16ファクトリープリセット SHA256 完全一致**: `demo_audio/presets/01_studio_default.wav` 〜 `16_blue_da_ba_dee.wav` の SHA256 ハッシュが1バイトも変化しないこと。
3. **スペクトル・E2E 検証**: `./tests/run_e2e.sh --skip-build` および `.venv/bin/python -m pytest tests/test_wav_analysis.py -v` 合格。
4. **絶対パス排除**: `src/`, `tests/`, `tools/`, `scripts/`, `cmake/`, `CMakeLists.txt` およびビルド済み VST3 バイナリ内に `/Users/<username>` 等のローカル絶対パスが 0 件であること（`~/Library/Application Support/Jarvis Lab/ROBOVOX-64/profiler/` 動的解決）。
5. **Original-Anchored A/B/X 聴感原則**: 人間向けの比較評価は常に「原曲オリジナル直接比較」または「入力話者ピッチ維持比較」のみで行うこと。

---

## 7. 関連ドキュメント・アーティファクト参照マップ

- **プロジェクト内設計書**:
  - [CONCEPT_DEFINITION.md](./CONCEPT_DEFINITION.md)
  - [TWO_MODE_RESEARCH_ARCHITECTURE.md](./TWO_MODE_RESEARCH_ARCHITECTURE.md)
  - [V2_FRAMEWORK_ARCHITECTURE.md](./V2_FRAMEWORK_ARCHITECTURE.md)
  - [EVOLUTION_WALKTHROUGH_V120_V200.md](./EVOLUTION_WALKTHROUGH_V120_V200.md)
- **調査・計画・オーディション成果物**:
  - [VST_AND_HARDWARE_SCHEMATICS_RESEARCH.md](./VST_AND_HARDWARE_SCHEMATICS_RESEARCH.md)
  - [BRUSHUP_IMPLEMENTATION_PLAN.md](./BRUSHUP_IMPLEMENTATION_PLAN.md)
  - [UI_AUDITION_REPORT.md](./UI_AUDITION_REPORT.md)
  - [ハードウェア回路図 PNG 群](./images/schematics/)（10本の一次データシート／サービスマニュアルに基づく検証図版）
- **Mode 1 PoC レポート**:
  - [01_ROBOT_VOICE_EXTRACTION_POC.md](./poc/01_ROBOT_VOICE_EXTRACTION_POC.md)
  - [02_ROBOT_VOICE_LEARNING_POC.md](./poc/02_ROBOT_VOICE_LEARNING_POC.md)
  - [03_GOLDEN_REFERENCE_VERIFICATION.md](./poc/03_GOLDEN_REFERENCE_VERIFICATION.md)
  - [04_DIGITAL_LOVE_TWO_MODE_POC.md](./poc/04_DIGITAL_LOVE_TWO_MODE_POC.md)
