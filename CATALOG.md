# ROBOVOX-64 v3.3.0 — インタラクティブ 18サウンド・カタログ (Official 18-Sound Catalog)

**Model RV-64 | 16-Band Vintage Vocoder, Physical Talkbox, KORG Resonator, TD-PSOLA & v2.0 Engine Suite**  
**Version 3.3.0 (macOS Universal: VST3 / AU / Standalone / CLI)**  
**インタラクティブ試聴ブラウザ**: [`CATALOG.html`](CATALOG.html)（カテゴリフィルタ・ライブ検索・Dry/Wet 同期 A/B プレイヤー搭載）

---

## 1. 音響アーキテクチャ系譜 (Acoustic Lineage)

```mermaid
flowchart LR
    In["Vocal Input (Mono/Stereo)"] --> Pitch["YIN F0 Detector & Fricative Detector"]
    In --> ModBank["16-Band TPT-SVF Analysis Bank (112 Hz - 7.6 kHz)"]
    Pitch --> Carrier["7-Engine Carrier + v2.0 Engines (3xOsc / Chip LSI / Moog TB / DX100 FM / KORG KLM-62 / Talker LPC-24 / Euro Vocalist / Glitch / Droid)"]
    Carrier --> SynBank["16-Band TPT-SVF Synthesis + BA662A OTA + Tube Waveguide + LPC-24 + IVL TD-PSOLA"]
    ModBank --> SynBank
    SynBank --> FX["Consonant HPF + 12-bit DAC / Tape + MN3009 BBD / Sansui QS-1 Swirl"]
    FX --> Out["Master Soft-Clipper Stereo Output"]
```

ROBOVOX-64 v3.3.0 は、16種の Bit-Exact ファクトリープリセット（`01`〜`16`）に加え、Carrier-Optional な v2.0 エンジン2種（`17: SAMPLING GLITCH SHRED` / `18: METALLIC DROID RING`）を含む **全18サウンド** を収録しています。

### カテゴリ分類 (6 Categories)
- **`TALK & FUNK`**: トークボックス・ファンク・明瞭LPC系（`12`, `13`, `15`）
- **`80S CHIP`**: 1980年代音声合成チップ・クラシックロボット系（`02`〜`09`）
- **`CHOIR & SYN`**: スタジオ標準・VP-330 クワイア・シンセ・レゾネーター系（`01`, `06`, `10`, `11`, `14`）
- **`TUNE & FX`**: ピッチ補正・ユーロボーカリスト・v2.0 エフェクト系（`11`, `14`, `16`, `17`, `18`）
- **`VOICE ONLY`**: MIDI入力不要・マイク/ボーカル入力のみで完結（`01`〜`06`, `08`, `09`, `11`〜`18`）
- **`MIDI`**: MIDIノート/コード演奏対応（`07`, `10`, `16`）

---

## 2. 全18サウンド完全仕様 & 4軸ティム・演奏ヒント一覧

4軸ティム指標: **ROBOT** (ピッチ量子化度) / **EDGE** (Q共振・ビット粗さ) / **VOICE SIZE** (フォルマントシフト) / **SPACE** (BBDコーラス広がり)

| # | サウンド名 | CLI ID / Engine | カテゴリ | Mode / Char / Carrier | 4軸 (Robot / Edge / Size / Space) | デモ音源 (Wet) | 日本語演奏ヒント |
| :-: | :--- | :--- | :--- | :---: | :---: | :--- | :--- |
| **01** | `01: STUDIO DEFAULT` | `default` | `CHOIR & SYN`, `VOICE ONLY` | AUTO / MODERN / 3xOSC | 80% / 48% / 0.0 st / 30% | [`01_studio_default.wav`](demo_audio/presets/01_studio_default.wav) | 位相線形16バンド TPT-SVF の基準音。入力ゲインと発声の明瞭度確認に最適。 |
| **02** | `02: ELECTRONIC APEMAN` | `apeman` | `80S CHIP`, `VOICE ONLY` | AUTO / RETRO / CHIP LSI | 97% / 24% / -0.7 st / 0% | [`02_electronic_apeman.wav`](demo_audio/presets/02_electronic_apeman.wav) | 抑揚を抑えて平坦に喋ると 80年代 Kling Klang 風ロボット感が際立ちます。 |
| **03** | `03: APEMAN OPEN (CLASSIC)` | `apeman_open` | `80S CHIP`, `VOICE ONLY` | AUTO / RETRO / CHIP LSI | 96% / 20% / 0.0 st / 0% | [`03_apeman_open.wav`](demo_audio/presets/03_apeman_open.wav) | フォルマント補正ニュートラル・低Qで開放的なトークチップ質感。 |
| **04** | `04: APEMAN TUBE (CLEAN CHIP)` | `apeman_tube` | `80S CHIP`, `VOICE ONLY` | AUTO / RETRO / CHIP LSI | 96% / 48% / +0.7 st / 0% | [`04_apeman_tube.wav`](demo_audio/presets/04_apeman_tube.wav) | Q=13.2 の鋭い母音共鳴で、ミックスの中でも埋もれない芯のあるチップ声。 |
| **05** | `05: APEMAN GRIT (CHIP)` | `apeman_grit` | `80S CHIP`, `VOICE ONLY` | AUTO / RETRO / CHIP LSI | 96% / 70% / +0.7 st / 0% | [`05_apeman_grit.wav`](demo_audio/presets/05_apeman_grit.wav) | Crush 62% の量子化ノイズによる Speak & Spell 風ローファイ音声。 |
| **06** | `06: APEMAN AMBIENT (3xOSC)` | `apeman_ambient` | `80S CHIP`, `CHOIR & SYN`, `VOICE ONLY` | AUTO / RETRO / 3xOSC | 95% / 54% / -1.0 st / 28% | [`06_apeman_ambient.wav`](demo_audio/presets/06_apeman_ambient.wav) | 3xOsc と BBD 28% でレトロ質感を保ちつつ立体的な空間を演出。 |
| **07** | `07: APEMAN VOCODER (MIDI)` | `apeman_midi` | `80S CHIP`, `MIDI` | MANUAL / RETRO / 3xOSC | 90% / 47% / -0.6 st / 36% | [`07_apeman_midi.wav`](demo_audio/presets/07_apeman_midi.wav) | MIDI でマイナーコードを弾きながら喋ると重厚な和音ロボットボイスに。 |
| **08** | `08: ELECTRIC CAFE 1986` | `electric_cafe` | `80S CHIP`, `VOICE ONLY` | AUTO / RETRO / 3xOSC | 86% / 45% / -0.4 st / 34% | [`08_electric_cafe.wav`](demo_audio/presets/08_electric_cafe.wav) | Consonant 44% で子音キレ抜群。短い反復リズムフレーズに最適。 |
| **09** | `09: VOTRAX SC-01 RAW` | `votrax_raw` | `80S CHIP`, `VOICE ONLY` | AUTO / RETRO / CHIP LSI | 100% / 72% / +1.8 st / 0% | [`09_votrax_raw.wav`](demo_audio/presets/09_votrax_raw.wav) | Robot 100% 完全モノトーン＋高フォルマントの硬質音素合成チップ質感。 |
| **10** | `10: KLING KLANG STRINGS` | `kling_klang` | `CHOIR & SYN`, `MIDI` | MANUAL / MODERN / VP-330 | 80% / 24% / +0.2 st / 58% | [`10_kling_klang_strings.wav`](demo_audio/presets/10_kling_klang_strings.wav) | MIDI 白玉コードで Roland VP-330 風ストリングス・クワイアが鳴ります。 |
| **11** | `11: DIGITAL LOVE` | `digital_love` | `CHOIR & SYN`, `TUNE & FX`, `VOICE ONLY` | AUTO / MODERN / 3xOSC | 55% / 23% / +1.1 st / 52% | [`11_digital_love.wav`](demo_audio/presets/11_digital_love.wav) | Aメジャー自動クオンタイズ。メロディを歌うとフレンチタッチな歌声に。 |
| **12** | `12: DANCE FLOOR` | `dance_floor` | `TALK & FUNK`, `VOICE ONLY` | AUTO / MODERN / MOOG TB | 92% / 46% / -0.2 st / 0% | [`12_dance_floor.wav`](demo_audio/presets/12_dance_floor.wav) | 口を大きく動かして母音をはっきり発音するとチューブ管共鳴が映えます。 |
| **13** | `13: COMPUTER LOVE FM` | `computer_love` | `TALK & FUNK`, `VOICE ONLY` | AUTO / MODERN / DX100 FM | 88% / 50% / +0.3 st / 20% | [`13_computer_love.wav`](demo_audio/presets/13_computer_love.wav) | Yamaha DX100 4-Op FM キャリア。スローファンクや R&B コーラスに最適。 |
| **14** | `14: RYDEEN JOA` | `rydeen_joa` | `CHOIR & SYN`, `TUNE & FX`, `VOICE ONLY` | AUTO / MODERN / KORG RES | 86% / 30% / +0.4 st / 56% | [`14_rydeen_joa.wav`](demo_audio/presets/14_rydeen_joa.wav) | 「ジョア！」とアタック強めに発声すると `[o]→[a]` 掃引が劇的に作動。 |
| **15** | `15: HARDER BETTER TALKER` | `harder_better` | `TALK & FUNK`, `VOICE ONLY` | AUTO / MODERN / DIGITECH TALKER | 88% / 36% / +0.15 st / 16% | [`15_harder_better_talker.wav`](demo_audio/presets/15_harder_better_talker.wav) | 24次 LPC により子音輪郭が極めて明瞭。早口フレーズやラップに最適。 |
| **16** | `16: BLUE DA BA DEE` | `blue_da_ba_dee` | `TUNE & FX`, `VOICE ONLY`, `MIDI` | AUTO / MODERN / EURO VOCALIST | 88% / 40% / +1.6 st / 48% | [`16_blue_da_ba_dee.wav`](demo_audio/presets/16_blue_da_ba_dee.wav) | AUTO で Gマイナー階段補正、MANUAL で 4音 MIDI ハーモニーとして動作。 |
| **17** | `17: SAMPLING GLITCH SHRED` | `--engine glitch` | `TUNE & FX`, `VOICE ONLY` | AUTO / v2.0 / GLITCH | 100% / 48% / 0.0 st / 30% | [`17_sampling_glitch_shred.wav`](demo_audio/presets_v2_showcase/17_sampling_glitch_shred.wav) | `--datarate 18 --robot 1.0`。低速 S&H で声をデジタル・シュレッド化。 |
| **18** | `18: METALLIC DROID RING` | `--engine droid` | `TUNE & FX`, `VOICE ONLY` | AUTO / v2.0 / DROID | 80% / 68% / -3.0 st / 30% | [`18_metallic_droid_ring.wav`](demo_audio/presets_v2_showcase/18_metallic_droid_ring.wav) | `--resonance 15 --formant -3`。リングモジュレーションで重金属ドロイド声へ。 |

---

## 3. オーディション用ドライ入力フレーズ (`presets/audition/`)

`scripts/generate_audition_phrases.py` により生成される **48 kHz / 16-bit Mono / -18.0 dBFS RMS** 基準素材（全400 KB未満）：

1. [`presets/audition/01_en_robot_phrase.wav`](presets/audition/01_en_robot_phrase.wav) — 英語スピーチ（Daniel）
2. [`presets/audition/02_ja_vocal_phrase.wav`](presets/audition/02_ja_vocal_phrase.wav) — 日本語音声（Kyoko: 「ロボボックス・シックスティフォー。人間の声をロボットボイスへ変換します。」）
3. [`presets/audition/03_melodic_sing_phrase.wav`](presets/audition/03_melodic_sing_phrase.wav) — ダイアトニック歌唱フレーズ（`A3 -> C#4 -> E4 -> D4 -> B3 -> A3`）

---

## 4. デモ音源ショーケース・コレクション

- **Dry 原音（A/B 比較基準）**: [`demo_audio/original_voice.wav`](demo_audio/original_voice.wav)
- **16: BLUE DA BA DEE 専用デモ**: [`demo_audio/blue65_demo/blue65_auto_verse.wav`](demo_audio/blue65_demo/blue65_auto_verse.wav) / [`demo_audio/blue65_demo/blue65_midi_chorus.wav`](demo_audio/blue65_demo/blue65_midi_chorus.wav)
- **14: RYDEEN JOA 専用シャウト実演**: [`demo_audio/apeman_showcase/rydeen_joa_shout.wav`](demo_audio/apeman_showcase/rydeen_joa_shout.wav) / [`demo_audio/apeman_showcase/preset_14_rydeen_joa.wav`](demo_audio/apeman_showcase/preset_14_rydeen_joa.wav)
- **全15プリセット連続デモ**: [`demo_audio/robovox_all_presets_demo.wav`](demo_audio/robovox_all_presets_demo.wav)
- **日本語人間音声（Kyoko）全15プリセット比較**: [`demo_audio/robovox_japanese_human_demo.wav`](demo_audio/robovox_japanese_human_demo.wav)
