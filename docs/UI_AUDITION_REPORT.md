# ROBOVOX-64 UI アップグレード・ビジュアルオーディション比較レポート
**Claude Opus 5.5 Edition vs. Gemini 4 CARBON Edition（実機 JUCE 8 / C++20 レンダリング比較）**

> [!NOTE]
> 両モデルとも `/dbt-debate` で合意した **共通 UX 契約（C-1〜C-8）** を実装し、`src/dsp/`・`PluginProcessor`・全 16 ファクトリープリセットの **SHA256 ビット完全一致** を 100% 維持したまま、独立環境で **CTest `18 / 18` 合格（コンパイラ警告 0）** を達成した実機レンダリング結果です。

---

## 総合スペック・造形比較表

| 比較項目 | 現行 Baseline (`v1.1.0`) | Edition A: **Claude Opus 5.5** | Edition B: **Gemini 4 CARBON** |
| :--- | :---: | :---: | :---: |
| **Skin 0（明色系）** | Silver Rack | **Kling-Klang Precision Silver**<br>（精密ドイツ製シルバーラック・72溝ローレット） | **Titanium Lab Satin**<br>（航空チタン調＋セクション色分けリング＋極性脚注） |
| **Skin 1（暗色系）** | なし | **Obsidian Instrument Amber**<br>（漆黒アルマイト筐体×暖色アンバー計器ガラス） | **Forged Carbon Cyber**<br>（45度綾織カーボン筐体×シアン/エメラルド/アンバー光学リング） |
| **ノブ表現** | 単一赤アーク | ミニマル単色アーク＋繊細なゴースト針＆三角ピップ | セクション別カラーリング＋両端極性フットノート（`HUM/FLAT`, `LRG/MINI` 等） |
| **`Touch-to-Explain`** | なし | 頭部＋声道管シルエット（`TRACT 0.85x`）＋16バンド棒グラフシフト | サイバー頭部＋声道導波管（`TRACT 14.9cm`）＋波形曲線シフト（`+18% HZ`） |
| **`MIDI KEY WAIT`** | 無音のまま変化なし | `PLAY nOtE`＋脈動2オクターブ鍵盤 | `PLAY nOtE`＋`F3`/`C4` 音名ラベル付き脈動鍵盤＋`VOICE IN: ACTIVE` |
| **CTest / 警告** | `18/18` | **`18/18` PASS**（`plugin_layer` 153件合格 / 警告 0） | **`18/18` PASS**（`plugin_layer` 118件合格 / 警告 0） |

---

## Scene 1: 明色アップグレードスキン比較（Preset 11 `DIGITAL LOVE` 微調整状態）
`VOICE SIZE +2.8 st`・`CHORUS 68%` に微調整した状態（ゴースト針・`Δ2`・`[A/B]`・`[SKIN]`・Cliff ハッチング・マイクアイコン）。

![Baseline v1.1.0 (Digital Love)](<ARTIFACTS_ARCHIVE>/audition/baseline/ui_snapshot_digital_love.png)

---

![Opus 5.5 Edition — Skin 0: Kling-Klang Precision Silver](<ARTIFACTS_ARCHIVE>/audition/opus/01_skin_light_tweaked.png)

---

![Gemini 4 CARBON Edition — Skin 0: Titanium Lab Satin](<ARTIFACTS_ARCHIVE>/audition/carbon/01_skin_light_tweaked.png)

---

## Scene 2: シグネチャー暗色スキン対決（`Obsidian Amber` vs. `Forged Carbon Cyber`）

### Edition A: Claude Opus 5.5 — `Obsidian Instrument Amber`
![Opus 5.5 Skin 1: Obsidian Instrument Amber](<ARTIFACTS_ARCHIVE>/audition/opus/02_skin_dark_signature.png)

### Edition B: Gemini 4 CARBON — `Forged Carbon Cyber`
![Gemini 4 CARBON Skin 1: Forged Carbon Cyber](<ARTIFACTS_ARCHIVE>/audition/carbon/02_skin_dark_signature.png)

---

## Scene 3: 感覚的 `Touch-to-Explain`（`VOICE SIZE` 操作中ライブ視覚化）

### Edition A: Claude Opus 5.5（`TRACT 0.85x` 頭部シルエット＋16バンド棒グラフシフト）
![Opus 5.5 Touch-to-Explain VOICE SIZE](<ARTIFACTS_ARCHIVE>/audition/opus/03_touch_to_explain_voice_size.png)

### Edition B: Gemini 4 CARBON（`TRACT 14.9cm` 導波管シルエット＋波形曲線シフト）
![Gemini 4 CARBON Touch-to-Explain VOICE SIZE](<ARTIFACTS_ARCHIVE>/audition/carbon/03_touch_to_explain_voice_size.png)

---

## Scene 4: `Mode::Manual` 無音トラップ救済（`MIDI KEY WAIT` ガイド）

![Baseline v1.1.0 Manual Mode](<ARTIFACTS_ARCHIVE>/audition/baseline/ui_snapshot_manual.png)

---

![Opus 5.5 Edition — MIDI KEY WAIT](<ARTIFACTS_ARCHIVE>/audition/opus/04_midi_wait_guide.png)

---

![Gemini 4 CARBON Edition — MIDI KEY WAIT](<ARTIFACTS_ARCHIVE>/audition/carbon/04_midi_wait_guide.png)
