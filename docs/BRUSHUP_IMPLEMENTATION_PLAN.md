# ROBOVOX-64 ブラッシュアップ実装計画（Implementation Plan）

## Goal Description（目的と背景）

[vst_effector_architecture_and_schematics_report.md](./VST_AND_HARDWARE_SCHEMATICS_RESEARCH.md) での調査により、既存VST市場には **「参照楽曲や録音サンプルを解析し、編集可能なマルチエンジン・ロボットボイスプリセットとして即座に再現・微調整できるプラグイン」が存在しない** ことが確認されました。また、ベンチマーク対象（`Synplant 2 Genopatch` / `Nectar 4 Audiolens` / `VocalSynth 2` / `Waves OVox` / `ORANGE VOCODER IV`）の優れたUX・DSP設計と、ヴィンテージハードウェア回路図（`Sennheiser VSM-201` / `Roland SVC-350 & VP-330` / `Korg VC-10 & PS-3100 KLM-62` / `Heil Talk Box` / `Votrax SC-01` / `TI TMS5100`）の物理的回路知見が揃いました。

本計画では、現行の `v1.1.0`（Pure C++20 7エンジン・16ファクトリープリセット・4スキン統合UI）の安定性を維持したまま、これらの調査知見を ROBOVOX-64 へ段階的に反映する **4トラックのブラッシュアップ計画** を策定します。

### 絶対遵守ガードレール（Invariants）
- **既存16ファクトリープリセットの Bit-Exact 不変性**: インデックス `0..15`（`01: STUDIO DEFAULT` 〜 `16: BLUE DA BA DEE`）は **SHA256 完全一致** を維持します。
- **純粋 C++20 リアルタイム安全性**: `src/dsp/` 内に JUCE / Python / AI 推論 / ヒープ確保 / ロックを持ち込みません。
- **DAW セッション後方互換性**: 既存 APVTS パラメータ ID（`mode`, `character`, `robot`, `resonance`, `datarate`, `formant`, `consonant`, `crush`, `chorus`, `mix`, `output`, `carrier`）および 4 スキン UI の操作性を維持します。

---

## User Review Required（承認が必要な設計判断）

> [!IMPORTANT]
> 実装着手前に、以下の **3点の設計方針** についてご確認・ご承認をお願いします。
>
> 1. **実装順序（推奨: Track 1 優先）**:
>    - ユーザー体験の最大の差別化点である **Track 1（楽曲解析 → `.rvxprofile.json` ユーザープリセットバンク & `CandidateTree` UX & `ScaleQuantizer` 分離）** を最優先で実装し、続けて **Track 2（Sidechain / Zero-Latency / ハードウェア回路深化）**、最後に **Track 3（v2.0 Carrier-Optional 4層移行）** へ進む構成を推奨します。
> 2. **楽曲解析（Mode 1）の実行境界**:
>    - **Option A（推奨・ハイブリッド）**: VST3/AU プラグイン本体は純粋 C++20（AI/Python 非依存）のまま保ち、`.rvxprofile.json` のドラッグ＆ドロップ読込と外部解析ワーカー（`scripts/analyze_to_profile.py`）起動ブリッジ（Standalone / DAW 連携）を提供する。
>    - **Option B（`Nectar 4 Audiolens` 型・完全分離）**: 解析は完全に別アプリ／CLI 側で実行し、プラグインは保存フォルダ監視と手動インポートのみを担当する。
> 3. **リリースマイルストーン分割**:
>    - **v1.2.0**: Track 1（`.rvxprofile.json` ＋ `CandidateTree` ＋ `ScaleQuantizer`）＋ Track 2（Sidechain ＋ Live Zero-Latency ＋ 回路精度向上）
>    - **v2.0.0**: Track 3（`VoiceAnalysisBus` ＋ `VoiceEngineRouter` ＋ `SamplingGlitchEngine` / `MetallicDroidEngine`）

---

## Open Questions（確認事項）

> [!NOTE]
> 以下の細かい仕様について、ご希望があればお知らせください（未指定の場合は括弧内の推奨案で進めます）。
> 1. **ユーザープリセット（`.rvxprofile.json`）の保存先**: macOS 標準の `~/Library/Audio/Presets/ROBOVOX-64/User/` とプロジェクト内 `presets/user/` のどちらをプライマリにしますか？（推奨: macOS 標準フォルダをプライマリとし、ポータブル/テスト用に環境変数・引数で上書き可能にする）
> 2. **候補ツリー（`CandidateTree`）の生成バリアント数**: `Synplant 2 Genopatch` を参考にした候補提示は、**3バリアント**（`Closest` / `Balanced` / `Creative`）と **4バリアント**（`+ Hardware-Pure`）のどちらが好みですか？（推奨: 4バリアント）
> 3. **v1.2.0 のスコープ**: `.rvxprofile.json` と同時に **External Sidechain** および **Live Zero-Latency（`Manual` モード時の 0 サンプル遅延切替）** も v1.2.0 に含めてよいですか？（推奨: 含める）

---

## 調査知見 → ROBOVOX-64 反映マッピング（全体アーキテクチャ図）

```mermaid
flowchart LR
    Ref["参照楽曲 / 音声ファイル"] --> M1

    subgraph M1["Mode 1: オフライン解析ワーカー (Audiolens + Genopatch 思想)"]
        Sep["ボーカル分離 & 区間抽出"] --> Seven["7軸音響解剖 & エンジン選定理由"]
        Seven --> Gen["4候補パラメータ生成 (Closest / Balanced / Hardware-Pure / Creative)"]
        Gen --> OutJson[".rvxprofile.json 発行"]
    end

    OutJson -->|"Drag & Drop / User Bank"| M2

    subgraph M2["Mode 2: ROBOVOX-64 VST3 / AU / Standalone (Pure C++20)"]
        Bank["UserPresetManager (Factory 16 + User N)"] --> UI["CandidateTree UI (4候補試聴 + 感覚ノブ微調整)"]
        UI --> Bus["VoiceAnalysisBus (Zero-Latency切替 / ScaleQuantizer)"]
        SC["External Sidechain Bus"] --> Router
        Bus --> Router["VoiceEngineRouter (v2.0 std::variant)"]
        Router --> Post["Post Chain (Bleed / Crush / MN3009 BBD)"]
    end
```

| 調査ソース（VST / ハードウェア） | 抽出した核心的知見 | ROBOVOX-64 への具体的反映箇所 |
| :--- | :--- | :--- |
| **Synplant 2 (`Genopatch`)** | 100%ローカル解析＋「忠実〜抽象」の候補ツリー試聴＋編集可能なパラメータ展開 | **Track 1**: `CandidateTree` オーバーレイで4候補を即時A/B試聴し、既存9ノブで微調整・保存 |
| **Nectar 4 (`Audiolens`)** | 参照曲からのボーカル分離＋音響プロファイル受け渡しによる2段階構成 | **Track 1**: `scripts/analyze_to_profile.py` → `.rvxprofile.json` 契約（プラグインはAI非依存） |
| **ORANGE VOCODER IV** | `FREEZER -> PITCH-Q`（フリーズ音色のメロディ演奏）＋ `ENFORCE` ゼロレイテンシ＋多アルゴリズム | **Track 2 / 3**: `CC#64` フリーズ後のMIDI音階演奏強化、Live 0-Latency モード、Carrier-less 拡張 |
| **VocalSynth 2 / Waves OVox** | 外部 Sidechain キャリア入力、0サンプル遅延、リズミック `Shred` / `Ring Mod`、スケールマッピング | **Track 1 / 2 / 3**: External Sidechain バス追加、`ScaleQuantizer` 汎用化、`SamplingGlitch` / `MetallicDroid` |
| **VSM-201 / SVC-350 / KLM-62 / Heil** | ポーズ検出ゲート(`B112`)、オプトカプラ非対称応答(`HTV P873DX3`)、260/400Hz HPF保護(`C1`) | **Track 2**: 新規プリセット用のハードウェア忠実回路パラメータ追加（既存16種は非変更） |

---

## Proposed Changes（コンポーネント別・段階的改修計画）

### Track 1: 楽曲解析 → `.rvxprofile.json` ユーザープリセット基盤 & 候補ツリーUX（`v1.2.0` 中核）

#### [NEW] [rvxprofile_v1.schema.json](../presets/schema/rvxprofile_v1.schema.json)
Mode 1（解析側）と Mode 2（C++20 プラグイン側）の境界契約となる軽量プロファイル仕様を定義します。

```json
{
  "schema_version": 1,
  "id": "user_daft_like_01",
  "name": "USER: CUSTOM ANALYZED",
  "shortName": "USR ANALYZED",
  "source_ref": { "title": "custom_sample.wav", "duration_sec": 12.4 },
  "selected_variant": 0,
  "variants": [
    {
      "label": "CLOSEST",
      "engine_id": "MoogTalk",
      "scale_id": "DMinorPentatonic",
      "root_pc": 2,
      "loudness_trim_db": -1.2,
      "params": {
        "mode": 0, "character": 0, "carrier": 3,
        "robot": 0.88, "resonance": 12.4, "datarate": 110.0,
        "formant": 0.6, "consonant": 0.42, "crush": 0.28,
        "chorus": 0.16, "mix": 1.0, "output": 0.0
      },
      "rationale": {
        "summary": "1.6m tube formant + sawtooth comb (hi_comb=14.2 dB)",
        "gap_flags": []
      }
    }
  ]
}
```

#### [NEW] [ScaleQuantizer.h](../src/dsp/core/ScaleQuantizer.h)
#### [MODIFY] [RobovoxEngine.h](../src/dsp/RobovoxEngine.h)
現在 `RobovoxEngine.h` に直書きされている 4 曲固定スケール関数（`snapAMajorDiscovery`, `snapDMinorFunk`, `snapRydeenKey`, `snapGMinorEuro`）を汎用 `ScaleQuantizer` へ抽出し、12音ルート（`rootPc: 0..11`）× スケール種別（`Chromatic`, `Major`, `NaturalMinor`, `MinorPentatonic`, `FixedMonotone`）を `.rvxprofile.json` から指定可能にします。既存16プリセットは従来のスケール定数に1対1でマッピングし、Bit-Exact を維持します。

#### [NEW] [UserPresetManager.h](../src/plugin/UserPresetManager.h)
#### [NEW] [UserPresetManager.cpp](../src/plugin/UserPresetManager.cpp)
JUCE の `juce::JSON` を用い、メッセージスレッド上でのみ `.rvxprofile.json` の読込・保存・削除・リスト化を行います（オーディオ処理スレッドでは一切I/O・メモリ確保を行いません）。

#### [MODIFY] [PluginProcessor.h](../src/plugin/PluginProcessor.h)
#### [MODIFY] [PluginProcessor.cpp](../src/plugin/PluginProcessor.cpp)
- `getNumPrograms()` を `kNumPresets + userPresets_.count()` に拡張（インデックス `0..15` は不変、`16..` がユーザープリセット）。
- ユーザープリセット選択時は APVTS パラメータ更新に加え、`scale_id` / `root_pc` / `loudness_trim_db` をロックフリー（`std::atomic`）で `RobovoxEngine` へ反映します。
- `getStateInformation()` / `setStateInformation()` にアクティブな `.rvxprofile.json` ID と選択バリアント番号を保存します。

#### [MODIFY] [PluginEditor.h](../src/plugin/PluginEditor.h)
#### [MODIFY] [PluginEditor.cpp](../src/plugin/PluginEditor.cpp)
- `RobovoxAudioProcessorEditor` に `juce::FileDragAndDropTarget` を実装し、`.rvxprofile.json`（または参照音声ファイル）のドロップを受付可能にします。
- ヘッダーの `[A/B]` / `[SKIN]` 並びにコンパクトな `[USER]` / `[SAVE]` マイクロボタンを追加（既存4スキンのラック美学を崩さない統一スタイル）。
- `TelemetryDisplay::Overlay::CandidateTree` を新設し、解析由来の最大4バリアント（`CLOSEST` / `BALANCED` / `HARDWARE` / `CREATIVE`）をワンクリックで切り替え試聴＋選定理由バッジ表示ができる UX を追加します。

#### [NEW] [analyze_to_profile.py](../scripts/analyze_to_profile.py)
既存の Mode 1 分離・7軸音響解剖パイプライン（`build/poc_extraction/`）を統合し、任意の楽曲・音声ファイルから上記 `rvxprofile_v1.schema.json` 準拠の4候補プロファイルを1コマンドで生成するスクリプトを整備します。

---

### Track 2: ハードウェア回路図知見 & 商用トップVST機能（Sidechain / Zero-Latency / Freeze）の統合

#### [MODIFY] [PluginProcessor.h](../src/plugin/PluginProcessor.h)
#### [MODIFY] [PluginProcessor.cpp](../src/plugin/PluginProcessor.cpp)
- **External Sidechain バス対応**: `BusesProperties().withInput("Sidechain", juce::AudioChannelSet::stereo(), true)` を追加（`isBusesLayoutSupported` で Sidechain 無効レイアウトも許可し互換性維持）。外部シンセやギターを ROBOVOX-64 の16バンド分析／合成フィルターバンクのキャリアとして直結可能にします（`VocalSynth 2` / `ORANGE VOCODER IV` 同等機能）。

#### [MODIFY] [RobovoxEngine.h](../src/dsp/RobovoxEngine.h)
- **Live Zero-Latency モード（`Waves OVox` / `ORANGE VOCODER IV` 対抗）**: `Manual`（MIDI演奏）モードまたはユーザー指定時、YIN 先読み遅延 `latency_` をバイパスして **`getLatencySamples() == 0`** のライブ演奏パスを提供。
- **Freeze → Melodic Play 強化**: `CC#64`（Sustain/Freeze）でフォルマント包絡をホールドした状態のまま、MIDI ノート／`ScaleQuantizer` で音階演奏できる `FREEZER -> PITCH-Q` 挙動を明確化。
- **ハードウェア回路図準拠の精密化（新規プリセット／プロファイル専用フラグ経由）**:
  - `Sennheiser VSM-201 (B112)` 由来のポーズ検出スレッショルド・ゲート。
  - `Heil Talk Box (Project 195)` 由来のコンプレッションドライバ保護 HPF（260 Hz / 400 Hz ロールオフ特性）。
  - `Korg PS-3100 (KLM-62 HTV P873DX3)` のバクトロール非対称アタック／リリース応答の強化。
  - ※これらはすべて明示的オプションフラグで分離し、既存16プリセットのパスには一切影響を与えません。

---

### Track 3: Carrier-Optional v2.0 4層アーキテクチャ移行（`V2_FRAMEWORK_ARCHITECTURE.md` 連動）

#### [NEW] [VoiceAnalysisBus.h](../src/dsp/core/VoiceAnalysisBus.h)
#### [NEW] [VoiceEngineRouter.h](../src/dsp/core/VoiceEngineRouter.h)
`std::variant` によるゼロヒープ静的ポリモーフィズムと **10 ms クリックレス・クロスフェード** を実装し、現在選択中の1エンジンのみを実行することでアイドル時の CPU 負荷を排除します。

#### [NEW] [LegacyVintageEngine.h](../src/dsp/engines/LegacyVintageEngine.h)
現行 `v1.1.0` のモノリシック処理（16プリセット）をそのままカプセル化し、SHA256 ビット完全一致を構造的に保証します。

#### [NEW] [EuroVocalistEngine.h](../src/dsp/engines/EuroVocalistEngine.h)
#### [NEW] [SamplingGlitchEngine.h](../src/dsp/engines/SamplingGlitchEngine.h)
#### [NEW] [MetallicDroidEngine.h](../src/dsp/engines/MetallicDroidEngine.h)
- `EuroVocalistEngine`: 既存の `EuroVocalist` を Carrier-less 独立エンジンへ切り出し（裏のボコーダー停止）。
- `SamplingGlitchEngine`: 音源を持たないマイクロループ／フリーズ／ユークリッド・スタッター（`VocalSynth 2 Shred` 相当の Carrier-less 実装）。
- `MetallicDroidEngine`: リング変調／コム共振／無線帯域フィルター（`Robojaw` / `VocalSynth 2 Ring Mod` 相当）。

---

### Track 4: ビルド・テスト・ドキュメント同期

#### [MODIFY] [CMakeLists.txt](../CMakeLists.txt)
#### [MODIFY] [Plugin.cmake](../cmake/Plugin.cmake)
新規追加ソース（`UserPresetManager.cpp`, `src/dsp/core/*`, `src/dsp/engines/*`）と新規単体テストを `-Wall -Wextra -Wpedantic -Wshadow -Wconversion` 警告ゼロで登録します。

#### [MODIFY] [test_dsp_core.cpp](../tests/test_dsp_core.cpp)
#### [MODIFY] [test_plugin.cpp](../tests/test_plugin.cpp)
- `ScaleQuantizer` 全12ルート×スケール精度テスト
- `UserPresetManager` の `.rvxprofile.json` 読込・保存・`PluginProcessor` 状態復元テスト
- `CandidateTree` オーバーレイ描画・バリアント切替テスト
- External Sidechain バスレイアウト & 音声疎通テスト
- Live Zero-Latency (`getLatencySamples() == 0`) テスト
- `VoiceEngineRouter` 10 ms クロスフェード無音クリック検証

---

## Verification Plan（検証計画）

### Automated Tests
1. **DSP コア & CLI ビルド + CTest**:
   ```bash
   cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DROBOVOX_BUILD_PLUGIN=OFF
   cmake --build build
   ctest --test-dir build --output-on-failure
   ```
2. **プラグインスイートビルド + CTest（警告ゼロ & 全スイート合格）**:
   ```bash
   cmake -S . -B build-plugin -G Ninja -DCMAKE_BUILD_TYPE=Release -DROBOVOX_BUILD_PLUGIN=ON
   cmake --build build-plugin
   ctest --test-dir build-plugin --output-on-failure
   ```
3. **既存16ファクトリープリセット WAV SHA256 完全一致回帰検証**:
   - `GEMINI.md` セクション 4.4 の全16プリセット SHA256 チェックを実行し、**16/16 完全一致** を確認します。
4. **E2E & スペクトル解析検証**:
   ```bash
   ./tests/run_e2e.sh --skip-build
   .venv/bin/python -m pytest tests/test_wav_analysis.py -v
   ```
5. **ローカル絶対パス混入ゼロ検証**:
   - `rg -n "/Users/" src/ tests/ scripts/ cmake/` が 0 件であることを確認します。

### Manual Verification
1. **楽曲解析 → プリセット生成 → 微調整フロー**:
   - `scripts/analyze_to_profile.py` で任意の参照音声を解析して `.rvxprofile.json` を出力し、ROBOVOX-64 Standalone / VST3 ウィンドウへドラッグ＆ドロップ。
   - `CandidateTree` で 4 候補を即時聴き比べし、9ノブで微調整後にユーザープリセットとして保存 → DAW プロジェクト保存／再読込で同一設定が復元されることを実機確認。
2. **Sidechain & Live Zero-Latency**:
   - DAW 上でメイン入力にボーカル、Sidechain に外部シンセをルーティングしてボコーディング動作を確認。
   - `Manual`（Live Zero-Latency）有効時に MIDI キーボード演奏のレイテンシ違和感が解消されることを耳で確認。
3. **4スキン UI スナップショット検証**:
   - `UiSnapshotMain` で 4 スキンすべての `CandidateTree` オーバーレイ表示を 2x Retina PNG 出力し、コントラストとレイアウト崩れがないことを目視確認。
