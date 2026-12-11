# ROBOVOX-64 「Electronic Ape Man」全15プリセット聴感比較デモ タイムテーブル

- **入力フレーズ**: `"Electronic Ape Man."` (Samantha 音声, 48,000 Hz / Mono) ＋ プリセット14専用 `"ジョア！ / Joa!"`
- **解説ナレーション**: Kyoko (日本語, スタジオ均一ラウドネス RMS: -18.0 dBFS)
- **マスター音源ファイル**: `demo_audio/robovox_apeman_showcase_all_presets.wav`
- **ライディーン「ジョア！」単体ファイル**: `demo_audio/apeman_showcase/rydeen_joa_shout.wav`
- **総再生時間**: `04:30.79` (270.79 秒)
- **音響スペック**: 48,000 Hz / 16-bit Stereo PCM (Peak: -1.50 dBFS, RMS: -18.50 dBFS)
- **マスタリング設計**: ナレーションとボコーダー実演、および全15プリセット間の音量をRMS -18.0 dBFS（True Peak <= -1.5 dBFS）で厳密に均一化。音量ショック・耳への急峻な負担を完全に排除。
- **無音分離設計**: アナウンスとロボット実演の間に 0.8秒、各プリセット間に 1.0秒の完全無音を挿入。**重なり・ハウリング・音響汚染は 100% ゼロ**。

## タイムテーブル一覧

| # | プリセット正式名称 | 識別子 | 日本語解説開始 | ロボット実演開始 | 実演終了 | 個別試聴ファイル | ロボット単体音源 | 音響特性サマリー |
| :-: | :--- | :--- | :-: | :-: | :-: | :---: | :---: | :--- |
| **01** | **01: STUDIO DEFAULT** | `default` | `00:00.50` | `00:16.47` | `00:18.25` | [`preset_01_default.wav`](demo_audio/apeman_showcase/preset_01_default.wav) | [`vocoder_01_default.wav`](demo_audio/apeman_showcase/vocoder_01_default.wav) | 現代的でクリアな標準16バンド・ボコーダー。自然なピッチ追従と高い母音明瞭度。 |
| **02** | **02: ELECTRONIC APEMAN** | `apeman` | `00:19.25` | `00:36.79` | `00:38.57` | [`preset_02_apeman.wav`](demo_audio/apeman_showcase/preset_02_apeman.wav) | [`vocoder_02_apeman.wav`](demo_audio/apeman_showcase/vocoder_02_apeman.wav) | Karl Bartos 決定版チューニング。重低音チェスト共鳴、狭パルス、完全ドライな機械音。 |
| **03** | **03: APEMAN OPEN (CLASSIC)** | `apeman_open` | `00:39.57` | `00:53.96` | `00:55.73` | [`preset_03_apeman_open.wav`](demo_audio/apeman_showcase/preset_03_apeman_open.wav) | [`vocoder_03_apeman_open.wav`](demo_audio/apeman_showcase/vocoder_03_apeman_open.wav) | 開放された声道によるダイレクトなスピーチチップ音。初期デジタルの冷たい輝き。 |
| **04** | **04: APEMAN TUBE (CLEAN CHIP)** | `apeman_tube` | `00:56.73` | `01:09.97` | `01:11.75` | [`preset_04_apeman_tube.wav`](demo_audio/apeman_showcase/preset_04_apeman_tube.wav) | [`vocoder_04_apeman_tube.wav`](demo_audio/apeman_showcase/vocoder_04_apeman_tube.wav) | クリーンな音声チップに管内共鳴を付加した温かみのあるプラスチックチューブ響き。 |
| **05** | **05: APEMAN GRIT (CHIP)** | `apeman_grit` | `01:12.75` | `01:25.14` | `01:26.92` | [`preset_05_apeman_grit.wav`](demo_audio/apeman_showcase/preset_05_apeman_grit.wav) | [`vocoder_05_apeman_grit.wav`](demo_audio/apeman_showcase/vocoder_05_apeman_grit.wav) | 12-bit DACクラッシュとVCAサチュレーションによる、ダーティで攻撃的なヴィンテージ音。 |
| **06** | **06: APEMAN AMBIENT (3xOSC)** | `apeman_ambient` | `01:27.92` | `01:41.19` | `01:42.97` | [`preset_06_apeman_ambient.wav`](demo_audio/apeman_showcase/preset_06_apeman_ambient.wav) | [`vocoder_06_apeman_ambient.wav`](demo_audio/apeman_showcase/vocoder_06_apeman_ambient.wav) | 3基のデチューン・オシレーターとBBDアナログコーラスによる、ワイドな空間アンビエント。 |
| **07** | **07: APEMAN VOCODER (MIDI)** | `apeman_midi` | `01:43.97` | `01:57.03` | `01:58.81` | [`preset_07_apeman_midi.wav`](demo_audio/apeman_showcase/preset_07_apeman_midi.wav) | [`vocoder_07_apeman_midi.wav`](demo_audio/apeman_showcase/vocoder_07_apeman_midi.wav) | MIDI和音・単音演奏対応のヴィンテージ3xOscポリフォニック・ボコーダー。 |
| **08** | **08: ELECTRIC CAFE 1986** | `electric_cafe` | `01:59.81` | `02:14.55` | `02:16.33` | [`preset_08_electric_cafe.wav`](demo_audio/apeman_showcase/preset_08_electric_cafe.wav) | [`vocoder_08_electric_cafe.wav`](demo_audio/apeman_showcase/vocoder_08_electric_cafe.wav) | Kraftwerk 1986年『Electric Cafe』の鋭い中域と無機質なコンピューター音声。 |
| **09** | **09: VOTRAX SC-01 RAW** | `votrax_raw` | `02:17.33` | `02:32.33` | `02:34.11` | [`preset_09_votrax_raw.wav`](demo_audio/apeman_showcase/preset_09_votrax_raw.wav) | [`vocoder_09_votrax_raw.wav`](demo_audio/apeman_showcase/vocoder_09_votrax_raw.wav) | 完全100%モノトーン音素合成。強烈な12-bit DACバズと金属的レゾナンス。 |
| **10** | **10: KLING KLANG STRINGS** | `kling_klang` | `02:35.11` | `02:47.82` | `02:49.60` | [`preset_10_kling_klang.wav`](demo_audio/apeman_showcase/preset_10_kling_klang.wav) | [`vocoder_10_kling_klang.wav`](demo_audio/apeman_showcase/vocoder_10_kling_klang.wav) | ストリングス風キャリアに深いアンサンブルコーラスを重ねた幻想的サウンド。 |
| **11** | **11: DIGITAL LOVE** | `digital_love` | `02:50.60` | `03:04.80` | `03:06.58` | [`preset_11_digital_love.wav`](demo_audio/apeman_showcase/preset_11_digital_love.wav) | [`vocoder_11_digital_love.wav`](demo_audio/apeman_showcase/vocoder_11_digital_love.wav) | Daft Punk『Digital Love』(2001) トークボックス。Aメジャー・クオンタイズと光沢フォルマント。 |
| **12** | **12: DANCE FLOOR** | `dance_floor` | `03:07.58` | `03:22.47` | `03:24.25` | [`preset_12_dance_floor.wav`](demo_audio/apeman_showcase/preset_12_dance_floor.wav) | [`vocoder_12_dance_floor.wav`](demo_audio/apeman_showcase/vocoder_12_dance_floor.wav) | MinimoogデュアルVCO＋1.6mビニールチューブ共鳴。Dマイナー・ペンタトニックの喉元バイト。 |
| **13** | **13: COMPUTER LOVE FM** | `computer_love` | `03:25.25` | `03:40.26` | `03:42.04` | [`preset_13_computer_love.wav`](demo_audio/apeman_showcase/preset_13_computer_love.wav) | [`vocoder_13_computer_love.wav`](demo_audio/apeman_showcase/vocoder_13_computer_love.wav) | Yamaha DX100 4-Op FM（Solid Bass）＋1.6mビニールチューブ共鳴のクリスタル結晶サウンド。 |
| **14** | **14: RYDEEN JOA** | `rydeen_joa` | `03:43.04` | `04:02.45` | `04:06.72` | [`preset_14_rydeen_joa.wav`](demo_audio/apeman_showcase/preset_14_rydeen_joa.wav) | [`vocoder_14_rydeen_joa.wav`](demo_audio/apeman_showcase/vocoder_14_rydeen_joa.wav) | 細野晴臣氏所有 KORG PS-3100（KLM-62 3バンド並列バクトロール共鳴器）＋[o]→[a]フォルマントスイープ。 |
| **15** | **15: HARDER BETTER TALKER** | `harder_better` | `04:07.72` | `04:28.01` | `04:29.79` | [`preset_15_harder_better.wav`](demo_audio/apeman_showcase/preset_15_harder_better.wav) | [`vocoder_15_harder_better.wav`](demo_audio/apeman_showcase/vocoder_15_harder_better.wav) | Daft Punk『HBFS』(2001) DigiTech Talker（ADSP-2186 24次 LPC NuVo、14.5 kHz 広帯域＋無声歯擦音バイパス）。 |

## 各プリセットの日本語解説テキスト

### 01: STUDIO DEFAULT (`default`)
- **日本語説明**: 「プリセット1、スタジオ・デフォルト。現代的で透明感のある標準16バンド・ボコーダーです。自然なピッチ追従とクリアな母音明瞭度で、あらゆる楽曲に馴染むバランスの良いサウンドです。」
- **音響特性**: 現代的でクリアな標準16バンド・ボコーダー。自然なピッチ追従と高い母音明瞭度。
- **個別音源 (解説＋実演)**: `demo_audio/apeman_showcase/preset_01_default.wav`
- **ロボット実演単体**: `demo_audio/apeman_showcase/vocoder_01_default.wav`

### 02: ELECTRONIC APEMAN (`apeman`)
- **日本語説明**: 「プリセット2、エレクトロニック・エイプマン。カール・バルトスの代表曲を忠実に再現した決定版チューニングです。重低音チェスト共鳴と冷徹な機械パルスによる、完全ドライなヴィンテージ・スピーチチップ音です。」
- **音響特性**: Karl Bartos 決定版チューニング。重低音チェスト共鳴、狭パルス、完全ドライな機械音。
- **個別音源 (解説＋実演)**: `demo_audio/apeman_showcase/preset_02_apeman.wav`
- **ロボット実演単体**: `demo_audio/apeman_showcase/vocoder_02_apeman.wav`

### 03: APEMAN OPEN (CLASSIC) (`apeman_open`)
- **日本語説明**: 「プリセット3、エイプマン・オープン。初期デジタル特有の冷たい輝きを持つ、開放されたダイレクトなスピーチチップ音です。音割れのない明瞭な子音発音を備えています。」
- **音響特性**: 開放された声道によるダイレクトなスピーチチップ音。初期デジタルの冷たい輝き。
- **個別音源 (解説＋実演)**: `demo_audio/apeman_showcase/preset_03_apeman_open.wav`
- **ロボット実演単体**: `demo_audio/apeman_showcase/vocoder_03_apeman_open.wav`

### 04: APEMAN TUBE (CLEAN CHIP) (`apeman_tube`)
- **日本語説明**: 「プリセット4、エイプマン・チューブ。クリーンな音声合成チップに、プラスチックチューブの管内共鳴を付加しました。温かみのあるアコースティックな響きが特徴です。」
- **音響特性**: クリーンな音声チップに管内共鳴を付加した温かみのあるプラスチックチューブ響き。
- **個別音源 (解説＋実演)**: `demo_audio/apeman_showcase/preset_04_apeman_tube.wav`
- **ロボット実演単体**: `demo_audio/apeman_showcase/vocoder_04_apeman_tube.wav`

### 05: APEMAN GRIT (CHIP) (`apeman_grit`)
- **日本語説明**: 「プリセット5、エイプマン・グリット。12ビットDACビットクラッシュとアナログVCAの飽和感を強調した、荒々しく攻撃的なヴィンテージ・チップサウンドです。」
- **音響特性**: 12-bit DACクラッシュとVCAサチュレーションによる、ダーティで攻撃的なヴィンテージ音。
- **個別音源 (解説＋実演)**: `demo_audio/apeman_showcase/preset_05_apeman_grit.wav`
- **ロボット実演単体**: `demo_audio/apeman_showcase/vocoder_05_apeman_grit.wav`

### 06: APEMAN AMBIENT (3xOSC) (`apeman_ambient`)
- **日本語説明**: 「プリセット6、エイプマン・アンビエント。3基のデチューン・オシレーターと左右に広がるBBDアナログコーラスによる、空間的でリッチなスタジオ・アンビエントです。」
- **音響特性**: 3基のデチューン・オシレーターとBBDアナログコーラスによる、ワイドな空間アンビエント。
- **個別音源 (解説＋実演)**: `demo_audio/apeman_showcase/preset_06_apeman_ambient.wav`
- **ロボット実演単体**: `demo_audio/apeman_showcase/vocoder_06_apeman_ambient.wav`

### 07: APEMAN VOCODER (MIDI) (`apeman_midi`)
- **日本語説明**: 「プリセット7、エイプマン・ボコーダー・MIDI。表情豊かなピッチベンド追従と高い音楽性を備え、シンセリードや歌唱演奏に最適な和音ボコーダーです。」
- **音響特性**: MIDI和音・単音演奏対応のヴィンテージ3xOscポリフォニック・ボコーダー。
- **個別音源 (解説＋実演)**: `demo_audio/apeman_showcase/preset_07_apeman_midi.wav`
- **ロボット実演単体**: `demo_audio/apeman_showcase/vocoder_07_apeman_midi.wav`

### 08: ELECTRIC CAFE 1986 (`electric_cafe`)
- **日本語説明**: 「プリセット8、エレクトリック・カフェ 1986。クラフトワーク1986年の名盤を象徴する、鋭い中域と無機質でリズミカルなコンピューターボイスです。」
- **音響特性**: Kraftwerk 1986年『Electric Cafe』の鋭い中域と無機質なコンピューター音声。
- **個別音源 (解説＋実演)**: `demo_audio/apeman_showcase/preset_08_electric_cafe.wav`
- **ロボット実演単体**: `demo_audio/apeman_showcase/vocoder_08_electric_cafe.wav`

### 09: VOTRAX SC-01 RAW (`votrax_raw`)
- **日本語説明**: 「プリセット9、ヴォトラックス・エスシー01・ロー。初期音声合成チップ直結の、完全モノトーンな音素合成サウンドです。強烈なバズ音と金属的レゾナンスが響きます。」
- **音響特性**: 完全100%モノトーン音素合成。強烈な12-bit DACバズと金属的レゾナンス。
- **個別音源 (解説＋実演)**: `demo_audio/apeman_showcase/preset_09_votrax_raw.wav`
- **ロボット実演単体**: `demo_audio/apeman_showcase/vocoder_09_votrax_raw.wav`

### 10: KLING KLANG STRINGS (`kling_klang`)
- **日本語説明**: 「プリセット10、クリング・クラング・ストリングス。重厚なストリングス風キャリアに深いステレオコーラスを重ねた、幻想的で広大なボコーダー・アンサンブルです。」
- **音響特性**: ストリングス風キャリアに深いアンサンブルコーラスを重ねた幻想的サウンド。
- **個別音源 (解説＋実演)**: `demo_audio/apeman_showcase/preset_10_kling_klang.wav`
- **ロボット実演単体**: `demo_audio/apeman_showcase/vocoder_10_kling_klang.wav`

### 11: DIGITAL LOVE (`digital_love`)
- **日本語説明**: 「プリセット11、デジタル・ラブ。ダフト・パンクの名曲を再現した、歌うトークボックス・ボコーダーです。Aメジャーの明るいピッチスナップと、光沢あるフォルマントが特徴です。」
- **音響特性**: Daft Punk『Digital Love』(2001) トークボックス。Aメジャー・クオンタイズと光沢フォルマント。
- **個別音源 (解説＋実演)**: `demo_audio/apeman_showcase/preset_11_digital_love.wav`
- **ロボット実演単体**: `demo_audio/apeman_showcase/vocoder_11_digital_love.wav`

### 12: DANCE FLOOR (`dance_floor`)
- **日本語説明**: 「プリセット12、ダンス・フロア。ザップ＆ロジャー・トラウトマンの代名詞、ミニモーグとビニールチューブによるフィジカルモデリング・トークボックスです。力強い喉元バイトが炸裂します。」
- **音響特性**: MinimoogデュアルVCO＋1.6mビニールチューブ共鳴。Dマイナー・ペンタトニックの喉元バイト。
- **個別音源 (解説＋実演)**: `demo_audio/apeman_showcase/preset_12_dance_floor.wav`
- **ロボット実演単体**: `demo_audio/apeman_showcase/vocoder_12_dance_floor.wav`

### 13: COMPUTER LOVE FM (`computer_love`)
- **日本語説明**: 「プリセット13、コンピューター・ラブ・エフエム。ヤマハDX100の4オペレーターFM音源とビニールチューブ共鳴を融合した、ガラスのように透明で煌びやかな結晶サウンドです。」
- **音響特性**: Yamaha DX100 4-Op FM（Solid Bass）＋1.6mビニールチューブ共鳴のクリスタル結晶サウンド。
- **個別音源 (解説＋実演)**: `demo_audio/apeman_showcase/preset_13_computer_love.wav`
- **ロボット実演単体**: `demo_audio/apeman_showcase/vocoder_13_computer_love.wav`

### 14: RYDEEN JOA (`rydeen_joa`)
- **日本語説明**: 「プリセット14、ライディーン・ジョア。YMOの名曲『ライディーン』中間部の象徴的な掛け声を再現した、コルグ PS-3100 3バンド・バクトロール共鳴フィルター・モードです。エレクトロニック・エイプマンに続き、ジョアの掛け声も実演します。」
- **音響特性**: 細野晴臣氏所有 KORG PS-3100（KLM-62 3バンド並列バクトロール共鳴器）＋[o]→[a]フォルマントスイープ。
- **個別音源 (解説＋実演)**: `demo_audio/apeman_showcase/preset_14_rydeen_joa.wav`
- **ロボット実演単体**: `demo_audio/apeman_showcase/vocoder_14_rydeen_joa.wav`
- **「ジョア！」専用実演音源**: `demo_audio/apeman_showcase/rydeen_joa_shout.wav`

### 15: HARDER BETTER TALKER (`harder_better`)
- **日本語説明**: 「プリセット15、ハーダー・ベター・トーカー。ダフト・パンクのハードウェア、デジテック・トーカーを再現した、24次LPCオールポール格子・広帯域ヌヴォ・モードです。14.5キロヘルツまでの澄んだ高域と明瞭な歯擦音バイパスを備えています。」
- **音響特性**: Daft Punk『HBFS』(2001) DigiTech Talker（ADSP-2186 24次 LPC NuVo、14.5 kHz 広帯域＋無声歯擦音バイパス）。
- **個別音源 (解説＋実演)**: `demo_audio/apeman_showcase/preset_15_harder_better.wav`
- **ロボット実演単体**: `demo_audio/apeman_showcase/vocoder_15_harder_better.wav`

## 視聴・再生コマンド例

```bash
# 全15プリセット通し再生
python3 scripts/play_apeman_showcase.py

# 個別プリセット再生（解説＋ロボット実演）
python3 scripts/play_apeman_showcase.py --preset 14
python3 scripts/play_apeman_showcase.py --preset rydeen_joa

# 14: RYDEEN JOA の「ジョア！ / Joa!」掛け声単体を試聴
python3 scripts/play_apeman_showcase.py --joa

# ロボットボイス実演のみを即座に試聴（解説スキップ）
python3 scripts/play_apeman_showcase.py --preset 2 --robot-only
python3 scripts/play_apeman_showcase.py --preset rydeen_joa --robot-only

# 原音（Samanthaのクリーン音声）の確認
python3 scripts/play_apeman_showcase.py --raw
```
