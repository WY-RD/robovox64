<div align="center">

# ROBOVOX-64

### 「あの曲の、あのロボボイスを再現したい！」

**往年の名曲から現代的サイバーボイスまで呼び出し、任意の楽曲からも自動再現する**  
**ロボットボイス特化型エフェクター / Any-Song Robot Voice Forge（VST3 · AU · Standalone · Pure C++20 CLI）**

[English (README.md)](./README.md) | **日本語** | [プリセット音響カタログ](./CATALOG.md) | [技術仕様書](./SPECIFICATION.md) | [ドキュメント索引](./docs/README.md)

[![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](./LICENSE)
[![C++20 Zero-Alloc DSP](https://img.shields.io/badge/DSP-Pure%20C%2B%2B20%20Zero--Alloc-00b894.svg)](#アーキテクチャmode-1-解析知能--mode-2-ゼロアロケーション-c20-dsp)
[![Formats](https://img.shields.io/badge/Formats-VST3%20%7C%20AU%20%7C%20Standalone%20%7C%20CLI-6c5ce7.svg)](#クイックスタートmacos-ビルドインストールcli)
[![Platform](https://img.shields.io/badge/macOS-Universal%20(arm64%20%2B%20x86__64)-black.svg)](#クイックスタートmacos-ビルドインストールcli)
[![Presets](https://img.shields.io/badge/Factory%20Presets-16%20Era%20Voices%20%2B%20Song%20Forge-e17055.svg)](#2-browse--16-種の実機再現プリセット--マイク不要リアルタイム試聴)

<img src="./docs/images/audition/02_skin_dark_signature.png" alt="ROBOVOX-64 Dark Signature UI" width="880" />

</div>

---

## 原点とコンセプト ——「あの曲の、あのロボボイスが欲しい！」

> 私はボコーダーが大好きです。12歳の時に初めて聴いた **YMO『テクノポリス』** の「**TOKIO**」というボイスに衝撃を受け、その感動は今でも忘れられません。それ以来ずっと、ロボットボイスに魅せられています。
>
> **クラフトワーク、ザップ＆ロジャー、ダフト・パンク……** *(厳密にはザップはボコーダーじゃなくてトークボックスなんですけどね)*。  
> こうした名曲たちのロボットボイスを再現するための専用プラグインがずっと欲しいと思っていました。
>
> **「あの曲のロボボイスが欲しい！」**——既存のツールを色々いじり倒せば作れるのは知っています。でも、もっと直感的に、簡単に手に入れたいと思ってこれを作りました。

**ROBOVOX-64** は、その想いをそのままボーカルトラック 1 本で叶えるために設計した **2つの最短ルート** を備えています。

1. **好きな曲の“あの部分”から音を抽出して作る（`[SONG LEARN]`）** — 楽曲ファイルをドロップ（または DAW 入力を 10 秒録音）し、欲しいロボボイス箇所を波形ズームで指定するだけで、音響プロファイラが 4 つの再現候補（`CLOSEST` / `BALANCED` / `HARDWARE` / `CREATIVE`）と 16 バンド精密補正を自動生成します。
2. **往年の名機・名曲ボイスをワンクリックで呼び出す（`[BROWSE]`）** — YMO の KORG PS-3100、クラフトワークの Votrax / Robovox、ザップの Minimoog Talkbox、ダフト・パンクの DigiTech Talker、Eiffel 65 の Euro Vocalist まで、全 16 種のハードウェア準拠プリセットをマイクなし・MIDI 鍵盤なしでも即試聴できます。

---

## 「あの曲のロボボイス」を手に入れる 2 つの方法

### 1. `[SONG LEARN]` —— 耳から作る Song-to-Robot Forge

<div align="center">
  <img src="./docs/images/audition/08_song_profiler_drawer.png" alt="ROBOVOX-64 Song Profiler Drawer" width="840" />
</div>

- **楽曲ドロップ ＆ 10 秒ライブ録音**: `.wav` / `.mp3` / `.flac` / `.m4a` / `.aiff` をドロワーへドラッグ＆ドロップ、または DAW の再生音を `CAPTURE 10S` で直接取り込み。
- **欲しいフレーズをピンポイント指定**: `960-bin` 高解像度波形を `1X / 4X / 16X` で拡大し、左右独立トリムハンドル（`1.0s–10.0s`）や自動検出ホットスポット（`H1..H4`）で正確に切り出し。
- **生成前の `[MIX]` / `[STEM]` 試聴**: `-16.0 LUFS` に揃えた原曲ミックスと分離ボーカルステムを、解析前にその場で聴き比べ可能。
- **ゼロ PyTorch ONNX ボーカル分離 ＆ $\mathcal{W}_2^2$ CMA-ES 逆推定**:
  - `UVR-MDX-NET-Voc_FT.onnx`（`onnxruntime` のみで動作／未導入時は内蔵 Mid/Side 調和分離へ自動フォールバック）。
  - 韻律同期プローブ＋スペクトル最適輸送（$\mathcal{W}_2^2$）4系統 CMA-ES＋±4.5 dB 16バンド残差 EQ（`ResidualMatchFilter16`）を自動構築。
  - 4バリアント（`CLOSEST` / `BALANCED` / `HARDWARE` / `CREATIVE`）に加え、`[EVOLVE]` 突然変異や 5 種のワンクリック微調整（`BRIGHTER`, `TIGHTER`, `MORE ROBOT`, `WIDER`, `TALKBOX`）を搭載。
- **3 秒「自分の声」キャリブレーション・ウィザード**: `--mode calibrate-voice` により、生成プロファイルをあなた自身の声質・子音バランスへ 3 秒で自動適応します。

<div align="center">
  <img src="./docs/images/audition/09_voice_calibration_wizard.png" alt="3-Second My-Voice Calibration Wizard" width="760" />
</div>

---

### 2. `[BROWSE]` —— 16 種の実機再現プリセット ＆ マイク不要リアルタイム試聴

<div align="center">
  <img src="./docs/images/audition/10_preset_browser_drawer.png" alt="ROBOVOX-64 Preset Browser Drawer" width="840" />
</div>

- **マイク・MIDI 鍵盤なしでも即試聴**: プラグイン内蔵の試聴フレーズ（`EN TALK` / `JA VOCAL` / `MEL SING` / `MY 3S`）、`MANUAL` プリセット用 4 和音オート MIDI インジェクター、`DRY` / `WET` 瞬時比較を搭載。
- **直感的な音色検索**: 7 カテゴリ分類、`IN: ALL / VOICE / MIDI` フィルタ、検索バー、`★` お気に入り保存、4 軸 Timbre バーで迷わず目的の音色へ到達。
- **DAW セッション完全自己完結**: 学習した `.rvxprofile.json` v2 は `getStateInformation()` 内に埋め込まれるため、外部ファイルを移動・削除してもプロジェクトを開き直せば完全復元されます。

#### 16 ファクトリープリセット（SHA256 Bit-Exact 保証）

| # | プリセット名 | 入力モード | 再現対象・内部エンジン | キャラクター |
| :-: | :--- | :---: | :--- | :--- |
| `01` | `STUDIO DEFAULT` | `AUTO` | PolyBLEP `3xOsc` 16バンド | クリーンで扱いやすい標準ボコーダー |
| `02` | `ELECTRONIC APEMAN` | `AUTO` | `SpeechLsi` (TMS5100 / Votrax) | 80s 初期のドライで無機質な機械音声 |
| `03` | `APEMAN OPEN` | `AUTO` | `SpeechLsi` + 広帯域フォルマント | 明瞭で抜けの良いレトロ・ロボボイス |
| `04` | `APEMAN TUBE` | `AUTO` | `SpeechLsi` + 真空管サチュレーション | 温かいアナログドライブ感のあるスピーチチップ |
| `05` | `APEMAN GRIT` | `AUTO` | `SpeechLsi` + 12-bit DAC クラッシュ | 粗削りなビンテージ Lo-Fi デジタル質感 |
| `06` | `APEMAN AMBIENT` | `AUTO` | `Osc3x` + BBD ステレオコーラス | 広がりのある 80s ステレオ・アンビエント |
| `07` | `APEMAN VOCODER (MIDI)` | `MANUAL` | `Osc3x` ポリフォニック | MIDI 和音で歌わせるクラシック・ボコーダー |
| `08` | `ELECTRIC CAFE 1986` | `AUTO` | `Osc3x` 1986 スタジオ・マトリクス | 艶やかで硬質なデュッセルドルフ・エレクトロ |
| `09` | `VOTRAX SC-01 RAW` | `AUTO` | `SpeechLsi` 生パルス共振 | 初期音声合成 IC 特有の鼻にかかった電子音 |
| `10` | `KLING KLANG STRINGS` | `MANUAL` | `Osc3x` (Roland VP-330 系) | 荘厳なボコーダー・ストリングス合唱 |
| `11` | `DIGITAL LOVE` | `MANUAL` | `Osc3x` テナー歌唱モデル | 温かみのあるフレンチ・ハウス風和音ボイス |
| `12` | `DANCE FLOOR` | `AUTO` | `MoogTalk` (Minimoog + 1.6m チューブ) | 艶と粘りのあるファンク・トークボックス |
| `13` | `COMPUTER LOVE FM` | `MANUAL` | `Dx100Fm` (Yamaha DX100 Alg.2) | 金属的でパーカッシブな FM トークボックス |
| `14` | `RYDEEN JOA` | `AUTO` | `KorgFormant` (KORG PS-3100 KLM-62) | 70s バクトロール共振の象徴的フォルマント声 |
| `15` | `HARDER BETTER TALKER` | `AUTO` | `DigitechTalker` (24次 LPC NuVo) | 極めて明瞭な 2000s 広帯域トーカー |
| `16` | `BLUE DA BA DEE` | `AUTO` | `EuroVocalist` (4ボイス TD-PSOLA) | 90s 後半ユーロダンス系・階段ピッチロボ声 |

> さらに `CARRIER` メニュー・CLI（`--engine`）・`[SONG LEARN]` からは **Carrier-Optional 直結エンジン 4 種**（`EuroVocalist` / `SamplingGlitch` / `MetallicDroid` / **`KeroTune97`（1997年式・初期オートチューン風ケロボイス）**）を選択でき、`USER TWIN` / `TUNE & FX` カテゴリには 3 種のショーケース（`19_kero_tune_1997_cher` / `20_kero_pop_2000_snap` / `21_kero_glitch_flip_max`）が同梱されています。

---

## 4 種のハードウェア・インスパイアード・スキン

`[SKIN]` で 4 つの質感を即時切替可能。`Touch-to-Explain`（`VOICE SIZE` / `CLARITY` / `STEP RATE` の 3 層感覚ラベル）と、`Target Ghost`（ターゲット包絡線重ね描き）を備えています。

| Dark Signature | Forged Carbon |
| :---: | :---: |
| <img src="./docs/images/audition/02_skin_dark_signature.png" alt="Dark Signature Skin" width="420" /> | <img src="./docs/images/audition/06_skin_forged_carbon.png" alt="Forged Carbon Skin" width="420" /> |
| **Titanium Lab** | **Light Tweaked** |
| <img src="./docs/images/audition/05_skin_titanium_lab.png" alt="Titanium Lab Skin" width="420" /> | <img src="./docs/images/audition/01_skin_light_tweaked.png" alt="Light Tweaked Skin" width="420" /> |

---

## アーキテクチャ：Mode 1 解析知能 × Mode 2 ゼロアロケーション C++20 DSP

**オフラインの音響解析**と**リアルタイム音声スレッド**を明確に分離しています：

```mermaid
flowchart LR
    Song["参照楽曲 / 10秒 DAW キャプチャ"] --> Mode1["Mode 1: Python プロファイラ (ONNX 分離 + W2^2 CMA-ES)"]
    Mode1 --> Profile[".rvxprofile.json v2 (4候補 + 16バンド残差EQ)"]
    Profile --> Mode2["Mode 2: Pure C++20 ゼロアロケーション DSP コア"]
    Voice["ボーカル / マイク / サイドチェイン入力"] --> Mode2
    Midi["任意の MIDI 和音 (0サンプル遅延)"] --> Mode2
    Mode2 --> Out["VST3 / AU / Standalone / CLI 出力"]
```

- **Mode 1 (`tools/robovox_profiler/`)**: ONNX ボーカル分離、ホットスポット検出、MDL スケール・オクターブ重力推定、$\mathcal{W}_2^2$ CMA-ES 逆推定をオフライン実行。
- **Mode 2 (`src/dsp/`)**: ヘッダオンリーの Pure C++20 DSP コア（`Andy Simper TPT-SVF` 16 バンド、`YIN` ピッチ追従、7 キャリアモデル、`KeroTune97` を含む 4 直結エンジン、`ResidualMatchFilter16`、`PostCharacterChain`）により、VST3 / AU / Standalone / CLI のすべてで完全に同一の出力を保証。

---

## クイックスタート（macOS ビルド・インストール・CLI）

### A. Pure C++20 DSP & CLI のみ（外部依存なし）

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DROBOVOX_BUILD_PLUGIN=OFF
cmake --build build
ctest --test-dir build --output-on-failure   # 21/21 Passed
```

### B. プラグイン一式（VST3 / AU / Standalone + Song Profiler）

1. 初回のみ **JUCE 8.0.10**（`external/JUCE`）・`.venv`・（任意で ONNX モデル `--with-onnx`）をセットアップ：

```bash
./scripts/bootstrap_deps.sh --with-onnx
```

2. ビルド・テスト・macOS DAW 標準フォルダへのインストール：

```bash
cmake -S . -B build-plugin -G Ninja -DCMAKE_BUILD_TYPE=Release -DROBOVOX_BUILD_PLUGIN=ON
cmake --build build-plugin
ctest --test-dir build-plugin --output-on-failure   # 23/23 Passed

./scripts/install.sh
auval -v aumf Rv64 Jrvs
```

3. E2E ＆ Python テストスイートの実行：

```bash
./tests/run_e2e.sh --skip-build
.venv/bin/python -m pytest tests/test_wav_analysis.py tests/test_any_song_profiler.py -v
```

### CLI の使用例

```bash
# 全16ファクトリープリセット一覧
build/robovox_cli --presets

# 名曲オマージュ・プリセットの適用
build/robovox_cli --in voice.wav --out rydeen.wav --preset rydeen_joa --normalize-input -12
build/robovox_cli --in voice.wav --out harder_better.wav --preset harder_better --normalize-input -12
build/robovox_cli --in voice.wav --out blue65.wav --preset blue_da_ba_dee --normalize-input -12

# Carrier-Optional 直結エンジン指定（auto | euro_direct | glitch | droid）
build/robovox_cli --in voice.wav --out glitch.wav --engine glitch --datarate 18 --robot 1.0
build/robovox_cli --in voice.wav --out droid.wav --engine droid --resonance 15 --formant -3

# 参照楽曲から .rvxprofile.json を生成
.venv/bin/python scripts/analyze_to_profile.py \
  --in reference_robot.wav \
  --out ~/Library/Audio/Presets/ROBOVOX-64/User/my_robot.rvxprofile.json \
  --name "MY ROBOT VOICE"
```

---

## メンテナンス方針について

> このプロジェクトは私の方で継続的な管理（Issue 対応や PR のマージなど）を行う予定はありません。  
> ぜひフォークして、あなたの理想の形に自由に作り直してください。**MIT ライセンス**で公開していますので、改造・再配布などご自由にどうぞ！よろしくお願いします。

---

## ライセンス・注意事項

- **MIT License** — 本リポジトリ内のソースコード、プリセット、Python ツール、およびスクリプトの詳細は [LICENSE](./LICENSE) をご参照ください。
- **JUCE 8 に関する注記** — `external/JUCE` 本体はリポジトリに含まれていません（`./scripts/bootstrap_deps.sh` が JUCE `8.0.10` をローカル取得します）。JUCE 8 とリンクした VST3 / AU / Standalone バイナリをビルド・再配布する場合は、Raw Material Software 社の JUCE 8 ライセンス条件（GNU AGPLv3 または JUCE Personal/Indie/Pro ライセンス）に従ってください。Pure C++20 DSP コア（`src/dsp/`）および `robovox_cli`（`-DROBOVOX_BUILD_PLUGIN=OFF`）には JUCE 依存はありません。
- **商標・音源に関する注記** — ドキュメントやプリセット名に含まれるアーティスト名・楽曲名・ハードウェア製品名は各権利者に帰属し、音色設計の参照目的でのみ記載しています。著作権で保護された市販楽曲の音声データは本リポジトリに一切含まれていません。
