# ROBOVOX-64「入り口」実証実験レポート：楽曲混在音源からのロボットボイス分離・自動認識 PoC

> [!IMPORTANT]
> **実証結論（Verdict: PROVEN）**: 市販フルミックス音源である **Daft Punk『Digital Love』（5:01）** および **Zapp『Dance Floor』（5:13）** に対し、**「位相整合ステム再融合 ＋ Karaoke リード分離」** と **「音響ロボット度 × 言葉成立度（Wav2Vec2 CTC / Whisper）の 2 軸直交ゲート」** を組み合わせることで、**後半 93 秒間のシンセ／ギターソロ（誤抽出 0.00 秒）や生声集団チャントを自動除外し、ロボットボイス区間のみを高純度 WAV として自動切り出しできること** を実証しました。

---

## 1. 検証の焦点と突破した 3 大技術課題

1. **Stem Fracture（ステム断裂問題）**: 一般のボーカル分離モデルでは、子音（1.5–8 kHz）だけが `Vocals` に残り、トークボックス／ボコーダーのシンセ母音ボディ（130–950 Hz）が伴奏 `Other` 側に逃げる現象。
   - **解決**: `Vocals` の高域声道包絡と **音節開閉レート（2–14 Hz）でコヒーレントに振幅変調** しており、かつ同一 $F_0$ 倍音格子に乗っている成分のみを `Other`（ドラム・ベース除去済み）から複素 STFT で位相整合回収する **Coherent Stem Re-Fusion** を実装（低中域ボディを **`+1.07 〜 +2.28 dB`** 回復）。
2. **生声コーラス・生歌との混在（Zapp『Dance Floor』課題）**: トークボックスと人間の集団チャント（*"Dance floor!"*）が同居する問題。
   - **解決**: 再融合ボーカルに対して **Karaoke カスケード分離（`UVR_MDXNET_KARA_2.onnx`）** を適用してステレオ集団チャントをバッキング側へ追放（Side/Mid 比 **`-2.32 dB`** 抑制、剥がされた側から生声チャント 26 窓を検出確認）し、さらに **対数周波数倍音コームのロック度（`S_robo`）** で生体声帯の微細ピッチ揺らぎ（12.8–46.8 cents/20ms）を棄却。
3. **シンセ／ギターソロの誤認（『Digital Love』後半ソロ課題）**: 機械的な倍音を持つインストソロが「ロボット声」と誤判定される問題。
   - **解決**: ご提案の **「言葉として成立しているか（Linguistic Speech Validity）」** を第 2 直交軸として導入。幻覚のない **`Wav2Vec2 CTC` フレーム音素発音確率** と **`MLX-Whisper` 単語確信度** を掛け合わせることで、伴奏からわずかに漏れたシンセソロ（`S_robo = 0.80–0.99` だが `S_ling = 0.00`）を **100% 完全遮断**。

---

## 2. 視覚検証エビデンス（スペクトログラム & 2 軸判定タイムライン）

![前後比較スペクトログラム：最難関40秒境界スライス](../images/poc/sota_before_after_comparison.png)

---

![Daft Punk - Digital Love 全曲抽出タイムライン](../images/poc/digital_love_joint_extraction_timeline.png)

---

![Zapp - Dance Floor 全曲抽出タイムライン](../images/poc/dance_floor_joint_extraction_timeline.png)

---

## 3. 定量検証結果サマリー

### 3.1 事前キャリブレーション（ローカル正解データ 17 ケース単体・複合ベンチマーク）
- スクリプト: [robot_detector.py](../../build/poc_extraction/robot_detector.py)（`--self-test`）
- **結果**: **17 / 17 ケース全件 PASS（偽陽性 0 件）**
  - 人間生声（単声・マイク収録・3 人重ねファンクチャント）: `S_robo = 0.01 – 0.08` ➔ 全件棄却
  - 純シンセ／FM／高速アルペジオ／3.2 Hz ワウギター＋ハイハット漏れ: `S_cons = 0.00 – 0.01` ➔ 全件棄却
  - ロボットボイス全系統（Digital Love, Dance Floor, HBFS Talker, Blue 65 TD-PSOLA, Apeman, Rydeen）: Median Score `0.66 – 0.95` ➔ 全件検出

### 3.2 実楽曲フル尺（2 曲・計 10 分 15 秒）自動抽出結果

| 評価項目 | Track 1: Daft Punk『Digital Love』(301.4s) | Track 2: Zapp『Dance Floor』(313.6s) |
| :--- | :--- | :--- |
| **自動抽出ロボット区間数 / 合計秒数** | **7 セグメント / 計 73.25 秒** | **20 セグメント / 計 148.25 秒** |
| **イントロ・インストブリッジ誤抽出** | **0.00 秒**（0–23s, 98–196s 完全除外） | **0.00 秒**（0–19s, 251–284s 完全除外） |
| **後半シンセ／ギターソロ誤抽出** | **0.00 秒**（208–301s の 93 秒間を完全除外） | — |
| **ソロ混入抑制量 / チャント抑制量** | 原曲比 **`-25.09 dB`** 減衰（SNR `13.67 dB`） | ステレオ Side/Mid 比 **`-2.32 dB`** 減衰＋生声 26 窓追放 |
| **Re-Fusion 低中域（130–950 Hz）回復** | **`+2.28 dB`**（ボコーダー母音ボディ復元） | **`+1.07 dB`**（Minimoog トークボックス基音復元） |
| **抽出済み純粋コーパス WAV** | [digital_love_pure_robot_corpus.wav](../../build/poc_extraction/segments/digital_love/digital_love_pure_robot_corpus.wav) | [dance_floor_pure_robot_corpus.wav](../../build/poc_extraction/segments/dance_floor/dance_floor_pure_robot_corpus.wav) |

#### 代表抽出セグメント例（抜粋）
- **『Digital Love』**:
  - `[23.50s – 70.25s]` (`joint=0.69`, `robo=0.96`, `ling=0.69`) — 1 番 Verse〜Pre-Chorus（[seg_01](../../build/poc_extraction/segments/digital_love/seg_01_023.50s_070.25s_score0.69.wav)）
  - `[196.25s – 199.50s]` (`joint=0.70`, `robo=0.96`, `ling=0.75`, words: *"Why don't you play the game?"*) — ブレイク明け第 1 フレーズ（[seg_06](../../build/poc_extraction/segments/digital_love/seg_06_196.25s_199.50s_score0.70.wav)）
  - `[204.00s – 207.25s]` (`joint=0.71`, `robo=0.95`, `ling=0.72`, words: *"don't you play the game?"*) — ソロ直前第 2 フレーズ（[seg_07](../../build/poc_extraction/segments/digital_love/seg_07_204.00s_207.25s_score0.71.wav)）
- **『Dance Floor』**:
  - `[58.25s – 63.75s]` (`joint=0.69`, `robo=0.96`, `ling=0.70`) — Roger Troutman トークボックス導入フレーズ（[seg_04](../../build/poc_extraction/segments/dance_floor/seg_04_058.25s_063.75s_score0.69.wav)）
  - `[67.00s – 72.50s]` (`joint=0.74`, `robo=0.96`, `ling=0.84`, words: *"See a movement on the dance floor, people!"*) — トークボックス主旋律フック（[seg_05](../../build/poc_extraction/segments/dance_floor/seg_05_067.00s_072.50s_score0.74.wav)）
  - `[214.75s – 219.75s]` (`joint=0.69`, `robo=0.87`, `ling=0.84`) — 後半トークボックス・リード（[seg_16](../../build/poc_extraction/segments/dance_floor/seg_16_214.75s_219.75s_score0.69.wav)）

---

## 4. Apple Silicon 実測に基づく本番「入り口」アーキテクチャ決定事項

3 モデルの処理速度・特性を実機計測した結果、**2 段階解像度（Coarse-to-Fine）構成** が最適解であると判明しました。

| モデル / ランタイム | 実測速度 (Apple Silicon) | 本番 Smart Ingestion Pipeline での最適役割 |
| :--- | :--- | :--- |
| **`HTDemucs` (PyTorch MPS)** | **10.2x 実時間**（5 分曲＝30 秒） | **Stage 1 全曲高速スキャン**: 4 ステム（特にドラム・ベース除去済み `Other`）の高速抽出 |
| **`UVR-MDX-NET` + `KARA_2` (CoreML ONNX)** | **約 1.8x〜6.0x 実時間**（5 分曲＝50 秒） | **Stage 2–3 アンサンブル & Karaoke**: 集団コーラス除去＋2 軸ゲートによる全曲ロボット区間特定 |
| **`BS-RoFormer 1297` (PyTorch MPS)** | **0.36x 実時間**（10 秒区間＝27.5 秒） | **Stage 4 ゴールデン区間精密抽出**: 2 軸スコア上位の **ベスト 15〜20 秒区間だけ** にピンポイント適用してプロファイル学習用の極限クリーン波形を生成 |

```mermaid
flowchart LR
    Mix["入力楽曲ミックス"] --> Coarse["1. 全曲高速分離 (30-80s)<br>HTDemucs + CoreML Karaoke + Re-Fusion"]
    Coarse --> Gate["2. 2軸ロボット区間検出<br>音響3指標 x 言葉成立度 (Wav2Vec2/Whisper)"]
    Gate -->|"上位 15-20秒の黄金区間のみ"| Fine["3. 精密抽出 (約40s)<br>BS-RoFormer + Less-Aggressive DeReverb"]
    Fine --> Learn["4. Robot DNA 学習<br>最適エンジン逆推定 + 音響指紋プロファイル生成"]
```

---

## 5. 生成スクリプト・詳細データ一覧（`build/poc_extraction/` 配下）

- 技術調査レポート: [research_separation.md](../../build/poc_extraction/research_separation.md)
- 音響 3 指標認識エンジン: [robot_detector.py](../../build/poc_extraction/robot_detector.py)
- 言葉成立度タイムライン解析器: [compute_linguistic_timeline.py](../../build/poc_extraction/compute_linguistic_timeline.py)
- 位相整合ステム再融合 & Karaoke 分離: [refine_stems_and_karaoke.py](../../build/poc_extraction/refine_stems_and_karaoke.py)
- 2 軸統合切り出し & 3 モデル比較ベンチマーク: [run_joint_robot_extraction.py](../../build/poc_extraction/run_joint_robot_extraction.py) / [run_3model_benchmark.py](../../build/poc_extraction/run_3model_benchmark.py)
- 最終定量 JSON レポート: [poc_deep_verified_report.json](../../build/poc_extraction/reports/poc_deep_verified_report.json)
