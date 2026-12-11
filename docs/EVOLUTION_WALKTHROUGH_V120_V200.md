# ROBOVOX-64 開発経緯・設計進化・検証結果レポート（v1.2.0 〜 v2.0.0 完了）

## 1. プロジェクト経緯とコンセプトの確立

ROBOVOX-64 は、**「ボコーダーやトークボックス、スピーチチップ、ピッチシフト等の複雑な音声合成エフェクトを『プリセット一発』で呼び出し、専門知識がなくても感覚的なノブ操作で微調整できるロボットボイス専用プラグイン」** を主軸として設計・開発を進めてきました。

さらに開発の過程で、ユーザーからの「**既存の楽曲や録音からロボットボイスの特徴を解析・学習し、それをプリセット化して即座に再現したい**」という要求を受け、**Mode 1（徹底調査・オフライン解析ワーカー）** と **Mode 2（純粋 C++20 リアルタイム再現プラグイン）** を `.rvxprofile.json` 境界契約で分離する独自アーキテクチャへ進化しました。

```mermaid
flowchart LR
    Ref["参照楽曲 / 音声ファイル"] --> M1

    subgraph M1["Mode 1: オフライン解析ワーカー (analyze_to_profile.py)"]
        Feat["F0・音階ヒストグラム・スペクトル重心・HF解析"] --> Gen["4候補レシピ生成 (CLOSEST / BALANCED / HARDWARE-PURE / CREATIVE)"]
        Gen --> Json[".rvxprofile.json (v1 Schema)"]
    end

    Json -->|"Drag & Drop / User Bank"| M2

    subgraph M2["Mode 2: ROBOVOX-64 VST3 / AU / Standalone (Pure C++20)"]
        Mgr["UserPresetManager (Factory 16 + User N)"] --> Tree["CandidateTree UI (4候補即時A/B試聴)"]
        Tree --> Engine["RobovoxEngine (TPT-SVF / YIN / ScaleQuantizer)"]
        SC["External Sidechain Bus (自動信号検出)"] --> Engine
        Engine --> Post["Post Chain (Consonant Bleed / 12-bit DAC / BBD Chorus)"]
    end
```

### 設計仕様・調査ドキュメント一覧
- コンセプト定義書: [CONCEPT_DEFINITION.md](../docs/CONCEPT_DEFINITION.md)
- 2モード徹底調査アーキテクチャ: [TWO_MODE_RESEARCH_ARCHITECTURE.md](../docs/TWO_MODE_RESEARCH_ARCHITECTURE.md)
- v2.0 音源非前提フレームワーク設計書: [V2_FRAMEWORK_ARCHITECTURE.md](../docs/V2_FRAMEWORK_ARCHITECTURE.md)
- 商用9VST・ヴィンテージ8機材回路図調査レポート: [vst_effector_architecture_and_schematics_report.md](./VST_AND_HARDWARE_SCHEMATICS_RESEARCH.md)
- ブラッシュアップ実装計画: [robovox64_brushup_plan.md](./BRUSHUP_IMPLEMENTATION_PLAN.md)
- 統合仕様書・マスターアーキテクチャ: [robovox64_master_spec_and_architecture.md](./MASTER_SPECIFICATION.md)

---

## 2. Gemini 4 Carbon × Claude Opus 5.5 統合 4スキン ラック UI & 感覚操作 UX

両モデルによる UI/UX オーディションを経て、操作体系を完全に統一したまま見た目だけを瞬時に切り替えられる **4スキン対応メタリックラック UI**（`760×420` 固定レイアウト）と、専門用語を排した感覚的マイクロインタラクションを統合しました（[RobovoxLookAndFeel.h](../src/plugin/RobovoxLookAndFeel.h), [PluginEditor.cpp](../src/plugin/PluginEditor.cpp)）。

- **4スキン切替（`[SKIN]` ボタン）**: `0: KLING-KLANG PRECISION SILVER` / `1: OBSIDIAN INSTRUMENT AMBER` / `2: TITANIUM LAB SATIN` / `3: FORGED CARBON CYBER`（全スキンで WCAG AAA/AA コントラスト基準を自動テスト検証済み）。
- **感覚的3階層ラベル**: `FORMANT` → `VOICE SIZE`（`LRG` / `MINI`）、`RESONANCE` → `EDGE`（`SOFT` / `BITE`）、`DATA RATE` → `STEP RATE`（`S&H` / `SMTH`）、`CONSONANT` → `CLARITY`（`DARK` / `AIR`）。
- **ライブガイド機構**: ノブ操作時に動作原理と極性を可視化する `Touch-to-Explain`、暗黙モーフ境界の Cliff-Aware 磁気デテント、ファクトリー基準位置を示す Ghost Needle、`[A/B]` 比較と `ΔN` 差分ピル、`MANUAL` 無入力時の `MIDI KEY WAIT` レスキューガイド、および `CandidateTree` 4候補オーバーレイ。

![Skin 0: Kling-Klang Precision Silver（ツマミ調整状態）](./images/audition/01_skin_light_tweaked.png)

---

![Skin 1: Obsidian Instrument Amber](./images/audition/02_skin_dark_signature.png)

---

![Skin 2: Titanium Lab Satin](./images/audition/05_skin_titanium_lab.png)

---

![Skin 3: Forged Carbon Cyber](./images/audition/06_skin_forged_carbon.png)

---

![Touch-to-Explain（VOICE SIZE 操作ガイド表示）](./images/audition/03_touch_to_explain_voice_size.png)

---

![MIDI KEY WAIT レスキューガイド](./images/audition/04_midi_wait_guide.png)

---

![CandidateTree 4候補オーバーレイ（.rvxprofile.json インポート後）](./images/audition/07_candidate_tree_overlay.png)

---

## 3. v1.2.0 実装内容（Track 1 & Track 2）

### Track 1: 楽曲解析 → `.rvxprofile.json` ユーザープリセット基盤 & `CandidateTree`
- **スキーマ定義**: [rvxprofile_v1.schema.json](../presets/schema/rvxprofile_v1.schema.json)（`CLOSEST` / `BALANCED` / `HARDWARE-PURE` / `CREATIVE` の最大4バリアント構成）。
- **汎用スケール量子化器**: [ScaleQuantizer.h](../src/dsp/core/ScaleQuantizer.h) により、12音ルート（`C..B`）× 6モード（`AutoLegacy`, `Chromatic`, `Major`, `NaturalMinor`, `MinorPentatonic`, `FixedMonotone`）をデータ駆動化。
- **ユーザープリセット管理**: [UserPresetManager.h](../src/plugin/UserPresetManager.h) / [UserPresetManager.cpp](../src/plugin/UserPresetManager.cpp) がメッセージスレッド上で `~/Library/Audio/Presets/ROBOVOX-64/User/`（環境変数 `ROBOVOX_USER_PRESETS_DIR` で上書き可能）を管理。プラグインウィンドウへの `.rvxprofile.json` ドラッグ＆ドロップで即座にインポートし、`CandidateTree` で4候補をワンクリック比較・微調整・保存可能。
- **オフライン解析 CLI**: [analyze_to_profile.py](../scripts/analyze_to_profile.py) が入力 WAV の F0・音階ヒストグラム・スペクトル重心・高域歯擦音比率を解析して 4 バリアント `.rvxprofile.json` を自動生成。

### Track 2: External Sidechain / Live Zero-Latency / ヴィンテージ回路精度強化
- **External Sidechain バス対応**: [PluginProcessor.cpp](../src/plugin/PluginProcessor.cpp) にステレオ `"Sidechain"` 入力バスを追加し、外部シンセやギターを 16 バンドフィルターバンクのキャリアへ直結可能に。なお、AU（AudioUnit）ホスト特有の「未接続 Sidechain バスを 4ch 入力＋無音で有効化する挙動」に対処するため、`sidechainHoldSamples_`（0.5秒ホールド付き信号検出）を実装し、未接続時は内部キャリアへシームレスにフォールバックするよう修正しました。
- **Live Zero-Latency モード**: [RobovoxEngine.h](../src/dsp/RobovoxEngine.h) の `setLowLatencyMode(true)` で YIN 先読み遅延線と MIDI 遅延キューをバイパスし、`getLatencySamples() == 0` を実現。
- **ヴィンテージ回路図オプション（`HardwareCircuitOptions`）**: `Sennheiser VSM-201 (B112)` ポーズ検出ゲート、`Heil Talk Box (Project 195)` 保護 HPF（260 / 400 Hz）、`KORG PS-3100 (KLM-62 HTV P873DX3)` 非対称オプトカプラ応答を既存16プリセット非干渉のオプションとして実装。

---

## 4. v1.2.0 検証結果・配布パッケージ・Git コミット記録

| 検証項目 | コマンド / 対象 | 実測結果 |
| :--- | :--- | :--- |
| **DSP コア CTest** | `ctest --test-dir build --output-on-failure` | **18 / 18 PASSED**（4.64s, 警告ゼロ） |
| **プラグインスイート CTest** | `ctest --test-dir build-plugin --output-on-failure` | **20 / 20 PASSED**（11.30s, 警告ゼロ） |
| **E2E 検証 (`test_e2e_hello.py`)** | `./tests/run_e2e.sh --skip-build` | **68 passed, 1 skipped**（AU vs VST3 パリティ含む全件合格、`test_user_midi_sanity` のみ `--midi` 未指定スキップ） |
| **スペクトル & SHA256 検証** | `.venv/bin/python -m pytest tests/test_wav_analysis.py -v` | **10 passed**（既存16ファクトリープリセット WAV 全件 SHA256 完全一致） |
| **ローカル絶対パス検査** | `rg -n "/Users/" src/ tests/ scripts/ cmake/ presets/ docs/` | **0 件（完全排除）** |
| **配布パッケージ生成** | `./scripts/package.sh` | `dist/ROBOVOX-64-v1.2.0-macOS.zip` (`83a3d01f418128d682e3b0998d652ec352d4a6cf78899406d5042ebf8bc33cd5`) / `.dmg` (`aab8ba20a35ae433d66aa3c5981ac27aa0ce0e36f06ad10242fe6355abf6e42f`) |
| **ローカル Git コミット** | `feat/v110-reference-robot-voice-twin` | **`774589f`**（22 files changed, +4415 / -440 lines） |

---

## 5. v2.0.0 Track 3 実装成果（Carrier-Optional 4層アーキテクチャ）

`v1.2.0` 完了に続き、[V2_FRAMEWORK_ARCHITECTURE.md](../docs/V2_FRAMEWORK_ARCHITECTURE.md) に基づく **Carrier-Optional（音源非前提）4層アーキテクチャ** を純粋 C++20 ヘッダーオンリーで実装しました。これにより「シンセキャリア音源を持つボコーダー／トークボックス系統」と「入力音声を直接変形する Carrier-less 系統」を対等かつ低負荷に統合しています。

```mermaid
flowchart LR
    In["Audio Input + MIDI"] --> L1["Layer 1: VoiceAnalysisBus (遅延補償 / YIN / ScaleQuantizer)"]
    L1 -->|"VoiceAnalysisFrame"| L2["Layer 2: VoiceEngineRouter (std::variant + 10ms XFade)"]

    subgraph L3["Layer 3: Pluggable Voice Engines (選択中1基のみ稼働)"]
        Leg["LegacyVintageEngine (v1.2.0 7キャリア Bit-Exact互換)"]
        Euro["EuroVocalistEngine (Carrier-less 4ボイス TD-PSOLA)"]
        Glitch["SamplingGlitchEngine (Carrier-less マイクロループ / Euclidスタッター)"]
        Droid["MetallicDroidEngine (Carrier-less リング変調 / コム共振)"]
    end

    L2 --> L3
    L3 --> L4["Layer 4: PostCharacterChain (Consonant Bleed / 12-bit DAC / BBD Chorus)"]
    L4 --> Out["Stereo Output"]
```

### 新規モジュールと責務
- **Layer 1 & Layer 2 & Layer 4**:
  - [VoiceAnalysisBus.h](../src/dsp/core/VoiceAnalysisBus.h): 遅延補償・YIN F0・3タップメジアン・子音/発音オンセット・MIDI 遅延キューを統合。
  - [VoiceEngineRouter.h](../src/dsp/core/VoiceEngineRouter.h): ゼロヒープ `std::variant` 静的ディスパッチと **10 ms コサインクロスフェード**。定常時はアクティブな 1 エンジンのみを実行し、非選択エンジンの CPU 消費を **0%** に削減。
  - [PostCharacterChain.h](../src/dsp/core/PostCharacterChain.h): 共通の Consonant Bleed・12-bit DAC クラッシャー・BBD コーラス・ソフトクリップ段。
- **Layer 3 独立エンジン群**（すべて `CarrierSynth.h` 非依存・固定サイズ配列・ゼロヒープ）:
  - [LegacyVintageEngine.h](../src/dsp/engines/LegacyVintageEngine.h): 既存 16 ファクトリープリセットの **Float32 SHA256 ビット完全一致** を構造的に保証。
  - [EuroVocalistEngine.h](../src/dsp/engines/EuroVocalistEngine.h): 裏の 16 バンドボコーダーを稼働させずに TD-PSOLA 4 ボイスハーモニーを実行。
  - [SamplingGlitchEngine.h](../src/dsp/engines/SamplingGlitchEngine.h): 16,384 サンプル固定リングバッファ、`CC#64` フリーズ、8 ステップユークリッドスタッター、`VOICE SIZE` 連動デュアルグレインピッチロック、共振フォルマントフィルターを実装。
  - [MetallicDroidEngine.h](../src/dsp/engines/MetallicDroidEngine.h): ダイオード型リング変調、線形補間付き導波管コム共振器（BIBO 安定）、`STEP RATE` 連動 S&H ピッチチャッター、無線インターコム帯域フィルターを実装。
- **プラグイン・CLI・ショーケースプロファイル統合**:
  - [rvxprofile_v1.schema.json](../presets/schema/rvxprofile_v1.schema.json), [UserPresetManager.cpp](../src/plugin/UserPresetManager.cpp), [PluginProcessor.cpp](../src/plugin/PluginProcessor.cpp), [PluginEditor.cpp](../src/plugin/PluginEditor.cpp), [main_cli.cpp](../src/cli/main_cli.cpp) (`--engine` オプション), および [analyze_to_profile.py](../scripts/analyze_to_profile.py) を統合。
  - ショーケース用 `.rvxprofile.json`: [17_sampling_glitch_shred.rvxprofile.json](../presets/profiles/17_sampling_glitch_shred.rvxprofile.json) / [18_metallic_droid_ring.rvxprofile.json](../presets/profiles/18_metallic_droid_ring.rvxprofile.json)。

### v2.0.0 最終検証・パッケージ・Git コミット記録

| 検証項目 | コマンド / 対象 | 実測結果 |
| :--- | :--- | :--- |
| **DSP コア CTest** | `ctest --test-dir build --output-on-failure` | **19 / 19 PASSED**（4.96s, `dsp_v2_router_and_engines` 含む） |
| **プラグインスイート CTest** | `ctest --test-dir build-plugin --output-on-failure` | **21 / 21 PASSED**（9.94s, `SamplingGlitch`/`MetallicDroid` プロファイル統合含む） |
| **Float32 16/16 Bit-Exact 検証** | `robovox_cli --bits 32` vs `v1.2.0` ベースライン | **16 / 16 SHA256 完全一致** |
| **E2E 検証 (`test_e2e_hello.py`)** | `./tests/run_e2e.sh --skip-build` | **68 passed, 1 skipped**（6.01s） |
| **スペクトル & SHA256 検証** | `.venv/bin/python -m pytest tests/test_wav_analysis.py -v` | **10 passed**（1.84s） |
| **ローカル絶対パス検査** | `rg -n "/Users/" src/ tests/ scripts/ cmake/ presets/ docs/` | **0 件（完全排除）** |
| **配布パッケージ生成** | `./scripts/package.sh` | `dist/ROBOVOX-64-v2.0.0-macOS.zip` (`1bf952e513f6071936d36eabef96e7f92461cbe878071a84ae46e3b63c8a745a`) / `.dmg` (`5d67ee4472754fc91ed7087467a547a69e606b9c976e6362591da8c67ccdbd7e`) |
| **ローカル Git コミット** | `feat/v110-reference-robot-voice-twin` | **`02cebf4`**（24 files changed, +2403 / -689 lines） |
