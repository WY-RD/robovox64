# 既存ロボットボイス／ボコーダーVST & ハードウェア回路図 徹底調査レポート

> [!IMPORTANT]
> **ソフトウェアVSTの回路図非公開とハードウェア回路図の区分について**
> - **商用ソフトウェアVST**（iZotope VocalSynth 2 / Waves OVox / Zynaptiq ORANGE VOCODER IV / Sonic Charge Synplant 2 / iZotope Nectar 4 / Dreamtonics Vocoflex 等）はクローズドソースのDSPソフトウェアであるため、**電子回路図（Schematic）は公開されていません**。本レポートでは公式マニュアル・仕様書で検証された **DSP信号経路（ブロック図）・アルゴリズム群・全パラメータ構造** を整理しています。
> - 一方、それらの音響的源流となった **ヴィンテージ・ハードウェアエフェクター／音声合成IC**（Sennheiser VSM-201 / Roland SVC-350 & VP-330 / Korg VC-10 & PS-3100 / Heil Talk Box / Votrax SC-01 / TI TMS5100）については、公開アーカイブから**実物のサービスマニュアル・回路図・ブロック図・データシートを取得・検証済み**です（`schematics/` 配下にローカル保存）。

---

## 1. エグゼクティブサマリー

既存の商用プラグイン市場を網羅的に調査した結果、機能は以下の **4つの孤立したカテゴリ** に分断されており、**「楽曲や参照音源からロボットボイスを解析し、編集可能なボコーダー／トークボックス／LPCプリセットとして自動生成・再調整できるプラグイン」は現時点で存在しない**ことが確認されました。

1. **生成専用ボコーダー／ロボットボイスVST**（VocalSynth 2, OVox, ORANGE VOCODER IV, Arturia Vocoder V, TAL-Vocoder, Robojaw）：音声からロボット声を作る機能は高度だが、参照音源を解析してパラメータを自動逆推定する機能を持たない。
2. **音声→シンセパッチ逆推定ツール**（Sonic Charge Synplant 2 `Genopatch`）：ローカルMLでオーディオを解析し編集可能なシンセパッチを生成する思想は極めて近いが、対象は一般シンセ音源でありボコーダー／声道モデルを持たない。
3. **参照ボーカル・ミキシング支援ツール**（iZotope Nectar 4 `Vocal Assistant` + `Audiolens`）：参照楽曲からボーカル分離・音響プロファイリングを行うが、出力はミキシング（EQ・コンプ・空間系）に限定される。
4. **リアルタイム・ニューラル声質変換**（Dreamtonics Vocoflex）：10秒の参照音声から声質をリアルタイム転写できるが、ブラックボックス型のニューラル変換であり、ボコーダーのバンド数やフォルマント／BBD等を編集するプリセット設計とは異なる。

---

## 2. 既存VST・エフェクター 9製品 徹底比較マトリクス

| 製品名 | カテゴリ | コアDSPエンジン / 手法 | バンド数 / ボイス数 | 入力モード (Auto / MIDI / SC) | 音声解析→プリセット生成 | 遅延 (Latency) | UXパラダイム |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| **iZotope VocalSynth 2** | マルチエンジン・ロボットボイス | 5並列エンジン (`Biovox` / `Vocoder` / `Compuvox` / `Talkbox` / `Polyvox`) | 可変バンド + 3ボイス(Auto) | Auto / MIDI / Sidechain | なし | 低遅延〜中遅延 (モード依存) | MFCC駆動 `Anemone` ビジュアライザ + 7連並び替えストンプFX |
| **Waves OVox** | 再合成型ボコーダー | Organic ReSynthesis (`ORS`: 振幅・ピッチ・フォルマント独立抽出) | 8ボイス・デュアルユニット (`OVOX 1/2`) | Auto / MIDI / 外部キャリア | なし (MIDI出力は可) | **0 samples** (@44.1/48kHz), 128 samples (@88.2/96kHz) | コンパクト/拡張ビュー + `Note Mapper` + 9系統モジュレータ |
| **Zynaptiq ORANGE VOCODER IV** | 高度クロスシンセ・ボコーダー | **24種**のボコーダー (LPC / Wavelet / Gabor / Online-ICA / Analog) | 64ボイス・ステレオシンセ内蔵 | Audio / MIDI / Sidechain | なし (`FREEZER` + `DICE`乱数生成のみ) | **Zero Latency** (`ENFORCE`/`POLYFORCE`・Analogモード時) | インタラクティブ信号経路 (`OVERVIEW`) + 5モード `PITCH-Q` |
| **Arturia Vocoder V** | アナログ再現ボコーダー | Moog 16-Channel 継承のアナログフィルターバンク + デュアルOSCシンセ | **16バンド** | Audio / MIDI / 外部サンプラー | なし | 低遅延 | バンド個別フェーダー + モジュラーパッチベイ (分析/合成クロス接続) |
| **TAL-Vocoder** | 軽量ヴィンテージボコーダー | アナログエンベロープフォロワー + SFFTハイブリッド | **11バンド** | Audio / MIDI / 外部Sidechain | なし | 低遅延 | 1980年代ハードウェア風の直感的スライダー + `Ess`子音エンハンサー |
| **Vox Samples Robojaw** | ワンノブ系ロボットFX | インサート型ロボットボイス生成 (外部キャリア不要) | 最大 **8ボイス** スタック | Auto (ノート固定) / MIDI | なし | **0 ms** | 最小限の操作子 + 3種リバーブ (`Room`/`Plate`/`Space`) |
| **Sonic Charge Synplant 2 (`Genopatch`)** | Audio-to-Patch シンセ | ローカルML音響解析 + 遺伝的シンセシス | ポリ/モノ + レイヤーモード | MIDI / オーディオドロップ解析 | **あり（中核機能）**：参照音声から複数候補パッチを自動生成 | 低遅延 (生成時はオフライン解析) | 4本の枝 (`Strands`) による「忠実〜抽象」探索 + `DNA Editor` |
| **iZotope Nectar 4 (`Vocal Assistant` + `Audiolens`)** | AIボーカルミキシング | 教師ありML + ソース分離ターゲットプロファイリング (`Audiolens`) | 13モジュール構成 | オーディオ解析 + IPC連携 | **ミキシング設定のみ** (EQ/Comp/Unmask自動設定) | 低遅延 (ALM等) | ターゲット参照曲からの自動マスタリング/ミックス追従 |
| **Dreamtonics Vocoflex** | ニューラル声質モーフィング | リアルタイム・ニューラル音声合成 & 声質ベクトル空間 | 複数ターゲットの2Dモーフィング | モノラル音声入力 (+ MIDI切替可) | **声質特徴量のみ** (10〜20秒音声から2D座標抽出) | **35 / 50 / 95 / 105 ms** (4モード選択) | 光円カーソルによる加算/減算モーフィング + Waypoint切替 |

---

## 3. カテゴリ別・既存VST詳細解剖（機能・パラメータ・DSP信号経路）

### 3.1 iZotope VocalSynth 2（5エンジン並列統合の事実上の標準機）
- **公式検証URL**: `https://izotope.com/products/vocalsynth` / `https://downloads.izotope.com/docs/vocalsynth2/en/index.html` (v2.5.0)
- **DSP信号経路**:

```mermaid
flowchart LR
    In["Input Vocal"] --> Pitch["Pitch Detection & Correction (Register / Scale / Speed)"]
    Pitch --> Mode{"Global Mode (Auto / MIDI / Sidechain)"}
    Mode --> M1["Biovox (Vocal Tract)"]
    Mode --> M2["Vocoder (Band Filters)"]
    Mode --> M3["Compuvox (LPC)"]
    Mode --> M4["Talkbox (Tube/Speaker IR)"]
    Mode --> M5["Polyvox (Pitch/Time Stretch)"]
    M1 --> Sum["Parallel Sum + Anemone (MFCC)"]
    M2 --> Sum
    M3 --> Sum
    M4 --> Sum
    M5 --> Sum
    Sum --> Gate["Gate (Keyed on Input Level)"]
    Gate --> FX["7 Reorderable Stompbox FX (Distort / Shred / Delay / Chorus / Filter / Ring Mod / Transform)"]
    FX --> Out["Output (Wet/Dry Mix, Pan, Width)"]
```

- **5つの合成エンジンと主要パラメータ**:
  1. **Biovox**: 人間の声道物理モデル。`Clarity`, `Shift` (声道長/フォルマント), `Nasal` (軟口蓋鼻音成分), `Breath`, 拡張ビューの **IPA Vowel Chart** パッド。
  2. **Vocoder**: `Mode` (`SMOOTH` / `VINTAGE` / `HARD`), `Shift` (バンド周波数シフト), `Scale` (母音エンベロープ追従速度), 拡張ビューのバンド別 `VOL`/`PAN`。
  3. **Compuvox**: Speak & Spell 系の **LPC**（線形予測符号化）モデル。`Bits` (ゼロ次ホールド・エイリアシング), `Bytes` (母音ストレッチ), `Bats` (ノイズ/グラベル), `Mode` (`Spell` / `Read` / `Math`)。
  4. **Talkbox**: コンボリューションによるドライバ音響 (`Speaker`) + フォルマント抽出。`Drive`, `Formant`, `Mode` (`DARK` / `CLASSIC` / `BRIGHT`)。
  5. **Polyvox**: 内蔵シンセを持たないポリフォニック・ハーモニー／ダブラー (`Formant`, `Character`, `Humanize`)。※Sidechainモード時は無効化。
- **制御・連携機構**:
  - **Anemone ビジュアライザ**: **MFCC（メル周波数ケプストラム係数）** に基づく動的アニメーション。各モジュールノード（B/V/C/T/P）のドラッグで音量バランスを調整。
  - **42パラメータ割当可能な X/Y Pad** と **IPC (Inter-Plugin Communication)**（Neutron 5 / Nectar 4 / Visual Mixer 等とマスキング連携）。

### 3.2 Waves OVox（ORS分解による低遅延ハーモナイズ）
- **公式検証URL**: `https://www.waves.com/plugins/ovox-vocal-resynthesis`
- **コア技術 (Organic ReSynthesis / ORS)**: 入力音声を **Amplitude（振幅）・Pitch（音高）・Formant（フォルマント）** の3要素に独立分解して再合成する。
- **主要機能**:
  - **デュアル合成ユニット (`OVOX 1` / `OVOX 2`)**: 8ボイス駆動。各ユニットに `TUNE`, `FORMANT`, `GAIN`、内部シンセ (`OSC`, `NOISE`, `Character` メニュー) を搭載。
  - **Note Mapper & Voice-to-MIDI (`MIDI Out`)**: 単音の歌唱をリアルタイムで和音・スケールへ自動マッピング（オクターブ折り返し・許容誤差 `TOLERANCE Cents/Time` 設定可）。
  - **9系統モジュレータ**: 4×LFO（ステップシーケンサ可） + 2×ADSR + 3×ORSエンベロープ（振幅/ピッチ/フォルマント追従）。
  - **遅延性能**: 44.1/48 kHz 環境で **0サンプル遅延**（88.2/96 kHz で 128サンプル）。ライブ用途に極めて強い。

### 3.3 Zynaptiq ORANGE VOCODER IV（24アルゴリズム搭載の最高峰クロスシンセ）
- **公式検証URL**: `https://www.zynaptiq.com/orangevocoder/`
- **DSPアルゴリズム群（全24種：v4新規16種 + クラシック8種）**:
  - **LPC（線形予測符号化）**、**Wavelet（ウェーブレット変換）**、**Gabor M-Res（マルチ解像度ガボール変換）**、**音声合成モデル**、**Online ICA（独立成分分析）**、**Zero-Latency アナログモデル** 等を統合。
- **主要モジュール**:
  - **PITCH-Q（5モード・ピッチクオンタイザ）**: `QUANTIZE`, `SCALE`, `NOTE`, `ENFORCE`, `POLYFORCE`。後者2つはウェーブテーブル風グレインモーフィングを用い **ゼロレイテンシ** で動作。
  - **FREEZER**: 入力音色のスペクトルを無期限にホールドし、`PITCH-Q` の手前に配置することで「フリーズした声質をMIDI鍵盤でメロディ演奏」可能。
  - **HF Through & Unvoiced Synthesis**: 子音・無声音成分の連続可変レベル制御。
  - **TRACES**: フィルターバンク・リリース／残響回路。
  - **内蔵64ボイス・ステレオシンセ**: 2×OSC（アナログ波形＋ヴィンテージデジタル波形＋新規 **Glottal Pulse** 波形）、2種リング変調、ハードシンク、**Through-Zero Linear FM**、7種ポリフォニック歪み、6/12/18/24 dB/oct LPフィルター、最大8ボイスUnison、AIパッチ生成器 **ZYNTH** & スマートランダマイザ **DICE**。

### 3.4 Sonic Charge Synplant 2（`Genopatch`：Audio-to-PatchのUXベンチマーク）
- **公式検証URL**: `https://soniccharge.com/synplant` / ローカル保存マニュアル: `Synplant_User_Guide.pdf`（アーカイブ済み一次資料）
- **価格**: \$149（v1からのアップグレード \$50）
- **ローカルMLワークフロー (`Genopatch`)**:

```mermaid
flowchart LR
    Audio["Drop Reference Audio"] --> ML["100% Local ML Analysis (Spectral / Envelope / Pitch)"]
    ML --> Tree["4-Branch Growth Tree (Strands)"]
    Tree --> High["Upper Nodes: High Fidelity Match"]
    Tree --> Low["Lower Nodes: Abstract / Creative Variations"]
    High --> Seed["Lock Selected Node as Seed"]
    Low --> Seed
    Seed --> DNA["DNA Editor (Graphical OSC / Filter / Envelopes)"]
```

- **ROBOVOX-64への最大の発見**: `Genopatch` は「1つの正解を強制するブラックボックス」ではなく、**忠実度（上層）〜創造的変異（下層）の複数候補ノードを枝上に生成し、試聴後に `DNA Editor` で波形・フィルター・エンベロープを人間が微調整できる**点が決定的に優れている。

### 3.5 iZotope Nectar 4 (`Audiolens`) / Dreamtonics Vocoflex / その他3製品
- **iZotope Nectar 4 + Audiolens**: `Audiolens` が参照楽曲から**ボーカル分離＋音響プロファイル抽出**を行い、Nectar 4 の `Vocal Assistant` にターゲットメタデータを渡して EQ / Auto-Level / Unmask を自動構成する「2段階パイプライン」を採用。
- **Dreamtonics Vocoflex**: 10〜20秒のドライ音声（`WAV`/`FLAC`/`OGG`）から声質空間を抽出（または40種の内蔵プリセット／16進カラーコード生成）、2D平面上の「光円カーソル」で半径内の声質を加算・外側の声質を減算モーフィングする。Realtime Mode ON 時の遅延は 35 / 50 / 95 / 105 ms の4段階（Apple Silicon ネイティブ対応、電子透かし・KYC必須）。
- **Arturia Vocoder V**: Moog 16-Channel 構造に基づく **16バンド** フィルターバンク、デュアルOSCシンセ＋サンプルプレイヤー、分析/合成バンドを自在にクロス接続できる **パッチベイ**、バンド幅 (`Width`) および個別16バンドレベルフェーダーを搭載。
- **TAL-Vocoder**: **11バンド**、アナログエンベロープフォロワー＋SFFTハイブリッド、Pulse/Saw/Sub/Noise 内蔵VCO、子音明瞭化用 `Ess` エンハンサー、ステレオコーラス搭載。
- **Vox Samples Robojaw**: 外部キャリア設定不要の **0 ms 遅延** インサート型ロボットエフェクト。最大8ボイススタック、ノート固定/MIDI追従、3種リバーブ (`Room`/`Plate`/`Space`)、26プリセット。

---

## 4. ハードウェア・ヴィンテージエフェクターの回路図・ブロック図調査結果

商用VSTに回路図が存在しない一方、ロボットボイスの音響構造を定義したクラシック・ハードウェアについては、公開技術アーカイブより以下の実物資料（PDF・画像）を取得・検証しました。

### 4.1 取得済み公開回路図・マニュアル一覧（ローカル保存先）
> すべての資料は正当な公開アーカイブ（`rubidium.se`, `bee.mif.pg.gda.pl`, `sound-au.com`, `archive.org`, `cdn-learn.adafruit.com`）から取得しています。なお、`elektrotanya.com`（Korg VC-10）は Google reCAPTCHA により `BLOCKED` となったためバイパスせず停止し、同一の19ページマニュアルを `archive.org` から正規取得しました。

| 機種名 | 取得資料・ステータス | 主要技術構成・検証済みIC / 基板 |
| :--- | :--- | :--- |
| **Sennheiser VSM-201** | 公開アーカイブより回路図・ブロック図検証＆キャプチャ保存<br>[vsm201_block_diagram.png](./images/schematics/sennheiser_vsm201_block_diagram.png) / [vsm201_filter_curves.png](./images/schematics/sennheiser_vsm201_filter_curves.png) | **20バンド** (`K1–K20`, ~160 Hz〜7.2 kHz) + ch `0`。<br>基板: `B100` (入力AGC・有声/無声判定 `4528`), `B101–B110` (3トランジスタ能動BPF `BC413`/`BC415` + `349`/`741` + `4053` スイッチ), `B111` (内部キャリア & `4006` PRNノイズ), `B112` (ポーズ検出) |
| **Roland SVC-350** | サービスマニュアル全11ページ取得済み<br>`Roland_SVC-350_Vocoder_Service_Manual.pdf`（アーカイブ済み一次資料） | **10バンド PWM VCA ボコーダー** + 高域歯擦音バイパス。<br>基板: `AP-127`, `OP-142`, `FL-19`/`FL-19D`, `OP-150`。<br>主要IC: **`BA662A`** (OTA), **`MN3010`** (BBDアンサンブル), `CD4066BE`, `AN6912`/`uPC177C` (PWMコンパレータ) |
| **Roland VP-330** | サービスマニュアル＆Service Notes 取得済み<br>`Roland_VP-330_Service_Manual.pdf`（アーカイブ済み一次資料） / `VP-330_SERVICE_NOTES_2nd.pdf`（アーカイブ済み一次資料） | 10バンド分析/合成フィルターバンク + Direct Mic/Sibilance バイパス + 内蔵ストリングス／ヒューマンボイス・キャリア + BBDアンサンブル回路 |
| **Korg VC-10** | サービスマニュアル全19ページ取得済み<br>`Korg_VC-10_Service_Manual.pdf`（アーカイブ済み一次資料） | **20チャンネル** アナログボコーダー (`KLM-134`, `KLM-135`, `KLM-136`)。<br>主要IC: `uPC-4558` (×87), `N13T-1` (×32), **`MN-3004`** (×2 BBD), `NE-570` (コンパンダ) |
| **Korg PS-3100 (`KLM-62`)** | 回路図集全26ページ取得済み<br>`korgps-3100schematics.pdf`（アーカイブ済み一次資料） | **`KLM-62` Resonators**（3バンド並列レゾネーター: **`HTV P873DX3`** バクトロール光結合素子 + `4558` オペアンプ）、`KLM-69E` (`KORG 35`), `KLM-76` (`MN3004`) |
| **Heil Talk Box** | Elliott Sound Products Project 195 回路図検証＆画像保存<br>[heil_talkbox_project195_schematic.png](./images/schematics/heil_talkbox_project195_schematic.png) / [heil_talkbox_project195_rig_wiring.png](./images/schematics/heil_talkbox_project195_rig_wiring.png) | スピーカー出力切替用 SPDT フットスイッチ `Sw1` + `10Ω 10W`×8本によるインピーダンス保護アッテネータ + `C1` (`22µF 50V` HPF @ ~260/400 Hz) + 8Ωフェノール振動板コンプレッションドライバ + 約2mビニールチューブ |
| **Votrax SC-01** | データシート(9p) & アプリケーションノート取得済み<br>`Votrax_SC-01_Data_Sheet.pdf`（アーカイブ済み一次資料） / `Votrax_SC-01_Application_Note.pdf`（アーカイブ済み一次資料） | CMOS音素合成IC。**64音素 (`P0–P5`)** + 2-bit イントネーション (`I1–I2`) + 有声/摩擦音励起 + **4バンド・アナログフォルマントフィルター (`F1–F4`)** |
| **TI TMS5100 / TMS5220** | データシート(7p) & データマニュアル取得済み<br>`TMS5100_Datasheet.pdf`（アーカイブ済み一次資料） / `TMS5220_Voice_Synthesis_Processor_Data_Manual_-_preliminary_Jun81.pdf`（アーカイブ済み一次資料） | PMOS音声合成プロセッサ（Speak & Spell搭載）。**10段デジタルLPC格子フィルター (`K1–K10` 反射係数)** + チャープ有声／PRN無声励起 + パラメータ補間 + 8-bit DAC |
| **Moog 16-Channel Vocoder / DigiTech Talker** | 工場公式の全回路図PDFは一般公開アーカイブに非流通（事実報告） | **Moog 16-Ch (Model 327)**: Harold Bode 設計の16バンドBPF + S&Hフリーズ + Hiss/Buzz検出。<br>**DigiTech Talker**: **`ADSP-2186`** (16-bit 40 MIPS 固定小数点DSP) 上で24次LPC (`NuVo`) を実行（Analog Devices `ADSP-2186` 公式データシートのみ公開） |

### 4.2 公開回路図の埋め込み参照（Sennheiser VSM-201 & Heil Talk Box）

![Sennheiser VSM-201 Illustration 10 Block Diagram](./images/schematics/sennheiser_vsm201_block_diagram.png)

![Heil Talk Box Project 195 Schematic](./images/schematics/heil_talkbox_project195_schematic.png)

### 4.3 ハードウェアボコーダーの共通回路トポロジー（ROBOVOX-64との対応）

```mermaid
flowchart LR
    Mod["Modulator (Mic Preamp + AGC)"] --> Split{"Voiced / Unvoiced Detector"}
    Split -->|"Voiced (BPF Bank 1..N)"| Env["Full-Wave Rectifier + Envelope Follower"]
    Split -->|"Unvoiced (High-Pass Sibilance)"| MixOut
    Car["Carrier (Internal Osc / External Synth / Noise)"] --> SynthBank["Synthesis BPF Bank 1..N"]
    Env -->|"Control Voltage / PWM / OTA (BA662A)"| VCA["Per-Band VCA / DCA Bank"]
    SynthBank --> VCA
    VCA --> MixOut["Summing Amp + BBD Ensemble (MN3009/MN3004/MN3010)"]
```

- **ROBOVOX-64 の既存C++20実装との合致**:
  - ROBOVOX-64 の `src/dsp/` はすでに `CytomicSVF.h`（位相線形TPT-SVF 16バンド）、`VintageVocoder.h`（`BA662A` OTAサチュレーション＋S&H）、`LpcVocalTract.h`（TI系10次/DigiTech系24次LPC格子＋導波管チューブ）、`Effects.h`（子音HPF＋12-bit DAC＋`MN3009` BBDコーラス）を備えており、ハードウェア回路トポロジーを純粋C++20で忠実にカバーできています。

---

## 5. ROBOVOX-64「楽曲解析 → プリセット自動生成」設計への具体的示唆

今回の調査結果から、ROBOVOX-64 が次に実装する **「参照曲を読み込んで新しいユーザープリセット（`.rvxprofile.json`）を作成する機能」** において、以下の4原則を採用することを推奨します。

1. **パイプライン構造（Nectar 4 `Audiolens` モデル）**:
   - 解析を重処理のオフライン／バックグラウンド段（ボーカル分離＋特徴量抽出）と、リアルタイムDSP段（`RobovoxEngine` パラメータ適用）に明確に分離する。
2. **候補ツリーと人間による微調整（Synplant 2 `Genopatch` モデル）**:
   - 解析結果から1つのプリセットを押し付けるのではなく、「忠実（Closest Match）」から「キャラクター強調（Creative）」まで **複数候補（例：3〜4バリアント）を提示して即座にA/B試聴** させ、選択後は ROBOVOX-64 の感覚的3層ノブ（`ROBOT` / `EDGE` / `VOICE SIZE` 等）で即座に微調整できるようにする。
3. **「なぜそのエンジンが選ばれたか」の透明性（Vocoflex / ORANGE VOCODER IV の教訓）**:
   - ブラックボックスにせず、解析結果が **7つの内蔵エンジン（Vocoder / VP-330 / Minimoog / DX100 / KorgFormant / DigitechTalker / EuroVocalist）のどれにマッピングされたか**、および歯擦音（HF/UV）やピッチクオンタイズ（Auto/MIDI/Scale）の推定根拠を UI 上で可視化する。
4. **プラグイン内ユーザープリセットの永続化**:
   - 現行の16種ファクトリープリセット（`constexpr` 固定・SHA256不変）とは別枠で、ユーザー解析由来の `.rvxprofile.json` を動的に読み込み・保存・再編集できるユーザープリセットバンクを `PluginProcessor` / `PluginEditor` に統合する。
