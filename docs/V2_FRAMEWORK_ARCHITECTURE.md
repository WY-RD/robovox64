# ROBOVOX-64 v2.0 フレームワーク設計書（Carrier-Optional Architecture）

- **文書ステータス**: **Production Locked `v2.0.0`**（`src/dsp/core/` および `src/dsp/engines/` へ実装・全 CTest/SHA256 検証完了）
- **上位文書**: [CONCEPT_DEFINITION.md](./CONCEPT_DEFINITION.md) / [MASTER_SPECIFICATION.md](./MASTER_SPECIFICATION.md)
- **対となる調査側設計書**: [TWO_MODE_RESEARCH_ARCHITECTURE.md](./TWO_MODE_RESEARCH_ARCHITECTURE.md)（Mode 1: 徹底調査モード ＆ 2モード境界契約）
- **対象バージョン**: **`v2.0.0`（Mode 2: Instant Reproduction Mode — 確定実装）**
- **最終更新**: 2026-12-10

---

## 1. 設計の結論（Executive Summary）

ROBOVOX-64 v2.0 の DSP フレームワークは、**「シンセ音源（Carrier）を必須前提としない（Carrier-Optional）4 層アーキテクチャ」** へ再設計する。

- **主語の転換**: `CarrierModel`（どの音源を鳴らすか）から **`VoiceEngine`（入力の声をどうロボット声へ変換するか）** へ抽象化レベルを引き上げる。
- **2 系統の対等統合**:
  1. **Direct / Carrier-less 系統**（音源なし：サンプリング、グラニュラー、スタッター、TD-PSOLA、コム共振、リング変調など）
  2. **Carrier-Driven 系統**（内部音源あり：ボコーダー、トークボックス物理導波管、LPC スピーチチップなど）
- **シンセ音源のライブラリ化**: 3xOsc / Minimoog / DX100 FM などの音源はフレームワークの必須ステージから外し、Carrier-Driven 系統だけが内部で呼び出す **任意ライブラリ（`SynthToolbox`）** として分離する。
- **完全後方互換（Strangler 移行）**: 既存 16 ファクトリープリセットの **SHA256 ビット完全一致** と、`RobovoxAudioProcessor`（APVTS / DAW セッションリコール）の公開 API 互換を 100% 維持したまま段階的に移行する。

---

## 2. 現行構造（v1.1.0）の課題と新構造の対比

| 観点 | 現行 `v1.1.0`（モノリシック・モーフ構造） | 新 `v2.0`（Carrier-Optional 4 層構造） |
| :--- | :--- | :--- |
| **中心概念** | `CarrierModel`（音源モデル前提） | `VoiceEngineId`（変換エンジン主導・音源は任意） |
| **エンジン追加コスト** | `RobovoxEngine` / `CarrierSynth` / `VintageVocoder` / `Effects` の 4〜5 ファイルを同時改修 | `src/dsp/engines/` に 1 クラス追加し、ルーターとプリセットへ登録するだけ |
| **CPU 効率** | `EuroVocalist` 使用中も裏で `CarrierSynth` と 16 バンド SVF が常時稼働 | **選択中のエンジン 1 基のみ稼働**（切替時のみ 10 ms クロスフェード） |
| **信号経路の自由度** | `Carrier -> Vocoder -> Bleed -> Crush -> Chorus` の固定 1 本道 | エンジン内部のトポロジーは完全自由（サンプリング・物理モデル・直列/並列） |
| **スケール処理** | `RobovoxEngine::updateAutoTarget()` に `if/else` 直書き | 独立モジュール `ScaleQuantizer` へ分離し、プリセットからデータ指定 |
| **プリセット定義** | ノブ値の組み合わせによる暗黙モーフィングが混在 | エンジン ID・固有設定・マクロ値を明示する **自己記述型 `PresetRecipe`** |

---

## 3. 4 層アーキテクチャ全体像

```mermaid
flowchart LR
    In["Audio Input + MIDI"] --> L1

    subgraph L1["Layer 1: Shared Analysis Bus"]
        Delay["Delay Alignment (L samples)"]
        Pitch["YIN F0 / Voicing / ScaleQuantizer"]
        Fric["Fricative & Onset Detector"]
        Midi["Delayed MIDI State (Poly Notes / Bend / Mod)"]
    end

    L1 -->|"VoiceAnalysisFrame"| L2["Layer 2: VoiceEngineRouter (std::variant + 10ms XFade)"]

    subgraph L3["Layer 3: Pluggable Voice Engines (Active Only)"]
        subgraph Direct["Direct / Carrier-less"]
            E_Voc["EuroVocalist (TD-PSOLA)"]
            E_Samp["SamplingGlitch (Granular / Stutter)"]
            E_Ring["MetallicDroid (RingMod / Comb / Radio)"]
        end
        subgraph Driven["Carrier-Driven"]
            E_Voco["ClassicVocoder (16-Band SVF)"]
            E_Tb["TalkboxPhysical (1.6m Waveguide)"]
            E_Lpc["SpeechLsi / Talker (LPC-10 / LPC-24)"]
            E_Korg["KorgFormant (PS-3100 Vactrol)"]
        end
        E_Leg["LegacyVintageEngine (v1.1.0 Bit-Exact Compat)"]
        Toolbox["Optional: SynthToolbox (3xOsc / Moog / DX100 FM)"]
        Toolbox -. "必要なエンジンだけが使用" .-> Driven
    end

    L2 --> Direct
    L2 --> Driven
    L2 --> E_Leg

    Direct --> L4
    Driven --> L4
    E_Leg --> L4

    subgraph L4["Layer 4: Shared Post-Character Chain"]
        Post["Consonant Bleed -> DAC Crush -> BBD Chorus -> Auto-Gain Trim -> SoftClip"]
    end

    L4 --> Out["Stereo Output"]
```

---

## 4. 各層の詳細設計と C++20 インターフェース

### 4.1 リアルタイム安全性の絶対制約
- Pure C++20 Header-Only（JUCE / OS API 非依存）。
- `process()` 内の動的メモリ確保（`new` / `std::vector` 拡張）、ミューテックス、仮想関数テーブルの過度な間接参照を禁止。
- エンジンディスパッチには **`std::variant` による静的ポリモーフィズム** を採用し、全エンジンを固定サイズメモリ上に配置しつつ、選択中エンジンだけ `tick()` する。

### 4.2 Layer 1: `VoiceAnalysisFrame`（共通解析バス出力）
どの方式（音源あり／音源なし）でも再利用できる入力音声の特徴量を 1 構造体に集約する。

```cpp
namespace robovox::v2 {

struct VoiceAnalysisFrame {
    float drySample = 0.0f;       // Latency-aligned input audio (xd)
    float rawSample = 0.0f;       // Unaligned live input (for lookahead / LPC)
    float f0Hz = 0.0f;            // YIN fundamental frequency
    float pitchMidi = 48.0f;      // Median-filtered MIDI pitch
    float quantizedMidi = 48.0f;  // Scale-snapped target pitch (ScaleQuantizer)
    bool  voiced = false;         // Voiced/unvoiced flag
    float fricative = 0.0f;       // Aligned fricative score (0..1)
    float envelope = 0.0f;        // Syllable amplitude envelope
    bool  syllableOnset = false;  // Rising edge of new syllable
};

}  // namespace robovox::v2
```

### 4.3 Layer 2 & 3: 独立 `VoiceEngine` コンセプトと `VoiceEngineRouter`
すべてのエンジンは以下の最小インターフェース（C++20 `concept`）を満たす自己完結クラスとする。

```cpp
struct EngineOutput {
    float left = 0.0f;
    float right = 0.0f;
    bool  isStereo = false;      // false なら mono (left を PostChain へ渡す)
    float bleedScale = 1.0f;     // PostChain の子音ブレンド推奨倍率
    bool  bypassPostCrush = false;
};

// Every engine implements:
// - void prepare(float sampleRate, int latencySamples) noexcept;
// - void reset() noexcept;
// - void setMacros(const VoiceMacroParams& macros, const EngineConfig& cfg) noexcept;
// - void onMidiEvent(const MidiEvent& ev) noexcept;  // 不要なエンジンは no-op
// - EngineOutput tick(const VoiceAnalysisFrame& frame) noexcept;
// - void flush() noexcept;
```

- **切替時のクリック防止**: `VoiceEngineRouter` は `activeEngine_` と `prevEngine_` の 2 スロットインデックスを持ち、エンジン切替時に 10 ms（48 kHz で 480 サンプル）だけ両者を回してクロスフェードする。定常状態では `activeEngine_` 1 基のみ実行する。
- **任意ライブラリ `SynthToolbox`（`src/dsp/synth/`）**:
  - `PolyBlepOsc` / `Osc3xSource` / `Vp330StringsSource`
  - `MinimoogSource` / `Dx100FmSource`
  - `GlottalPulseSource`（スピーチチップ励振源）
  - Carrier-less エンジン（`EuroVocalist`, `SamplingGlitch`, `MetallicDroid` 等）はこのヘッダを **一切 include しない**。

### 4.4 Layer 4: 自己記述型 `PresetRecipe` とカテゴリ体系
「プリセット一発呼び出し」を支えるため、プリセット定義にメタデータと明示的なエンジン指定を持たせる。

```cpp
enum class PresetCategory : std::uint8_t {
    Vocoder = 0,       // Classic & Studio Vocoders
    SpeechChip,        // 80s Speech LSI / Hardware Chips
    Talkbox,           // Analog / FM Tube Talkbox
    CyberVocal,        // TD-PSOLA / Pitch-Quantized Vocals
    SamplingGlitch,    // Carrier-less Granular / Stutter / Freeze
    SciFiDroid         // Carrier-less RingMod / Comb / Radio / Intercom
};

enum class ScaleId : std::uint8_t {
    Chromatic = 0,
    AMajor,
    DMinorPentatonic,
    FMajorDMinor,
    GMinor,
    FixedMonotone
};

struct PresetRecipe {
    const char* id;
    const char* name;
    const char* shortName;
    const char* oneLineDesc;     // UI ブラウザで 1 行表示する音の特徴
    PresetCategory category;
    EngineId engine;             // 明示的なエンジン指定（暗黙モーフィング廃止）
    ScaleId scale;               // AUTO モード時の標準スケール
    float loudnessTrimDb;        // プリセット間の試聴音量統一トリム
    RobovoxParams params;        // 共通マクロノブ初期値（APVTS 互換）
};
```

---

## 5. ディレクトリ構成案（`src/dsp/`）

現行のフラットな `src/dsp/` から、責務ごとにディレクトリを整理する（トップレベルの `RobovoxEngine.h` と `RobovoxPresets.h` はファサードとして維持し、外部 include パスを壊さない）。

```text
src/dsp/
├── RobovoxEngine.h          # 公開ファサード（既存 API 100% 互換）
├── RobovoxPresets.h         # 公開プリセットカタログ（v1.1.0 16種 + v2.0 新規群）
├── core/
│   ├── CytomicSVF.h         # 共通フィルタプリミティブ
│   ├── PitchDetector.h      # YIN ピッチ検出
│   ├── FricativeDetector.h  # 摩擦音・子音検出
│   ├── ScaleQuantizer.h     # スケール量子化（ハードコードから分離）
│   ├── VoiceAnalysisBus.h   # Layer 1: 遅延補償＋共通特徴量抽出
│   ├── VoiceEngineRouter.h  # Layer 2: std::variant ルーター＋10ms クロスフェード
│   └── PostCharacterChain.h # Layer 4: 子音・Crush・Chorus・Auto-Gain
├── synth/                   # 任意ライブラリ（Carrier-Driven 系統のみ利用）
│   └── CarrierSynth.h       # 段階的に PolyBlep / Moog / DX100 / SpeechLSI へ分割
└── engines/                 # Layer 3: 独立ロボット音声エンジン群
    ├── LegacyVintageEngine.h    # v1.1.0 既存 16 プリセット Bit-Exact 互換エンジン
    ├── EuroVocalistEngine.h     # [Direct] TD-PSOLA 4 ボイス（v1.1.0 から最初に独立化）
    ├── SamplingGlitchEngine.h   # [Direct] 新規: マイクロサンプリング／フリーズ／スタッター
    ├── MetallicDroidEngine.h    # [Direct] 新規: リング変調／コム共振／無線帯域
    └── TalkboxPhysicalEngine.h  # [Driven] Phase 2 で独立化: Moog/DX100 + 1.6m 導波管
```

---

## 6. 段階的移行ロードマップ（Strangler Migration Plan）

既存 16 プリセットの SHA256 ビット完全一致と全テストグリーンを維持したまま、4 フェーズで安全に移行する。

| Phase | 目的 | 具体的な作業内容 | 完了ゲート（検証基準） |
| :---: | :--- | :--- | :--- |
| **Phase 0** | **骨格導入（無破壊）** | `VoiceAnalysisBus`, `ScaleQuantizer`, `VoiceEngineRouter` を導入し、現行のモノリシック処理を `LegacyVintageEngine` としてカプセル化。 | CTest `18/18` 合格 ＋ **既存 16 プリセット SHA256 完全一致** |
| **Phase 1** | **Carrier-less 実証** | ① `EuroVocalist` を独立エンジンへ切り出し（裏のボコーダー稼働を停止）。<br>② **音源なし新エンジン第 1 弾**（例: `SamplingGlitchEngine` — マイクロループ・グラニュラー・スタッター）を実装し、新プリセットを追加。 | CTest 全合格 ＋ 既存 16 プリセット SHA256 完全一致 ＋ 新エンジン単体＆E2E テスト合格 |
| **Phase 2** | **Driven 分離 & 拡充** | ① `MetallicDroidEngine`（リング変調／コム共振／無線）を追加。<br>② `TalkboxPhysical`・`KorgFormant`・`DigitechTalker` を `LegacyVintageEngine` から順次独立エンジン化。<br>③ `PresetRecipe` にカテゴリ・1 行説明・ラウドネストリムを整備。 | 全プリセット回帰テスト合格 ＋ 非アクティブエンジン CPU ゼロ確認 |
| **Phase 3** | **UI 刷新 & v2.0.0** | ① プリセット一発体験を最大化する **カテゴリ別プリセットブラウザ UI**（特徴表示・A/B 比較）。<br>② エンジン表示を `CARRIER` から `ENGINE` へ概念統一（APVTS パラメータ ID は後方互換維持）。<br>③ `README.md` / `USER_MANUAL_JA.md` / パッケージを `v2.0.0` へ同期。 | E2E 全件合格 ＋ UI スナップショット検証 ＋ `package.sh` 成功 |

---

## 7. 後方互換性ポリシー（DAW セッション保護）

- **APVTS パラメータ ID**: `mode`, `character`, `robot`, `resonance`, `datarate`, `formant`, `consonant`, `crush`, `chorus`, `mix`, `output`, `carrier` の既存 ID は変更せず、過去の DAW プロジェクトを開いてもオートメーションと音色が崩れないようにする。
- **新規パラメータ追加**: v2.0 で追加するエンジン選択やスケール選択は、既存 ID とのマッピングまたは新規末尾パラメータとして安全に追加する。
- **既存 16 プリセット**: インデックス `0..15`（`01: STUDIO DEFAULT` 〜 `16: BLUE DA BA DEE`）は番号・ID・音響出力ともに v1.1.0 から不変とし、新プリセットは `17:` 以降に追加する。
