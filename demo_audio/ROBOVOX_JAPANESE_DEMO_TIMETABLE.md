# ROBOVOX-64 日本語人間音声 全プリセット表明デモ タイムテーブル

- **入力音声（原音）**: 「こちらはロボボックス・シックスティフォーです。人間の声が、ロボットボイスへと変換されます。」（Kyoko による自然な日本語音声）
- **統合デモ音源**: `demo_audio/robovox_japanese_human_demo.wav`
- **総再生時間**: `03:59.77` (239.77 秒)
- **仕様**: 48,000 Hz / 16-bit Stereo PCM (Peak: -0.77 dBFS, RMS: -19.27 dBFS)
- **完全分離保証**: 表明アナウンスとボコーダー実演の間に 0.8 秒、プリセット間に 1.0 秒の無音を配置。**重なり・ハウリング・音響汚染は 100% ゼロ**。

| # | プリセット正式名称 | 識別子 | 表明アナウンス開始 | 実演開始 | 実演終了 | 個別音源 | 音響特性サマリー |
| :-: | :--- | :--- | :-: | :-: | :-: | :---: | :--- |
| **01** | **01: STUDIO DEFAULT** | `default` | `00:00.50` | `00:07.37` | `00:14.43` | [`ja_01_default.wav`](demo_audio/japanese_demo/ja_01_default.wav) | クリーンな16バンド・ボコーダー。自然なピッチ追従とクリアな音像。 |
| **02** | **02: ELECTRONIC APEMAN** | `apeman` | `00:15.43` | `00:23.63` | `00:30.69` | [`ja_02_apeman.wav`](demo_audio/japanese_demo/ja_02_apeman.wav) | 冷徹なB2/C3クォーツ固定、完全ドライなモノラル・スピーチチップ音。 |
| **03** | **03: APEMAN OPEN (CLASSIC)** | `apeman_open` | `00:31.69` | `00:37.90` | `00:44.96` | [`ja_03_apeman_open.wav`](demo_audio/japanese_demo/ja_03_apeman_open.wav) | 解放された声道による直接的なチップ音。初期デジタルDACの冷たい輝き。 |
| **04** | **04: APEMAN TUBE (CLEAN CHIP)** | `apeman_tube` | `00:45.96` | `00:52.80` | `00:59.86` | [`ja_04_apeman_tube.wav`](demo_audio/japanese_demo/ja_04_apeman_tube.wav) | チューブ状のフォルマント共鳴（Q=12.5）による温かい響き。 |
| **05** | **05: APEMAN GRIT (CHIP)** | `apeman_grit` | `01:00.86` | `01:07.51` | `01:14.57` | [`ja_05_apeman_grit.wav`](demo_audio/japanese_demo/ja_05_apeman_grit.wav) | 12-bit DACクラッシュとVCAオーバードライブによるヴィンテージな粗さ。 |
| **06** | **06: APEMAN AMBIENT (3xOSC)** | `apeman_ambient` | `01:15.57` | `01:22.13` | `01:29.19` | [`ja_06_apeman_ambient.wav`](demo_audio/japanese_demo/ja_06_apeman_ambient.wav) | 3基のデチューン・オシレーターと左右に広がるBBDアナログコーラス。 |
| **07** | **07: APEMAN VOCODER (MIDI)** | `apeman_midi` | `01:30.19` | `01:36.72` | `01:43.78` | [`ja_07_apeman_midi.wav`](demo_audio/japanese_demo/ja_07_apeman_midi.wav) | 90%のロボット量子化による歌唱用ボコーダー。ピッチベンド追従。 |
| **08** | **08: ELECTRIC CAFE 1986** | `electric_cafe` | `01:44.78` | `01:54.38` | `02:01.44` | [`ja_08_electric_cafe.wav`](demo_audio/japanese_demo/ja_08_electric_cafe.wav) | Kraftwerk 1986年『Electric Cafe』の無機質なコンピューター音声。 |
| **09** | **09: VOTRAX SC-01 RAW** | `votrax_raw` | `02:02.44` | `02:09.94` | `02:17.00` | [`ja_09_votrax_raw.wav`](demo_audio/japanese_demo/ja_09_votrax_raw.wav) | 完全モノトーン音素合成チップ。強力な12-bit DACバズと金属レゾナンス。 |
| **10** | **10: KLING KLANG STRINGS** | `kling_klang` | `02:18.00` | `02:25.23` | `02:32.29` | [`ja_10_kling_klang.wav`](demo_audio/japanese_demo/ja_10_kling_klang.wav) | ストリングス風キャリアに深いステレオコーラスを掛けた空間的ボコーダー。 |
| **11** | **11: DIGITAL LOVE** | `digital_love` | `02:33.29` | `02:42.20` | `02:49.26` | [`ja_11_digital_love.wav`](demo_audio/japanese_demo/ja_11_digital_love.wav) | Daft Punk『Digital Love』(2001) の歌うトークボックス・ボコーダー。Aメジャー・ダイアトニック量子化と光沢あるF1–F3フォルマント。 |
| **12** | **12: DANCE FLOOR** | `dance_floor` | `02:50.26` | `02:58.91` | `03:05.97` | [`ja_12_dance_floor.wav`](demo_audio/japanese_demo/ja_12_dance_floor.wav) | Zapp & Roger Troutman Minimoog デュアルVCO＋1.6mビニールチューブ共鳴トークボックス。 |
| **13** | **13: COMPUTER LOVE FM** | `computer_love` | `03:06.97` | `03:15.52` | `03:22.58` | [`ja_13_computer_love.wav`](demo_audio/japanese_demo/ja_13_computer_love.wav) | Yamaha DX100 4-Op FM（Solid Bass）＋1.6mビニールチューブ共鳴トークボックス。 |
| **14** | **14: RYDEEN JOA** | `rydeen_joa` | `03:23.58` | `03:34.20` | `03:41.27` | [`ja_14_rydeen_joa.wav`](demo_audio/japanese_demo/ja_14_rydeen_joa.wav) | YMO『Rydeen』(1979) KORG PS-3100（KLM-62 3バンド並列バクトロール共鳴器）＋[o]→[a]フォルマントスイープ。 |
| **15** | **15: HARDER BETTER TALKER** | `harder_better` | `03:42.27` | `03:51.71` | `03:58.77` | [`ja_15_harder_better.wav`](demo_audio/japanese_demo/ja_15_harder_better.wav) | Daft Punk『HBFS』(2001) DigiTech Talker（ADSP-2186 24次 LPC NuVo、14.5 kHz 広帯域＋無声歯擦音バイパス）。 |
