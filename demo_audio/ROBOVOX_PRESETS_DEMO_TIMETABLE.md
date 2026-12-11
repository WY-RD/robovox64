# ROBOVOX-64 全プリセット音声表明デモ タイムテーブル

- **音源ファイル**: `demo_audio/robovox_announced_presets_demo.wav`
- **総再生時間**: `03:16.30` (196.30 秒)
- **仕様**: 48,000 Hz / 16-bit Stereo PCM (Peak: -1.10 dBFS, RMS: -21.11 dBFS)
- **音響分離**: アナウンスとボコーダー音声の間に 0.6 秒、各プリセット間に 0.8 秒の完全無音を挿入し、**音声の重なり・ハウリング・音の汚染はゼロ**。

| # | プリセット正式名称 | 識別子 | 表明アナウンス開始 | ボコーダー実演開始 | 実演終了 | 音響特性サマリー |
| :-: | :--- | :--- | :-: | :-: | :-: | :--- |
| **01** | **01: STUDIO DEFAULT** | `default` | `00:00.50` | `00:05.41` | `00:11.95` | Modern clean 16-band vocoder, baseline E2E studio tuning. |
| **02** | **02: ELECTRONIC APEMAN** | `apeman` | `00:12.75` | `00:19.10` | `00:25.65` | Karl Bartos Electronic Apeman definitive tuning. Cold B2/C3 cadence, zero tube. |
| **03** | **03: APEMAN OPEN (CLASSIC)** | `apeman_open` | `00:26.45` | `00:31.63` | `00:38.18` | Karl Bartos open vocal-tract direct sound, vintage DAC sheen. |
| **04** | **04: APEMAN TUBE (CLEAN CHIP)** | `apeman_tube` | `00:38.98` | `00:43.53` | `00:50.08` | Clean speech chip with warm plastic/tube acoustic resonance. |
| **05** | **05: APEMAN GRIT (CHIP)** | `apeman_grit` | `00:50.88` | `00:55.92` | `01:02.47` | Heavy DAC bit-crush and dirty VCA saturation for lo-fi bite. |
| **06** | **06: APEMAN AMBIENT (3xOSC)** | `apeman_ambient` | `01:03.27` | `01:08.63` | `01:15.18` | 3-oscillator detuned carrier with wide BBD stereo chorus. |
| **07** | **07: APEMAN VOCODER (MIDI)** | `apeman_midi` | `01:15.98` | `01:20.79` | `01:27.34` | Expressive 90% robot tracking for dynamic singing vocoder. |
| **08** | **08: ELECTRIC CAFE 1986** | `electric_cafe` | `01:28.14` | `01:34.21` | `01:40.75` | Kraftwerk 1986 Electric Cafe / Technopop signature robotic tone. |
| **09** | **09: VOTRAX SC-01 RAW** | `votrax_raw` | `01:41.55` | `01:47.21` | `01:53.76` | Pure 100% monotone phoneme synthesis, harsh 12-bit DAC crush. |
| **10** | **10: KLING KLANG STRINGS** | `kling_klang` | `01:54.56` | `02:00.03` | `02:06.58` | Lush strings carrier with deep ensemble stereo chorus. |
| **11** | **11: DIGITAL LOVE** | `digital_love` | `02:07.38` | `02:13.07` | `02:19.62` | Daft Punk 2001 Discovery talkbox-vocoder hybrid: A-Major diatonic tenor snap, glossy F1-F3 formants, French-Touch tape warmth, and wide stereo BBD ensemble. |
| **12** | **12: DANCE FLOOR** | `dance_floor` | `02:20.42` | `02:26.02` | `02:32.57` | Zapp & Roger Troutman Minimoog dual VCO + 1.6m vinyl tube talkbox with D-minor pentatonic snap. |
| **13** | **13: COMPUTER LOVE FM** | `computer_love` | `02:33.37` | `02:40.02` | `02:46.57` | Yamaha DX100 4-Op FM Solid Bass + 1.6m vinyl tube waveguide talkbox. |
| **14** | **14: RYDEEN JOA** | `rydeen_joa` | `02:47.37` | `02:54.59` | `03:01.14` | YMO Rydeen (1979) KORG PS-3100 KLM-62 3-band parallel CdS vactrol resonator with [o] to [a] formant sweep. |
| **15** | **15: HARDER BETTER TALKER** | `harder_better` | `03:01.94` | `03:08.95` | `03:15.50` | Daft Punk 2001 Discovery DigiTech Talker (ADSP-2186 24-order LPC NuVo, 14.5 kHz wideband + sibilant bypass). |
