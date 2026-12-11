# ROBOVOX-64 ユーザーマニュアル
**Model RV-64 | 16-Band Voice-Input Robot Vocoder, Talkbox & Formant Resonator Suite**  
**Version 1.1.0 (macOS Universal: Apple Silicon & Intel)**  
**Developer: Jarvis Lab**

---

## 目次
1. [製品概要 & 音響コンセプト](#1-製品概要--音響コンセプト)
2. [動作環境 & インストール手順](#2-動作環境--インストール手順)
3. [GUIインターフェース & 操作ガイド](#3-guiインターフェース--操作ガイド)
   - [フロントパネルの構成](#フロントパネルの構成)
   - [CarrierSelector & 7-Pill モニター](#3-carrier-セレクター--7-pill-アクティブエンジンモニター左カラム)
   - [中央テレメトリー・ディスプレイ](#4-central-telemetry-display中央黒色パネル)
   - [MIDI エクスプレッション対応](#midi-エクスプレッション対応)
   - [内蔵ファクトリープリセット一覧 (全16種類)](#内蔵ファクトリープリセット一覧)
   - [物理モデル & レゾネーター音源プリセット詳細解説 (Preset 12, 13, 14, 15, 16)](#新音源プリセット詳細解説)
   - [UI モード・スナップショット集](#ui-モードスナップショット集)
4. [パラメーター詳細リファレンス](#4-パラメーター詳細リファレンス)
5. [DAW別セットアップガイド](#5-daw別セットアップガイド)
   - [FL Studio での使用方法（AUTO / MANUAL）](#fl-studio)
   - [Logic Pro での使用方法](#logic-pro)
   - [Ableton Live / Reaper での使用方法](#ableton-live--reaper)
6. [レイテンシ & PDC（プラグイン遅延補正）](#6-レイテンシ--pdcプラグイン遅延補正)
7. [オフライン高精度レンダラー (CLI)](#7-オフライン高精度レンダラー-cli)
8. [トラブルシューティング / Q&A](#8-トラブルシューティング--qa)

---

## 1. 製品概要 & 音響コンセプト

**ROBOVOX-64** は、入力されたマイク音声やボーカルトラックを、1980年代の **Kraftwerk（クラフトワーク）** や元メンバー **Karl Bartos（カール・バルトス）** の代表曲（『Electronic Apeman』『The Robots』『Musique Non-Stop』等）、**Daft Punk（ダフト・パンク）** の『Discovery』（2001年）収録「Digital Love」の歌うロボットボコーダーおよび「Harder, Better, Faster, Stronger」の DigiTech Talker ボイス、ファンクの伝説 **Zapp & Roger Troutman（ザップ＆ロジャー・トラウトマン）** の Minimoog + 1.6m ビニールチューブ・トークボックスや Yamaha DX100 4-Op FM トークボックス、**Yellow Magic Orchestra（YMO）** の『Rydeen（ライディーン）』（1979年『Solid State Survivor』収録）の間奏で響く **KORG PS-3100（KLM-62）3バンド・フォルマントレゾネーター（「ホワァー」／通称「ジョア！」）**、さらに **Eiffel 65** の『Blue (Da Ba Dee)』（1998年）で知られる **DigiTech MIDI Vocalist / IVL TD-PSOLA ユーロダンス・ボーカルハーモナイザー** へとリアルタイム変換する専用ボーカルプロセッサー・プラグインスイートです。

一般的なボコーダープラグインとは異なり、以下の音響特性が 1 つの筐体に統合されています：

1. **7つの物理モデリング・キャリアエンジン**:
   - **3xOsc キャリア**: 細いパルス波（8.5〜15% デューティ）＋サブオクターブ＋デチューン・パルス＋倍音プリエンファシスを合成した PolyBLEP オシレーターによる明瞭かつ冷徹な機械感。
   - **Chip LSI グロッタルインパルス**: Speak & Spell (TI TMS5100 LPC) / 旧 Macintosh (MacinTalk) / Votrax SC-01 直結の乾燥した金属的バズ波形。
   - **Moog TB (Minimoog VCO + 1.6m ビニールチューブ)**: Zapp & Roger 流のデュアル・ノコギリ波 VCO、EV 1823M ホーン喉元スロート共鳴、1.6m ビニールチューブの非線形音響遅延・高域減衰・管内共鳴モデル。
   - **DX100 FM (Yamaha 4-Op FM + 1.6m ビニールチューブ)**: 1980年代 Yamaha DX100 アルゴリズム 2（Solid Bass）の金属的結晶パルスと管内共鳴のハイブリッド励起。
   - **KORG RES (KORG PS-3100 `KLM-62` 3バンド並列 `HTV P873D` バクトロール・レゾネーター)**: 48音フルポリフォニック divide-down ノコギリ波＋パルス波を、浜松テレビ `HTV P873D` 非対称 CdS バクトロール時定数＋`LM1458` 固定 `Q ≈ 5.3` MFBP の並列 3 バンド共振フィルターで `[o] -> [a]` 掃引し、BBD アンサンブルおよび Sansui QS-1 風 90° 位相旋回と融合。
   - **DIGITECH TALKER (`ADSP-2186` 24次オールポール LPC `NuVo`)**: ネイティブ 44.1/48 kHz で動的解析した 24 次 LPC 反射係数（PARCOR 格子）による 〜14.5 kHz 広帯域スペクトル整形と、無声歯擦音の直接並列バイパスを統合。
   - **EURO VOCALIST (`DigiTech MIDI Vocalist` / IVL TD-PSOLA)**: 320 Hz LPF＋PLL 声門エポック検出を用いた 4 ボイス・リアルタイム TD-PSOLA ピッチシフト、G ナチュラルマイナー階段クオンタイズ（AUTO）／MIDI コード追従（MANUAL）、および無声歯擦音バイパスを統合。
2. **16バンド・母音明瞭度最適化 TPT-SVF フィルターバンク**:
   112 Hz 〜 7.6 kHz をバーク尺度・F1/F2/F3 母音識別帯域に合わせて高密度配置した 16 バンドの TPT SVF（Topology-Preserving Transform State Variable Filter）＋ BA662A OTA ソフト飽和フィルターバンク。分析側のスペクトル傾斜補正と隣接バンド・デコリレーションにより、高い Q（共鳴度）でも単語の子音・母音が鮮明に聞き取れます。
3. **Split-Band 励起ゾーン & レゾネーター / LPC-24 / TD-PSOLA 表示**:
   トークボックス稼働時は Band 0〜10（有声キャリア＋1.6m ビニールチューブ VCA）と Band 11〜15（高域摩擦音・子音ノイズ）を物理的に分割制御。KORG RES 稼働時は `KLM-62 3-RES`、DIGITECH TALKER 稼働時は `LPC-24 NUVO`、EURO VOCALIST 稼働時は `TD-PSOLA IVL` として動作します。
4. **ステップ感を生み出す S&H（サンプル＆ホールド）**:
   各バンドのエンベロープフォロワーを約 10〜195 Hz でサンプル＆ホールド（S&H）することにより、滑らかな歌声を「1コマずつ切り替わるデータ入力感（スタッカート感）」へと解体。
5. **子音ハイパス・ブリード（Karl Bartos ハイブリッド手法）**:
   高速摩擦音検出器により、声の子音成分（2.5 kHz 以上）のみを自動抽出し、絶妙な音量で裏にレイヤー。日本語・英語を問わず歌詞の明瞭度を飛躍的に向上。
6. **12-bit DAC クラッシュ & BBD / QS-1 アナログコーラス**:
   初期デジタル回路特有の量子化ノイズ・アナログ飽和と、モノラルなロボット声を左右へ立体的に広げる MN3009 系 BBD ステレオアンサンブル／位相旋回を内蔵。

---

## 2. 動作環境 & インストール手順

### システム要件
- **対応OS**: macOS 12.0 (Monterey) 以降（macOS 13 Ventura, 14 Sonoma, 15 Sequoia 対応）
- **アーキテクチャ**: Apple Silicon (M1/M2/M3/M4) および Intel x86_64（Universal Binary）
- **プラグイン形式**: VST3 (64-bit), Audio Unit (AU v2, `aumf`), Standalone アプリケーション
- **対応DAW**: FL Studio, Logic Pro, Ableton Live, Studio One, Reaper, Cubase 等

### ワンクリック自動インストール
同梱の `install.sh` をターミナルで実行するか、ダブルクリックしてください：
```bash
./install.sh
```
スクリプトが以下のシステム標準フォルダに各ファイルを配置し、macOS の AU キャッシュ（`AudioComponentRegistrar`）を自動更新します：
- **VST3**: `~/Library/Audio/Plug-Ins/VST3/ROBOVOX-64.vst3`
- **AU**: `~/Library/Audio/Plug-Ins/Components/ROBOVOX-64.component`
- **Standalone**: `/Applications/ROBOVOX-64.app`
- **DAWプリセット**: `~/Library/Audio/Presets/Jarvis Lab/ROBOVOX-64/`（全16プリセットの `.aupreset` / `.vstpreset`）

### 手動インストール
各ファイルを上記フォルダへ手動でドラッグ＆ドロップしてコピーしてください。

---

## 3. GUIインターフェース & 操作ガイド

1980年代ドイツ Kling Klang スタジオのカスタムシルバーラック機材を精密にオマージュした、コード描画による高精細 UI です。

![ROBOVOX-64 GUI](images/ui_snapshot.png)

### フロントパネルの構成

1. **PRESET セレクター（上部ヘッダー中央）**:
   - `<` / `>` ステップボタンでワンクリック順送り、または中央の黒色ディスプレイをクリックして階層型ポップアップメニューから **全 16 種類のファクトリープリセット** を即座に切り替え可能。
   - **7色 LED スキーム**: 現在ロードされているプリセットの音響系統を直感的に識別：
     - `エッフェルブルー (Eiffel Blue)`: **Eurodance Vocalist (TD-PSOLA)**（`16: BLUE DA BA DEE`）
     - `トーカーグリーン (Talker Green)`: **DigiTech Talker / LPC-24**（`15: HARDER BETTER TALKER`）
     - `ゴールド (YMO Gold + Crimson Halo)`: **YMO & KORG Formant Synth**（`14: RYDEEN JOA`）
     - `シアン (Cyan)`: **Physical Model Talkbox**（`12: DANCE FLOOR`、`13: COMPUTER LOVE FM`）
     - `ターコイズ (Turquoise)`: **Modern & French-Touch**（`01: STUDIO DEFAULT`、`11: DIGITAL LOVE`）
     - `アンバー (Amber)`: **Vintage Synth & Strings**（`06: APEMAN AMBIENT`、`07: APEMAN VOCODER`、`10: KLING KLANG STRINGS`）
     - `レッド / ルビー (Red / Ruby)`: **Retro Hardware Speech Chip**（`02: ELECTRONIC APEMAN`、`03: APEMAN OPEN`、`04: APEMAN TUBE`、`05: APEMAN GRIT`、`08: ELECTRIC CAFE`、`09: VOTRAX SC-01 RAW`）
   - パラメーター変更時はプリセット名の横に `*` が点灯します。

2. **MODE セクション（左上）**:
   - `AUTO`: 入力された声のピッチをリアルタイム検出してロボットボイス化（鍵盤入力不要）。
   - `MANUAL`: MIDI キーボードやピアノロールのノートでロボット音声の音程・コードを演奏。

3. **CARRIER セレクター & 7-Pill アクティブエンジンモニター（左カラム）**:
   - `<` / `>` ボタンまたはクリックメニューにより、キャリア音源を以下の **8 モード（AUTO ＋ 7 エンジン）** から選択：
     - `AUTO`: プリセットやパラメーター（Character, Formant, Crush）に応じて最適なオシレーター／フィジカルモデルを自律選択・動的ブレンド。
     - `3xOSC`: Karl Bartos / Kraftwerk / Roland VP-330 流の 3x Osc（サブオクターブ＋デチューン・パルス＋倍音リフト）。
     - `CHIP LSI`: Speak & Spell / MacinTalk / Votrax SC-01 直結のグロッタルインパルス波形。
     - `MOOG TB`: Zapp & Roger Troutman 流の Minimoog デュアル・ノコギリ波 VCO + 1.6m ビニールチューブ音響遅延モデル。
     - `DX100 FM`: 1980年代 Yamaha DX100 4-Op FM アルゴリズム 2（Solid Bass）キャリア + 1.6m ビニールチューブ音響遅延モデル。
     - `KORG RES`: 細野晴臣愛機 KORG PS-3100（基板 `KLM-62`）3バンド並列 `HTV P873D` バクトロール＋`LM1458` MFBP フォルマントレゾネーター + Sansui QS-1 風位相旋回モデル。
     - `DIGITECH TALKER`: Daft Punk『HBFS』等に用いられた DigiTech Talker（`ADSP-2186` 24次オールポール LPC `NuVo` 広帯域＋無声歯擦音直接バイパス）。
     - `EURO VOCALIST`: Eiffel 65『Blue (Da Ba Dee)』オマージュの DigiTech MIDI Vocalist / IVL TD-PSOLA 4ボイス音程シフト・Gマイナー階段クオンタイズエンジン。
   - **7-Pill モニター**:
     - ディスプレイ下部に配置された `3X`（ターコイズ）、`CH`（ルビー）、`MG`（アンバー）、`FM`（シアン）、`KG`（YMOゴールド）、`TK`（トーカーグリーン）、`VL`（エッフェルブルー）の 7 つのマイクロピル型インジケーターが、各エンジンのリアルタイム駆動比率を点灯表示します。

4. **CENTRAL TELEMETRY DISPLAY（中央黒色パネル）**:
   - **16-Band LED バーグラフ & Split-Band / Resonator / LPC-24 / TD-PSOLA 表示**:
     - `112 Hz` から `7.6 kHz` までの 16 帯域のエネルギーを 12 段階（上部 3 段はレッド）の LED でリアルタイム表示（ピークホールド機能付き）。
     - **モード別ヘッダー & 境界表示**: トークボックス系（MOOG TB / DX100 FM）稼働時は Band 0〜10（`BAND 1-11: 1.6M TUBE VCA`）と Band 11〜15（`12-16: HF SPLIT`）をシアンの境界線で分割表示。KORG RES 稼働時は `KLM-62 3-RES`（`KLM-62 + QS-1`）、DIGITECH TALKER 稼働時は `LPC-24 NUVO`（`PCM3001E + BYPASS`）、EURO VOCALIST 稼働時は `TD-PSOLA IVL`（`TD-PSOLA + MIDI`）バッジを表示します。
   - **7セグメント・デジタル表示 & Physical Engine Badge**:
     - `NOTE`: 検出された入力音程（例: `f3`）または MANUAL 演奏中のノート名。
     - `HZ`: 入力周波数の実測値（Hz）。
     - **Physical Engine Badge**: 右上に現在稼働中のエンジンバッジ（`[3xOSC]`、`[TMS/SC-01]`、`[MINIMOOG TB]`、`[DX100 4-OP]`、`[KORG RES]`、`[LPC-24 NUVO]`、`[EURO VOCALIST]` 等）をカラー枠付きで表示。
   - **11-LED ステータスマトリクス**:
     - 上段（検出・演奏状態: 4 LED）:
       - `VOICED`（赤）: 有声音（母音等）を検出中に点灯。
       - `UNVOICED`（黄）: 摩擦音・子音（S, T, H 等）を検出中に点灯。
       - `MIDI`（赤）: MIDI ノートメッセージを受信した瞬間に点滅。
       - `FREEZE`（シアン）: サスティンペダル（CC#64）踏み込み中に点灯し、フォルマントスペクトルを固定保持（バーグラフも全帯域シアンに変化、上部に `HOLD: FREEZE` 表示）。
     - 下段（キャリアエンジン状態: 7 LED）:
       - `3xO`（ターコイズ）、`CHIP`（ルビー）、`MOOG`（アンバー）、`DX100`（シアン）、`KORG`（YMOゴールド）、`TALK`（トーカーグリーン）、`VOC`（エッフェルブルー）がそれぞれのエンジン寄与度に応じてリアルタイム点灯。

5. **CHARACTER スイッチ（CARRIER セレクター直下）**:
   - `MODERN`: 澄んだ高精細な PolyBLEP / FM / Moog / KORG レゾネーター / Talker LPC-24 / Euro Vocalist TD-PSOLA + 線形 TPT-SVF ボコーダーサウンド。
   - `RETRO`: Speak & Spell / MacinTalk / Votrax SC-01 直結のグロッタルインパルスまたは 3x Osc キャリア、F1–F3 フォルマント強調、ヴィンテージ DAC 量子化＋アナログ VCA 飽和による硬質なロボットサウンド。

6. **9 つのロータリーノブ（下部）**:
   アルミ削り出しノブ、インジケーターリング、数値表示ディスプレイを配置。

---

### MIDI エクスプレッション対応

ROBOVOX-64 は、リアルタイム歌唱およびキーボード演奏における豊かな表現力を実現するため、標準 MIDI コントローラーメッセージに対応しています：

- **ピッチベンド (PitchBend)**:
  ホイール操作により **±2 半音（±2 st）** のリアルタイム連続ピッチベンドが可能。ボーカルのニュアンスに合わせたポルタメントやベンドを忠実に再現します。
- **モジュレーションホイール (CC#1)**:
  モジュレーションホイールでキャリアオシレーターのビブラート／うねり深さをリアルタイムに変調。
- **サスティンペダル (CC#64 - Formant Freeze)**:
  サスティンペダルを踏み込むと、現在の 16 バンド・フォルマント包絡線レベルが瞬時にフリーズ（固定保持）されます。声が途切れても直前の母音のフォルマント構造を保ったままキーボードで持続音（シンセパッド調ボーカル）を演奏できます。ペダル踏み込み中はテレメトリーディスプレイの `FREEZE` ランプが点灯し、バーグラフが鮮やかなシアン色（`HOLD: FREEZE`）に切り替わります。

---

### 内蔵ファクトリープリセット一覧

全16種類のファクトリープリセットは、オフライン CLI と DAW プラグイン間で共通の純粋 C++20 DSP コアを用い、SHA256 ハッシュレベルでのビット完全一致検証によって音響不変性が保証されています。

| 番号 | プリセット名 | モード / キャラ | キャリア | 特徴・主要パラメーター |
| :---: | :--- | :---: | :---: | :--- |
| **01** | `01: STUDIO DEFAULT` | AUTO / MODERN | AUTO (3xOSC) | 高明瞭度・広帯域バランスの標準ロボットボコーダー（`Robot 80%`, `Q 10.0`, `DataRate 40 Hz`, `Formant 0.0 st`, `Consonant 25%`, `Crush 50%`, `Chorus 30%`, `Output 0.0 dB`） |
| **02** | `02: ELECTRONIC APEMAN` | AUTO / RETRO | AUTO (CHIP) | **【重低音チェスト共鳴＋冷徹機械パルス仕様】** プラスチック管共鳴ゼロ・反響ゼロ。位相ロック・サブチェスト共鳴と 26 Hz S&H ステップ、鮮明な F2/F3 母音輪郭（`Robot 97%`, `Q 6.8`, `DataRate 26 Hz`, `Formant -0.7 st`, `Consonant 40%`, `Crush 22%`, `Chorus 0%`, `Output 0.0 dB`） |
| **03** | `03: APEMAN OPEN (CLASSIC)` | AUTO / RETRO | AUTO (CHIP) | **【Open Direct Bone-Dry Chip 版】** 自然な声道帯域幅・反響ゼロのオープン・ダイレクト音声チップ仕様（`Robot 96%`, `Q 6.2`, `DataRate 28 Hz`, `Formant 0.0 st`, `Consonant 38%`, `Crush 18%`, `Chorus 0%`, `Output +0.5 dB`） |
| **04** | `04: APEMAN TUBE (CLEAN CHIP)` | AUTO / RETRO | AUTO (CHIP) | **【Clean Tube-Resonant Chip 版】** 音割れゼロ・ボンドライの MacinTalk / Speak & Spell LPC 共鳴チップ版（`Robot 96%`, `Q 13.2`, `DataRate 28 Hz`, `Formant +0.7 st`, `Consonant 36%`, `Crush 18%`, `Chorus 0%`, `Output +0.2 dB`） |
| **05** | `05: APEMAN GRIT (CHIP)` | AUTO / RETRO | AUTO (CHIP) | **【Bone-Dry Grit Chip 版】** ロービット音声チップ DAC（`Crush 62%`）・高 Q（`14.4`）・反響ゼロ（`Chorus 0%`）の駆動型 LSI 直結版（`Formant +0.7 st`, `Consonant 38%`, `Output +0.9 dB`） |
| **06** | `06: APEMAN AMBIENT (3xOSC)` | AUTO / RETRO | AUTO (3xOSC) | **【3xOsc Studio 版】** 3x Osc デチューン＋ショート BBD コーラス（`28%`）＋`-1.0 st` チェストレゾナンスのスタジオ・アンビエント版（`Robot 95%`, `Q 11.8`, `DataRate 34 Hz`, `Crush 48%`, `Output +1.4 dB`） |
| **07** | `07: APEMAN VOCODER (MIDI)` | MANUAL / RETRO | AUTO (3xOSC) | 「Electronic Apeman」サビ／和音ボコーダー用。MIDI ノートやコードで 3x Osc キャリアを明瞭にポリフォニック演奏（`Robot 90%`, `Q 10.8`, `DataRate 42 Hz`, `Formant -0.6 st`, `Chorus 36%`, `Output +1.4 dB`） |
| **08** | `08: ELECTRIC CAFE 1986` | AUTO / RETRO | AUTO (CHIP) | Kraftwerk『Electric Cafe』（"Musique Non Stop" / "Boing Boom Tschak"）風のパンチある中域とパーカッシブ子音（`Robot 86%`, `Q 10.6`, `DataRate 48 Hz`, `Formant -0.4 st`, `Consonant 44%`, `Crush 36%`, `Chorus 34%`, `Output +1.4 dB`） |
| **09** | `09: VOTRAX SC-01 RAW` | AUTO / RETRO | AUTO (CHIP) | Kling Klang「Robovox」（Votrax SC-01 音声合成チップ）直結風。`100%` モノトーン、`+1.8 st` 小型スピーカー共鳴、`26 Hz` データレート、`Crush 70%`、`Chorus 0%`（`Output +0.6 dB`） |
| **10** | `10: KLING KLANG STRINGS` | MANUAL / MODERN | AUTO (3xOSC) | Roland VP-330（8'+4' 位相ロック・ストリングス＋MN3004 ステレオアンサンブル）オマージュの滑らかなポリフォニック歌唱ボコーダー（`Robot 80%`, `Q 7.6`, `DataRate 145 Hz`, `Formant +0.2 st`, `Crush 14%`, `Chorus 58%`, `Output +0.6 dB`） |
| **11** | `11: DIGITAL LOVE` | AUTO / MODERN | AUTO (3xOSC) | **【Daft Punk『Discovery』(2001) DigiTech Vocalist 系ボーカル・ボコーダー仕様】** Aメジャー・ダイアトニック・テナー音域クオンタイズ、光沢ある F1–F3 フォルマント（`Robot 55%`, `Q 7.4`, `DataRate 185 Hz`, `Formant +1.1 st`, `Consonant 30%`, `Crush 14%`, `Chorus 52%`, `Output +1.0 dB`） |
| **12** | `12: DANCE FLOOR` | AUTO / MODERN | MOOG TB | **【Zapp & Roger Troutman Minimoog トークボックス仕様】** Minimoog デュアル・ノコギリ波 VCO＋EV 1823M ドライバー＋1.6m ビニールチューブ物理モデル。Dマイナー・ペンタトニックスナップ、ボンドライ・モノ（`Robot 92%`, `Q 11.8`, `DataRate 112 Hz`, `Formant -0.2 st`, `Consonant 42%`, `Crush 28%`, `Chorus 0%`, `Output +0.4 dB`） |
| **13** | `13: COMPUTER LOVE FM` | AUTO / MODERN | DX100 FM | **【Kraftwerk / Zapp Yamaha DX100 4-Op FM トークボックス仕様】** Yamaha DX100 アルゴリズム 2（Solid Bass）結晶パルス＋1.6m ビニールチューブ物理モデル（`Robot 88%`, `Q 13.4`, `DataRate 148 Hz`, `Formant +0.3 st`, `Consonant 38%`, `Crush 20%`, `Chorus 20%`, `Output +0.6 dB`） |
| **14** | `14: RYDEEN JOA` | AUTO / MODERN | KORG RES | **【YMO『Rydeen』(1979) 細野晴臣 KORG PS-3100 フォルマント・クライ仕様】** KORG PS-3100（`KLM-62`）3バンド並列 `HTV P873D` バクトロール＋`LM1458` MFBP レゾネーターによる `[o] -> [a]` 母音掃引（「ホワァー」／「ジョア！」）＋Sansui QS-1 風ステレオ位相旋回（`Robot 86%`, `Q 8.8`, `DataRate 165 Hz`, `Formant +0.4 st`, `Consonant 36%`, `Crush 16%`, `Chorus 56%`, `Output +1.4 dB`） |
| **15** | `15: HARDER BETTER TALKER` | AUTO / MODERN | DIGITECH TALKER | **【Daft Punk『HBFS』(2001) DigiTech Talker 24次 LPC NuVo 仕様】** ネイティブ 44.1/48 kHz 24次オールポール LPC 格子（〜14.5 kHz 広帯域）＋無声歯擦音直接並列バイパスによる硬質明瞭ボコーダー（`Robot 88%`, `Q 10.2`, `DataRate 175 Hz`, `Formant +0.15 st`, `Consonant 34%`, `Crush 18%`, `Chorus 16%`, `Output +0.8 dB`） |
| **16** | `16: BLUE DA BA DEE` | AUTO / MODERN | EURO VOCALIST | **【Eiffel 65『Blue (Da Ba Dee)』(1998) DigiTech MIDI Vocalist / IVL TD-PSOLA 仕様】** G ナチュラルマイナー階段ピッチスナップ（AUTO）／4ボイス MIDI 和音シフト（MANUAL）、320 Hz PLL エポック追跡、235 Hz HPF + 1050/2250 Hz 鼻音プレゼンス＋無声歯擦音バイパス（`Robot 88%`, `Q 11.5`, `DataRate 180 Hz`, `Formant +1.6 st`, `Consonant 42%`, `Crush 16%`, `Chorus 48%`, `Output +4.2 dB`） |

---

### 新音源プリセット詳細解説

#### ■ Preset 12: `12: DANCE FLOOR`
- **音響コンセプト**:
  ファンク界の巨匠 **Roger Troutman（ロジャー・トラウトマン）** が愛用した伝説のトークボックス・セットアップ（Minimoog デュアル・ノコギリ波 VCO ＋ Electro-Voice EV 1823M コンプレッション・ドライバー ＋ 口元まで伸ばした 1.6m ビニールチューブ）を物理音響モデリング。
- **技術的特徴**:
  - **Moog TB フィジカルキャリア**: 喉元ドライバー特有の 1.95 kHz 音響バイトピークと、1.6m ビニールチューブ内の音響遅延（約 4.7 ms）および第1〜第3四分の一波長管共鳴を忠実にシミュレート。
  - **Dマイナー・ペンタトニック・スナップ**: ファンク定番の D-F-G-A-C スケールへの力強いピッチ追従（`Robot 92%`）。
  - **俊敏な顎の開閉追従**: エンベロープ追従レート `112 Hz` と歯擦音ブレンド `42%` により、ロジャー特有の歯切れ良い発音アタックと単語明瞭度を両立。
  - **UREI 1176LN サチュレーション & センター定位**: `Crush 28%` による FET コンプレッサーの倍音密度と、`Chorus 0%` による極太モノラルリード。

| パラメーター | 設定値 | 解説 |
| :--- | :---: | :--- |
| **Mode** | `AUTO` | 入力声のピッチをリアルタイム検出してトークボックス化 |
| **Character** | `MODERN` | 高ダイナミックレンジ物理モデリング処理 |
| **Carrier** | `MOOG TB` | Minimoog VCO + 1.6m ビニールチューブ物理モデル |
| **Robot** | `92 %` | Dマイナー・ペンタトニック音階への強力スナップ |
| **Resonance** | `Q 11.8` | 1.95 kHz ホーン喉元バイトと母音明瞭度を両立する共鳴 |
| **Data Rate** | `112 Hz` | 顎の動きに俊敏に追従するパンチのあるエンベロープ |
| **Formant** | `−0.2 st` | 胸腔共鳴とチューブ共鳴を両立するフォルマント |
| **Consonant** | `42 %` | トークボックスの言葉の聞き取りやすさを高める歯擦音ブレンド |
| **Crush** | `28 %` | UREI 1176LN コンプレッション・サチュレーション |
| **Chorus** | `0 %` | センター定位を際立たせるボンドライ・モノラル |
| **Mix** | `100 %` | 完全ウェット |
| **Output** | `+0.4 dB` | ラウドネス最適化済み出力レベル |

---

#### ■ Preset 13: `13: COMPUTER LOVE FM`
- **音響コンセプト**:
  1980年代中盤に Kraftwerk や Zapp が導入したデジタル FM 音源（Yamaha DX100 4-Op FM）によるトークボックス・サウンドの完全再現。
- **技術的特徴**:
  - **DX100 FM フィジカルキャリア**: 伝説のプリセット「Solid Bass」を再現する **アルゴリズム 2**（2キャリア直並列／オペレーター4自己フィードバック含む 4-Op FM トポロジー）により、倍音豊かで金属的な結晶パルスを合成。1.6m ビニールチューブの管共鳴と合流。
  - **クリスタル・ピッチケイデンス**: `Robot 88%` により、デジタルクォーツのように精緻なピッチ移動。
  - **ガラス質の高 Q フォルマント**: `Q 13.4`、エンベロープ追従 `148 Hz` による超高応答な母音変化。
  - **空気感のあるメタルフォルマント**: `Formant +0.3 st`、`Consonant 38%` による明るく電子的な発音の輪郭。
  - **繊細なステレオアンサンブル**: `Chorus 20%` による上品な広がり。

| パラメーター | 設定値 | 解説 |
| :--- | :---: | :--- |
| **Mode** | `AUTO` | 入力声のピッチをリアルタイム検出して FM トークボックス化 |
| **Character** | `MODERN` | 澄んだ高精細デジタル FM 処理 |
| **Carrier** | `DX100 FM` | Yamaha DX100 4-Op FM (Alg 2 Solid Bass) + 1.6m ビニールチューブ物理モデル |
| **Robot** | `88 %` | 精密なデジタルクォーツ音階ケイデンス |
| **Resonance** | `Q 13.4` | ガラス質の透明感と母音分離を与える高 Q フィルター |
| **Data Rate** | `148 Hz` | FM トランジェントを余すところなく捉える俊敏な追従 |
| **Formant** | `+0.3 st` | 明るくエアリーな金属的フォルマントシフト |
| **Consonant** | `38 %` | 明瞭な電子子音アタックブレンド |
| **Crush** | `20 %` | 80年代アナログミキシングコンソール調サチュレーション |
| **Chorus** | `20 %` | 上品なディメンショナル・ステレオアンサンブル |
| **Mix** | `100 %` | 完全ウェット |
| **Output** | `+0.6 dB` | ラウドネス最適化済み出力レベル |

---

#### ■ Preset 14: `14: RYDEEN JOA`
- **音響コンセプト**:
  1979年発表の **Yellow Magic Orchestra（YMO）『Solid State Survivor』**（Alfa Studio 'A' 録音、Key: Dm / F）収録の名曲『Rydeen（ライディーン）』において、Cメロ間奏（ブラス風シンセセクション）のブレイクで飛び出す印象的な叫び声風シンセ効果音（「ホワァー」、リスナーの間で長年 **「ジョア！」** の愛称で親しまれているフレーズ）をインスパイアした第5エンジン搭載プリセットです。
- **技術的特徴**:
  - **KORG PS-3100 `KLM-62` 3バンド並列 `HTV P873D` バクトロール + `LM1458` MFBP レゾネーター**: 原曲のスタジオ録音では Roland VP-330 ボコーダーによる肉声歌詞ではなく、細野晴臣氏私物のフルポリフォニック・アナログシンセ **KORG PS-3100** に搭載された **3バンド並列アクティブ・バンドパス・レゾネーター（基板 `KLM-62`）** と `GEG`（General Envelope Generator）の手動モジュレーションで作られた効果音とされています。本プリセットは 48音 divide-down ノコギリ波＋32% パルス波を励起源とし、実機採用の **浜松テレビ `HTV P873D`** 非対称 CdS フォトカプラー（立ち上がり約 3.5 ms / 減衰約 42 ms）と **`LM1458` 固定 `Q ≈ 5.3` 多重帰還バンドパス（MFBP）**＋ソフト飽和の応答特性を持つ 3 基の並列 TPT-SVF で母音 `[o]`（`F1≈460 Hz, F2≈880 Hz, F3≈2550 Hz`）から `[a]`（`F1≈820 Hz, F2≈1320 Hz, F3≈2850 Hz`）への劇的なフォルマント掃引を生成します。
  - **ボーカル駆動のハイブリッド「ジョア！」変換**: 任意の声や叫び声（「ジョア！」や歌詞フレーズ）を入力すると、`F3 (174.6 Hz)` 基調の Dm / F メジャースケールロック＋オンセット・ピッチスクープ（`-4.5 st` からの立ち上がり）と `/dz/`（「ジョ」）歯茎硬口蓋破擦音アタックが連動し、誰でも声だけであの象徴的な PS-3100 レゾネーター・クライを演奏できます。
  - **PS-3100 Ensemble + Sansui QS-1 風ステレオ位相旋回**: 3相 LFO BBD アンサンブルに加え、当時の YMO 録音（松武秀樹氏セッティング）で多用された 4ch エンコーダー Sansui QS-1 を彷彿とさせる 90° ヒルベルト風オールパス位相旋回（`Chorus 56%`）により、スピーカーの外側へ飛び出す立体音像を実現しています。
- **史実検証に関する注記（Epistemic Honesty）**:
  - **【未実証】** 1979年 Alfa Studio 'A' セッション時における細野晴臣氏の KORG PS-3100 実機上の正確なノブ目盛り（`fc1, fc2, fc3`, `Intensity`, `GEG`）およびパッチコード配線は即興の手動操作によるものであり、公式パッチシートは現存していません。
  - **【未実証】** 書籍『YMOのONGAKU』所収の 24ch マルチトラックシート実物上の手書きトラック表記原文、ならびに同効果音への KORG MS-20 や KORG Σ（KP-30）のスタジオ併用有無は未実証です。

| パラメーター | 設定値 | 解説 |
| :--- | :---: | :--- |
| **Mode** | `AUTO` | 入力声のピッチと音節包絡から PS-3100 レゾネーター掃引を駆動 |
| **Character** | `MODERN` | 広帯域アナログ・ポリシンセ＆並列レゾネーター処理 |
| **Carrier** | `KORG RES` | KORG PS-3100 `KLM-62` 3バンド並列 `HTV P873D` バクトロール＋`LM1458` MFBP |
| **Robot** | `86 %` | Rydeen（Dm / F メジャー・F3 軸）音階ロック＋GEG オンセットスクープ |
| **Resonance** | `Q 8.8` | 3基の並列レゾネーターピークを鮮やかに際立たせる共鳴度 |
| **Data Rate** | `165 Hz` | `[o] -> [a]`（「ホワァー／ジョア！」）音節掃引に追従する高速包絡 |
| **Formant** | `+0.4 st` | 1979年 Alfa Studio 'A' 風の華やかなレゾネーター・ボイシング |
| **Consonant** | `36 %` | 「Jo-（ジョ）」の歯茎硬口蓋アタックを際立たせる子音ブレンド |
| **Crush** | `16 %` | マルチトラック・アナログテープの温かみある偶数次倍音飽和 |
| **Chorus** | `56 %` | PS-3100 BBD アンサンブル ＋ Sansui QS-1 風ステレオ位相旋回 |
| **Mix** | `100 %` | 完全ウェット |
| **Output** | `+1.4 dB` | ラウドネス最適化済み出力レベル |

---

#### ■ Preset 15: `15: HARDER BETTER TALKER`
- **音響コンセプト**:
  **Daft Punk（ダフト・パンク）**『Discovery』（2001年）の代表曲「Harder, Better, Faster, Stronger」で聴かれるハードウェアユニット **DigiTech Talker（`ADSP-2186` 16-bit DSP）** を再現した第 6 エンジン搭載プリセットです（既存 `11: DIGITAL LOVE` の DigiTech Vocalist 系ボーカルハーモニー路線とは明確に分離された独立モデル）。
- **技術的特徴**:
  - **ネイティブ 44.1/48 kHz 24次オールポール LPC 格子（`NuVo` モード）**: デシメーションを行わないネイティブ帯域上で 24 次の Levinson-Durbin 自己相関・PARCOR 反射係数を動的抽出し、Kelly-Lochbaum 全極格子フィルターで 〜14.5 kHz までの超明瞭フォルマント輪郭を描写。
  - **無声歯擦音直接バイパス（PCM3001E + BYPASS）**: `/s/`, `/sh/`, `/t/` 等の摩擦音検出時に高域成分を並列バイパスし、16-bit 固定小数点 DSP 特有のタイトなアタックと歌詞明瞭度を両立。

| パラメーター | 設定値 | 解説 |
| :--- | :---: | :--- |
| **Mode** | `AUTO` | 入力声のピッチおよび声道包絡をリアルタイム LPC-24 解析 |
| **Character** | `MODERN` | 広帯域 `NuVo` 14.5 kHz リニア特性 |
| **Carrier** | `DIGITECH TALKER` | `ADSP-2186` 24次オールポール LPC 格子＋歯擦音直接バイパス |
| **Robot** | `88 %` | クオンタイズされた硬質ロボティック・ケイデンス |
| **Resonance** | `Q 10.2` | 明瞭なフォルマント定義を保つ標準高 Q 特性 |
| **Data Rate** | `175 Hz` | 高速パーカッシブ子音と韻律に追従する S&H レート |
| **Formant** | `+0.15 st` | スッキリと前に抜けるタイトな French-Touch 声道シフト |
| **Consonant** | `34 %` | 歯擦音バイパスと連携する明瞭なアタックブレンド |
| **Crush** | `18 %` | `PCM3001E` / 16-bit DSP の微細なエッジとコンソール飽和 |
| **Chorus** | `16 %` | わずかな空間奥行きを添えるライト BBD アンサンブル |
| **Mix** | `100 %` | 完全ウェット |
| **Output** | `+0.8 dB` | ラウドネス最適化済み出力レベル |

#### ■ Preset 16: `16: BLUE DA BA DEE`
- **音響コンセプト**:
  1998年イタリア・トリノの Bliss Corporation（**Eiffel 65**）による世界的ユーロダンス大ヒット曲『**Blue (Da Ba Dee)**』の特徴的なボーカル処理を実証解析し、アナログ鋸波ボコーダーではなく **DigiTech MIDI Vocalist / IVL Technologies TD-PSOLA（時間領域ピッチ同期重畳加算）** として再現した専用エンジンです。
- **歴史・実測特性と `【未実証】` の境界**:
  - **実測特性**: Key = G Natural Minor（`G, A, Bb, C, D, Eb, F`）、音符内揺らぎ `±1〜11 cents`・音符間 `3〜7 st / 5 ms` の階段状ハードクオンタイズ、中域集中型スペクトル重心 `1839〜1860 Hz`（`400〜2800 Hz` に `~80〜95%` 集中、`200 Hz` 未満 `<2.1%`、無声歯擦音は明瞭に残存）。
  - **【未実証】**: 1998年 BlissCo スタジオ録音時の DigiTech MIDI Vocalist 正確な実機型番（MV-5 / VHM-5 / Studio Vocalist）、内部プリセット番号、DAW MIDI ルーティング細部および後段卓 EQ の回路定数は一次資料から未確定のため `【未実証】` として明示します。
- **パラメーター構成（`src/dsp/EuroVocalist.h`）**:
  | パラメーター | 設定値 | 設計意図 |
  | :--- | :---: | :--- |
  | **Mode / Character** | `AUTO / MODERN` | モノフォニック歌声を G マイナー音階へ即座に階段スナップ（MIDI 演奏時は `MANUAL` に切替可） |
  | **Carrier** | `EURO VOCALIST` | `TD-PSOLA IVL` 4ボイス・ピッチシフター＋無声歯擦音バイパスを直結 |
  | **Robot** | `88 %` | 高強度 G ナチュラルマイナー・ハードクオンタイズ追従 |
  | **Resonance** | `Q 11.5` | `1050 Hz` / `2250 Hz` サイバーポップ鼻音プレゼンス強調を駆動 |
  | **Data Rate** | `180 Hz` | 階段状ピッチ推移と高速ユーロダンス発音に追従する S&H レート |
  | **Formant** | `+1.6 st` | ユーロダンスらしい前に張り出す明瞭な声道・鼻音シフト |
  | **Consonant** | `42 %` | `"da ba dee"` の子音アタック・歯擦音を損なわない生音並列ブレンド |
  | **Crush** | `16 %` | 90年代後半ハードウェア DSP / DAC の硬質な輪郭 |
  | **Chorus** | `48 %` | フックに広がりを与える MN3009 BBD ステレオアンサンブル |
  | **Mix / Output** | `100 % / +4.2 dB` | マスタリング済み出力トリム |

---

### UI モード・スナップショット集

#### 1. Modern Mode (Studio Default / Preset 01)
澄んだ高精細な PolyBLEP キャリアと線形 TPT-SVF フィルターによる現代標準ロボットボイス。  
![Studio Default](images/ui_snapshot.png)

#### 2. Retro Mode (Electronic Apeman / Preset 02)
Karl Bartos オマージュ。重低音チェスト共鳴と狭パルス波・ヴィンテージ DAC 量子化による冷徹な機械感。  
![Electronic Apeman](images/ui_snapshot_retro.png)

#### 3. Manual Mode (Kling Klang Strings / Preset 10)
外部 MIDI キーボードでポリフォニック演奏される、Roland VP-330 風の温かいアンサンブル・ボコーダー。  
![Manual Mode](images/ui_snapshot_manual.png)

#### 4. French-Touch Mode (Digital Love / Preset 11)
Daft Punk『Discovery』歌うボコーダー仕様。Aメジャー・テナー音域クオンタイズと艶やかなコーラス。  
![Digital Love](images/ui_snapshot_digital_love.png)

#### 5. Physical Talkbox (Dance Floor / Preset 12)
Zapp & Roger Troutman Minimoog VCO + 1.6m ビニールチューブ・トークボックス。Split-Band 励起表示。  
![Dance Floor](images/ui_snapshot_dance_floor.png)

#### 6. FM Physical Talkbox (Computer Love FM / Preset 13)
Kraftwerk / Zapp Yamaha DX100 4-Op FM (Alg 2) + 1.6m ビニールチューブ・トークボックス。ガラス質の結晶倍音。  
![Computer Love FM](images/ui_snapshot_computer_love.png)

#### 7. KORG Formant Resonator (Rydeen Joa / Preset 14)
YMO『Rydeen』オマージュ。KORG PS-3100 `KLM-62` 3バンド並列 `HTV P873D` バクトロール・レゾネーターと YMO ゴールド・テレメトリー表示。  
![Rydeen Joa](images/ui_snapshot_rydeen_joa.png)

#### 8. DigiTech Talker LPC-24 NuVo (Harder Better Talker / Preset 15)
Daft Punk『HBFS』オマージュ。24次 LPC 格子広帯域モードとトーカーグリーン `LPC-24 NUVO` テレメトリーおよび `TK` ピル表示。  
![Harder Better Talker](images/ui_snapshot_harder_better.png)

#### 9. Eurodance TD-PSOLA Vocalist (Blue Da Ba Dee / Preset 16)
Eiffel 65『Blue (Da Ba Dee)』オマージュ。IVL TD-PSOLA エンジン・エッフェルブルー `TD-PSOLA IVL` / `[EURO VOCALIST]` 表示および `VL` ピル / `VOC` LED 点灯。  
![Blue Da Ba Dee](images/ui_snapshot_blue_da_ba_dee.png)

---

## 4. パラメーター詳細リファレンス

| パラメーター名 | 範囲 | 既定値 | 詳細解説 |
| :--- | :---: | :---: | :--- |
| **CARRIER** | AUTO, 3xOSC, CHIP LSI, MOOG TB, DX100 FM, KORG RES, DIGITECH TALKER, EURO VOCALIST | AUTO | **キャリアオシレーター／物理モデル選択**。<br>・`AUTO`: パラメーターに応じて最適な音源を自律ブレンド。<br>・`3xOSC`: 3重発振パルス/ノコギリ波キャリア。<br>・`CHIP LSI`: Speak & Spell / Votrax 直結グロッタルインパルス。<br>・`MOOG TB`: Minimoog VCO + EV 1823M + 1.6m ビニールチューブ物理モデル。<br>・`DX100 FM`: Yamaha DX100 4-Op FM (Alg 2) + 1.6m ビニールチューブ物理モデル。<br>・`KORG RES`: KORG PS-3100 `KLM-62` 3バンド並列 `HTV P873D` + `LM1458` MFBP レゾネーター。<br>・`DIGITECH TALKER`: `ADSP-2186` 24次オールポール LPC `NuVo` 広帯域＋歯擦音バイパス。<br>・`EURO VOCALIST`: Eiffel 65 オマージュの IVL TD-PSOLA 4ボイス音程シフト＋Gマイナー階段クオンタイズ。 |
| **CHARACTER** | MODERN / RETRO | MODERN | **音響キャラクター切替**。<br>・`MODERN`: 澄んだ PolyBLEP / FM / Moog / KORG レゾネーター / Talker LPC-24 / Euro Vocalist TD-PSOLA と線形 TPT-SVF フィルター。<br>・`RETRO`: Karl Bartos / Votrax SC-01 オマージュ。F1〜F3 フォルマント強調、10.5〜12bit DAC 量子化＋アナログ VCA 飽和。 |
| **MODE** | AUTO / MANUAL | AUTO | **動作モード切替**。<br>・`AUTO`: 声の抑揚に追従、またはロボット平坦化。<br>・`MANUAL`: 外部 MIDI ノートでメロディや和音を歌わせる。 |
| **ROBOT** | 0 % 〜 100 % | 80 % | **ロボット度（AUTO モード専用）**。<br>・`0%`: 原曲のピッチに連続追従。<br>・`50%`: 平均律半音グリッドへ厳密クオンタイズ。<br>・`100%`: C3（130.8 Hz）の完全モノトーンへ固定。 |
| **RESONANCE** | Q 3.0 〜 18.0 | Q 10.0 | **フィルター共鳴度（鋭さ）**。<br>値を上げると各バンドが鋭くピークを持ち、冷たく金属的・プラスチック的なクラフトワーク特有の響きになります。内部で音量自動補正されるため、Q を上げても音割れしません。 |
| **DATA RATE** | 10 〜 200 Hz | 40 Hz | **音素切り替えステップ速度（S&H レート）**。<br>・`10〜50 Hz`: 1音節ごとにカクカクと切り替わるデータ入力感。<br>・`195 Hz 以上`: S&H をバイパスし、滑らかな現代的ボコーダーサウンド。 |
| **FORMANT** | −12 〜 +12 st | 0.0 st | **声質（フォルマント周波数）シフト**。<br>・マイナス方向: 胸腔の響く太く威厳のあるアンドロイド声。<br>・プラス方向: 小型スピーカーから鳴るような小型ロボット声や、明るく華やかなレゾネーター声。 |
| **CONSONANT** | 0 % 〜 100 % | 25 % | **子音生音ブレンド量（ハイブリッド度）**。<br>摩擦音（S, T, K, P, H, J）検出時のみ、原音の 2.5 kHz 以上をソフトリミッター付きでミックスして歌詞の輪郭を際立たせます。 |
| **CRUSH** | 0 % 〜 100 % | 50 % | **ビットクラッシュ度**。<br>MODERN 時は 12-bit DAC クラッシュ／偶数次テープ飽和、RETRO 時はアナログ VCA 飽和＋10.5〜12bit / 19〜28kHz ヴィンテージ DAC 量子化を駆動。 |
| **CHORUS** | 0 % 〜 100 % | 30 % | **BBD アナログ調ステレオコーラス / QS-1 位相旋回**。<br>モノラルな電子音声をショートディレイや 90° オールパス位相旋回で左右へ広げます。トークボックスプリセット（`0%`）では完全モノラルになります。 |
| **MIX** | 0 % 〜 100 % | 100 % | **Dry / Wet バランス**。<br>100% で純粋なボコーダー＋子音出力。85〜92% にすると原音（機械音声や声の芯）がわずかにブレンドされ、バルトス流のハイブリッドな発音の芯が強調されます。 |
| **OUTPUT** | −24 〜 +12 dB | 0.0 dB | **マスター最終出力ゲイン**。<br>後段に `tanh` によるアナログ調ソフトクリッパーを備えており、突発的な大音量でもデジタルクリップしません。 |

---

## 5. DAW別セットアップガイド

### FL Studio

#### ■ AUTO モード（最も手軽に使う場合）
1. ボーカル録音トラック（またはマイク入力チャンネル）のミキサーインサートを開きます。
2. エフェクトスロットに **ROBOVOX-64**（VST3）をインサートします。
3. プラグインの左上が **`AUTO`** になっていることを確認して再生します。声の音程に応じて自動でロボット声が生成されます。

#### ■ MANUAL モード（ピアノロールでメロディや和音を歌わせる場合）
1. ボーカルのミキサーインサートに **ROBOVOX-64**（VST3）をインサートし、画面左上を **`MANUAL`** に切り替えます。
2. プラグイン画面左上の **歯車アイコン（Plugin settings）** をクリックし、**「Processing」** タブを開きます。
3. **MIDI** セクションの **「Input port」** に任意の番号（例: `1`）を設定します。
4. FL Studio の **Channel Rack** で「＋」を押し、**「MIDI Out」** を追加します。
5. 追加した MIDI Out の **Port** を先ほどと同じ番号（例: `1`）に設定します。
6. MIDI Out のピアノロールにメロディやコード（最大8音ポリフォニック対応）を打ち込んで再生すると、ボーカルのタイミングに合わせて指定した音程でロボットが歌います。

---

### Logic Pro

1. オーディオトラックにボーカル音声を用意します。
2. **Audio Units -> Jarvis Lab -> ROBOVOX-64** をインサートします。
3. **AUTO モード**: そのまま再生するだけで機能します。
4. **MANUAL モード**: 
   - ソフトウェア音源トラックを作成し、音源として「AU MIDI-controlled Effects -> Jarvis Lab -> ROBOVOX-64」を選択します。
   - プラグインウィンドウ右上の「Side Chain」でボーカルトラックを指定します。
   - ソフトウェア音源トラックのピアノロールでノートを演奏します。

---

### Ableton Live / Reaper

- **AUTO モード**: ボーカルトラックのエフェクトラックに VST3 を挿入するだけで完了です。
- **MANUAL モード**: 
  - 新規 MIDI トラックを作成し、MIDI トラックの「MIDI To」出力先を「ボーカルトラック（ROBOVOX-64）」にルーティングします。

---

## 6. レイテンシ & PDC（プラグイン遅延補正）

ROBOVOX-64 は、高精度なピッチ検出（YIN）と摩擦音検出の結果をオーディオ本体とミリ秒単位で完全に一致させるため、内部で **ルックアヘッド（先読み）遅延補正** を行っています：

- **44.1 kHz**: 1,632 サンプル（約 37.0 ms）
- **48.0 kHz**: 1,696 サンプル（約 35.3 ms）
- **96.0 kHz**: 3,392 サンプル（約 35.3 ms）

この遅延値はプラグインから DAW のホストへ自動報告されます。FL Studio、Logic、Ableton 等の現代的な DAW では、**PDC（Plugin Delay Compensation: 自動遅延補正）** によりオケとボーカルの発音タイミングが自動的に完全に同期します。  
※ダイレクトモニタリング（録音中のリアルタイム歌唱）時は約35msの遅延を感じるため、録音済みのボーカル素材に対して適用することを推奨します。

---

## 7. オフライン高精度レンダラー (CLI)

ROBOVOX-64 には、DAW を起動せずにターミナルからバッチ処理や高精度レンダリングが可能なコマンドラインツール `robovox_cli` が同梱されています。

### 主なコマンド例

```bash
# バージョン表示 (v1.1.0)
robovox_cli --version

# 全16ファクトリープリセット一覧表示
robovox_cli --presets

# プリセット適用オフラインレンダリング（Blue Da Ba Dee / Harder Better Talker / Rydeen Joa / Dance Floor / Computer Love / Digital Love / Electronic Apeman）
robovox_cli --in vocal.wav --out robot_blue65.wav --preset blue_da_ba_dee --normalize-input -12
robovox_cli --in vocal.wav --out robot_harder_better.wav --preset harder_better --normalize-input -12
robovox_cli --in vocal.wav --out robot_rydeen_joa.wav --preset rydeen_joa --normalize-input -12
robovox_cli --in vocal.wav --out robot_dance_floor.wav --preset dance_floor --normalize-input -12
robovox_cli --in vocal.wav --out robot_computer_love.wav --preset computer_love --normalize-input -12
robovox_cli --in vocal.wav --out robot_digital_love.wav --preset digital_love --normalize-input -12
robovox_cli --in vocal.wav --out robot_apeman.wav --preset apeman --normalize-input -12

# AUTO モード（Euro Vocalist TD-PSOLA Gマイナー階段クオンタイズ固定）
robovox_cli --in vocal.wav --out robot_vocalist.wav --carrier vocalist --robot 0.88

# AUTO モード（DigiTech Talker 24次 LPC NuVo 固定）
robovox_cli --in vocal.wav --out robot_talker.wav --carrier talker --robot 0.88

# AUTO モード（KORG PS-3100 3バンド・フォルマントレゾネーター固定）
robovox_cli --in vocal.wav --out robot_korg.wav --carrier korg --robot 0.86

# AUTO モード（Minimoog トークボックスキャリア固定）
robovox_cli --in vocal.wav --out robot_moog.wav --carrier moog --robot 0.92

# AUTO モード（Yamaha DX100 4-Op FM トークボックスキャリア固定）
robovox_cli --in vocal.wav --out robot_dx100.wav --carrier dx100 --robot 0.88

# MANUAL モード（Fマイナー和音指定）
robovox_cli --in vocal.wav --out robot_chord.wav --mode manual --chord Fm
```

---

## 8. トラブルシューティング / Q&A

### Q1. MANUAL モードで鍵盤を押しても音が出ない／声が出ない
- **A**: MANUAL モードでは、**「ボーカル入力があること」** と **「MIDI ノートが押されていること」** の両方が揃ったときのみボコーダーが発振します（声が途切れている無音区間では MIDI ノートを鳴らしてもノイズ漏れを防ぐため無音になります）。
- また、DAW 側の MIDI ポートルーティングが正しく設定されているか（FL Studio の Wrapper 設定など）をご確認ください。MIDI 受信時はディスプレイ下の `MIDI` ランプが点滅します。

### Q2. 歌詞が聞き取りにくい
- **A**: `CONSONANT`（子音生音ブレンド）ノブを `35%〜45%` 付近まで少し上げてください。「S」「T」「K」等の摩擦音・破裂音の生音が強調され、一気に言葉の輪郭が際立ちます。

### Q3. より「クラフトワーク」らしい硬く冷たい音にするには？
- **A**: 
  1. `RESONANCE` を `Q 12.0 〜 14.0` まで上げる（金属的なレゾナンス強調）。
  2. `DATA RATE` を `26 〜 40 Hz` に設定する（1音ごとのステップ感を強調）。
  3. `CRUSH` を `50% 〜 65%` に設定する（80年代 12-bit DAC の荒さを付加）。

### Q4. サスティンペダル（CC#64）でフリーズした音が解除されない
- **A**: サスティンペダルを離す（CC#64 値 < 64）とフリーズは自動解除されます。また、DAW の再生停止時や All Sound Off 受信時にも安全にフリーズが解除されます。

---

*ROBOVOX-64 is developed with passion by Jarvis Lab.*
