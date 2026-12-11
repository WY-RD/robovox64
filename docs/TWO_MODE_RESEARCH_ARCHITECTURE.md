# ROBOVOX-64 2 モード分離アーキテクチャ設計書（Deep Voice Research Mode × Instant Reproduction Mode）

- **文書ステータス**: Architecture Specification v1.0（Dual-Plane / Two-Mode Master Blueprint）
- **上位コンセプト**: [CONCEPT_DEFINITION.md](./CONCEPT_DEFINITION.md)
- **対となる再現側設計書**: [V2_FRAMEWORK_ARCHITECTURE.md](./V2_FRAMEWORK_ARCHITECTURE.md)（Mode 2: Carrier-Optional 4 層 C++20 ランタイム仕様）
- **現行ベースライン**: `v1.1.0` ＋ Stage 1/2 抽出・検証 PoC 基盤
- **最終更新**: 2026-12-09

---

## 1. 基本思想：なぜ「徹底調査モード」と「再現モード」を完全に分離するのか

ロボットボイス再現における最大の難所は、DSP で音を作ること自体よりも、**「原曲や参考音源の中から目的のロボット声だけを正確に抜き出し、どの発声原理・音階・フォルマント・倍音・空間処理で構成されているかを誤認なく見抜くこと（入口の調査と学習）」** にある。

この難易度の異なる 2 つの責務を 1 つのプラグイン構造に押し込めるのではなく、ROBOVOX-64 全体を以下の **2 つの明確に分離されたモード** として設計する。

```mermaid
flowchart LR
    Target["ユーザーが欲しい声 / 参考楽曲・音源"] --> M1

    subgraph M1["Mode 1: 徹底調査モード (Offline Forensic Research Plane)"]
        R1["R1. 機材・制作背景 OSINT\n事前仮説カード生成"] --> R2["R2. 多段AI分離 & 切り出し\nGolden Reference 固定 (SHA256)"]
        R2 --> R3["R3. 7軸音響解剖 & ギャップ診断\n発声原理・倍音・音階・欠落機能特定"]
        R3 --> R4["R4. 仮説駆動・単調収束 逆推定\nスケール連動 & SR非依存EQ探索"]
        R4 --> R5["R5. 4軸客観ゲート & 未知話者検証\n-16 LUFS A/B/X 耳判定ゲート"]
        R5 -->|"合格 (Approve)"| R6["R6. 調査ドシエ & 再現レシピ発行\nresearch_dossier + .rvxprofile"]
        R5 -. "不合格 / 機能不足時" .-> R3
    end

    R6 -->|"Verified Handoff Contract\n(純レシピのみ / AI依存ゼロ)"| M2

    subgraph M2["Mode 2: 再現モード (Realtime C++20 DSP Plane)"]
        Select["1. プリセット / レシピ一発選択"] --> Router["2. Carrier-Optional ルーター\nDirect / Carrier-Driven 静的切替"]
        Router --> Output["3. ゼロ遅延安全リアルタイム再生\n(VST3 / AU / Standalone / CLI)"]
    end
```

### Mode 1 と Mode 2 の責務対比

| 比較軸 | Mode 1: 徹底調査モード（Deep Voice Research Mode） | Mode 2: 再現モード（Instant Reproduction Mode） |
| :--- | :--- | :--- |
| **一言の役割** | **「この声が欲しい」を徹底解剖し、再現レシピを証明付きで作り切る** | **証明済みのレシピを一発で呼び出し、誰の声でもリアルタイムに鳴らす** |
| **トリガー** | ユーザーが参考楽曲名・URL・サンプル音声を提示したとき | ユーザーが DAW / Standalone / CLI で声を鳴らす・録音するとき |
| **計算資源・許容時間** | 高重負荷可（GPU/MPS, AI ボーカル分離, ASR/CTC, 反復最適化, 数十秒〜数分） | **厳格なリアルタイム安全（ゼロヒープ確保, 低レイテンシ, 44.1/48/96 kHz 対応）** |
| **出力成果物** | 確定基準音源・7 軸解剖ドシエ・能力ギャップ報告・承認済みレシピ（`.rvxprofile.json`） | 完成形のロボットボイス音声（Stereo オーディオ出力） |
| **失敗時の振る舞い** | **安易に既知エンジンへ丸めない**。「何が再現できて何が不足か」をギャップ診断で可視化 | 学習済みレシピ通り **Bit-Exact / Deterministic** に再現 |

---

## 2. Mode 1：徹底調査モードの詳細仕様（6 段階フォレンジック・パイプライン）

従来 PoC（Learning PoC v2）で見つかった「別キー（G マイナー）での誤出力」「Optimization 退行バグ」「Zapp『Dance Floor』への `korg_formant` 誤同定」「未知話者・96 kHz での劣化」を構造的に根絶するため、調査モードを以下の **6 段階パイプライン** として充実させる。

### Stage R1：機材・制作背景 OSINT ＆ 事前仮説生成（Gear & Production Forensics）
音響特徴量だけからの「総当たり盲目探索」は、残響や分離アーティファクトに引きずられて誤った発声原理を選びやすい。楽曲タイトル・アーティスト情報が判明している場合、まず音楽制作史・機材情報を構造化し、事前仮説カード（`hypothesis_card.json`）を生成する。

- **調査対象**:
  1. 使用ハードウェア／ソフトウェア候補（例: Minimoog + Heil Talkbox、DX100 FM、DigiTech Vocalist + Wurlitzer、Roland VP-330、Votrax SC-01 / TMS5100、あるいはサンプラー／スタッター系）
  2. 発声パラダイム（`Carrier-Driven` か `Carrier-less` か、単音リードかポリフォニック和音か）
  3. 楽曲の調性（Key / Scale）、テンポ（BPM）、主要ボーカル登場タイムスタンプ
- **探索空間への作用（Soft Prior）**:
  - 仮説カードは上位候補エンジンの **優先重み付け・制約ヒント** として Stage R4 へ渡すが、強制ロックはしない（実際の音響実測で反証された場合は棄却可能）。
  - 曲名不明の持ち込み音声の場合は、自動的に `mode: zero_prior_acoustic` へフォールバックする。

### Stage R2：多段高精度分離 ＆ ゴールデンリファレンス確定（Isolation & Golden Reference Lock）
「入り口が汚れていれば調査は破綻する」という原則を徹底するため、**比較基準（動かせない真実）そのものを SHA256 で固定** する。

- **多段分離（Coarse-to-Fine）**:
  - `HTDemucs` による粗選別 → `UVR-MDX-NET-Voc_FT`（CoreML） / `BS-RoFormer`（SDR 12.97） ＋ Coherent Stem Re-Fusion ＋ カラオケリード分離（コーラス除去）を **単一モデル・サンプル同期** で実行する（異モデル断片のツギハギを禁止）。
  - 第 1 段 2 軸検出（音響ロボット度 `S_robo` × 言語成立度 Wav2Vec2/Whisper）で「純ロボットボイス区間マスク」を自動抽出し、手動秒数指定を排除する。
- **ゴールデンリファレンス固定（Golden Manifest）**:
  - 抽出区間に対応する **`ref_mix_anchor`（原曲フルミックス）**・**`ref_vocal_corpus`（分離ロボット声）**・**`ref_backing_corpus`（クリーン伴奏比較用）** を ITU-R BS.1770-4 **`-16.0 LUFS` 線形正規化** で統一し、`golden_manifest.json` へ SHA256 保存する。
  - **実装済み資産**: `build/poc_extraction/verification/lock_golden_references.py` により 13 ファイルの SHA256 固定・検証（`--verify`）が実働中。

### Stage R3：7 軸マルチドメイン音響解剖 ＆ 能力ギャップ診断（7-Axis Deconstruction & Capability Gap Audit）
パラメータ最適化（Fitting）を始める **前** に、確定した `ref_vocal_corpus` を DSP の物理構成に対応する **7 つの独立ドメイン** へ分解・計測し、調査対象の本質を言語化・数値化する。

| 解剖軸 | 計測する音響的実体 | 主な指標・手法 | 従来 PoC の失敗を防ぐ作用 |
| :--- | :--- | :--- | :--- |
| **1. 励振パラダイム** | 音源駆動（倍音列） vs 直接加工（生声ベース） | 狭帯域 `1.0–4.5 kHz` 倍音コーム深度（`hi_comb_depth_db`）、非調和サイドバンド比 | シンセ倍音と生声シフト（`EuroVocalist`）の誤混同を防止 |
| **2. 音高・音階・和声** | メロディ動的幅、使用音階（Key）、和音の有無 | **MDL/BIC スケール推定**（5音ペンタトニック偏重・L2閾値誤判定の排除）、MIDI 階段率、`polyphony_ratio` | `Digital Love` (A Major) の単音誤分類や `Manual` 和音探索の欠落を防止 |
| **3. 動的フォルマント軌道** | 母音推移（2–10 Hz）、管共鳴ノッチ、スイープ癖 | 時間変調 MFCC `c2..c8` 相関、フォルマントピーク遷移 | `korg_formant` の無条件 `[o]→[a]` 上書きによる音韻破壊を事前検出 |
| **4. 子音・S&H 変調** | 無声子音通過（>2.5 kHz）vs ノイズ置換、段階更新率 | 高域子音相関、20–85 Hz 包絡ステップ比（`sh_step_ratio_db`） | Speech LSI 系特有の金属的データレート感とトークボックスの自然な子音を分離 |
| **5. 非線形歪み・量子化床** | DAC ビット落ち、倍音飽和（偶数/奇数次）、折り返し雑音 | 高域エイリアシング床、THD / 奇数倍音比 | 無用な `crush = 0.71` 等の誤適用を抑制 |
| **6. クリーン空間変調** | BBD コーラス LFO 揺らぎ vs 分離残響（リバーブ幅） | 伴奏非重複（クリーン）フレームのみを用いた LFO 周期相関＋Side/Mid 比 | 分離ステムの部屋残響を `chorus=0.70` と誤認する問題を解消 |
| **7. 能力ギャップ診断** | **現行 Mode 2 エンジン群で再現不能な要素の明示** | 未カバー領域の自動フラグ（例: `NEEDS_DUAL_ENGINE_BLEND`, `NEEDS_GLITCH_ENGINE`, `NEEDS_RINGMOD_DROID`） | **重要**: 無い機能を無理やり EQ で誤魔化さず、次期 C++20 エンジン開発トリガーにする |

### Stage R4：仮説駆動・単調収束 逆推定フィッティング（Hypothesis-Guided Monotonic Inverse Profiling）
Stage R1（事前仮説）と Stage R3（7 軸解剖）を受け、Mode 2 エンジン（CLI サロゲート）上でパラメータを最適化する。

1. **スケール & モード実効連動**:
   - Stage R3 で推定した音階（`learned_scale`）および `auto / manual` を実際に CLI / DSP へ注入し、**入力話者の平均 `F0` に合わせたオクターブ自動シフト** でバリトン〜女声の単音張り付きを根絶する。
2. **単調収束保証（Incumbent Tracking）**:
   - 評価器全体で歴代最良点 `(best_dist, best_params)` を必ず追跡し、`Powell` 等の局所探索が途中で劣化解へ飛び出しても **必ず `Stage L3 <= Stage L2`（退行ゼロ）** を保証する。
3. **構造制約付き DNA v3 損失 & SR 非依存残差 EQ**:
   - 静的 LTAS のみに頼らず、「倍音コーム深度 + 入出力 2D フォルマント軌跡コヒーレンス」を損失関数へ統合。
   - 最終段残差 EQ は特定サンプルレート（48 kHz）固定の FIR タップではなく、**サンプルレート非依存の 36 ビン補正プロファイル（`±4.5 dB` 上限キャップ付き）** と **因果的出力ゲイン補償値（`loudness_trim_db`）** を記録し、エンジン不適合を過剰 EQ（`-13.6 dB` 等）で隠蔽することを禁止する。

### Stage R5：4 軸客観ゲート × 未知話者テスト × 人間 A/B/X 承認ゲート
学習結果の合否は、**学習プローブと 100% 重複しない未知話者群（男女・日英複数音域）** を入力し、Stage R2 で固定した Golden Reference に対して判定する。

- **4 軸同時合格ゲート**（1 軸でも基準未達、またはネガティブコントロール「生声 + Match-EQ」が合格してしまう抜け道があれば不合格）:
  1. **音色包絡 & 倍音適合**: `ΔLTAS RMSE <= 3.5 dB` かつ 倍音コーム深度差の許容範囲内
  2. **音楽的調性一致**: 推定スケール音階一致率 `>= 85%`
  3. **抑揚・言葉保持**: 非モノトーン曲での単一音占有 `< 55%`（張り付き禁止）かつ 入出力フォルマント軌跡相関 `>= 0.50`
  4. **音響ロボット度 & 生音量整合**: `S_robo >= 0.85`（生声+EQ 罠は `< 0.05` で自動棄却）かつ 正規化前生 LUFS 乖離アラート監視
- **人間 A/B/X 聴感ゲート（絶対遵守事項：Original-Anchored Direct Comparison）**:
  - **ユーザーはあくまで「オリジナル」の音源とだけでしか比較しない**。研究開発や内部較正（R3〜R4）のためにピッチ計算や補助変換を用いても、人間が耳で判断する最終 A/B 比較画面では以下の **2 本の純粋比較のみ** を許す（他曲・別フレーズ・勝手なピッチ上げとの混在比較を厳禁とする）：
    1. **🎯 原曲オリジナル直接比較（Original-Timeline Synced A/B）**: `Golden 原曲ミックス / 原曲抽出ロボット声` と **完全同一タイムライン・同一歌詞・同一音程** を持つ原曲相当ドライ再現ベースに ROBOVOX-64 を適用し、15ms 同期切替で直接聴き比べる。
    2. **🎙️ 入力ボイス比較（Original Input Pitch-Preserved A/B）**: ユーザー手元の生声／テスト音声を基準 A としたときは、**入力されたオリジナル話者の音高（±1.5 半音以内）・自然なフォルマント（チップマンク変形なし）を厳密維持** し、他曲基準を混ぜずに同一音声上で比較する。
  - `-16.0 LUFS` 厳密統一のブラウザコンソール（`ab_listening_console.html` / ダッシュボード）と 1 本通し比較リール WAV を出力し、ブラインド X 試聴と 5 段階星評価（`原曲らしさ / 音程の自然さ / 言葉の明瞭度`）を記録する。
  - **実装済み資産**: `build/poc_extraction/verification/evaluate_against_golden.py` および `build_ab_audition.py` により実働中。

### Stage R6：調査ドシエ ＆ 再現レシピ発行（Handoff Contract）
調査モードはすべての証跡と実行レシピを **2 種類の責務に分離して発行** する。

1. **開発者・品質保証用：`research_dossier.json`（Mode 2 には載せない重量アーカイブ）**
   - Stage R1 仮説カード、Golden Reference SHA256 参照、Stage R3 7 軸解剖値・能力ギャップ診断、Stage R4 最適化トレース、Stage R5 未知話者 4 軸スコア & 人間 A/B/X 評価履歴。
2. **Mode 2 ランタイム配布用：`.rvxprofile.json` / C++20 `PresetRecipe`（軽量・自己完結レシピ）**
   - `engine_id`（`Carrier-less` または `Carrier-Driven`）、`scale_id` & オクターブ追従設定、7 マクロ初期値、SR 非依存 EQ カーブ（`env_freqs_hz` + `residual_eq_36_db`）、および `loudness_trim_db`。

---

## 3. Mode 2：再現モードとの境界契約（Clean Contract）

Mode 2（詳細設計は [V2_FRAMEWORK_ARCHITECTURE.md](./V2_FRAMEWORK_ARCHITECTURE.md)）は、Mode 1 の重厚な調査成果を受け取る純粋な C++20 演奏・変換エンジンとして以下の契約のみを負う。

1. **AI・オフライン分離コードの完全排除**: Mode 2 は外部ライブラリや Python・推論モデルを一切含まない。
2. **レシピ一発再現**: `.rvxprofile.json` / `PresetRecipe` を読み込むと、`prepare(sampleRate, blockSize)` 内で現在ホストのサンプルレート（44.1 / 48 / 96 kHz）に合わせて残差 EQ フィルタを再合成し、設定済み `loudness_trim_db` とともにプリセット一発で即鳴らす。
3. **フィードバックループによる進化**: Mode 1 の Stage R3 が `capability_gap_report` を報告した声（例：サンプリング／スタッター、リングモジュレーター、デュアルエンジンブレンド等）だけが、Mode 2 の `src/dsp/engines/` へ新規 C++20 エンジンを追加する明確な要件仕様となる。

---

## 4. 現在の実装状況と次期ステップ（Mode 1 充実ロードマップ）

| Stage | 状態 | 現行コンポーネント / 次の改修対象 |
| :---: | :---: | :--- |
| **Stage R1** | 🛠️ **未実装（次期）** | 楽曲タイトル/機材から `hypothesis_card.json` を作る OSINT リサーチアダプタ |
| **Stage R2** | ✅ **実装済** | 第 1 段分離・検出パイプライン ＋ `lock_golden_references.py`（13 ファイル SHA256 固定） |
| **Stage R3** | 🛠️ **一部のみ（拡張対象）** | `dna_features.py` v2 を **7 軸フォレンジック解剖 ＋ 能力ギャップ診断** へ拡張 |
| **Stage R4** | ⚠️ **PoC v2（要改修）** | **Learning PoC v3** として MDL スケール実配線・Incumbent 保持・2D フォルマント損失を実装 |
| **Stage R5** | ✅ **実装済** | `evaluate_against_golden.py`（4 軸ゲート・履歴追跡）＋ `build_ab_audition.py`（A/B/X コンソール・リール WAV） |
| **Stage R6 & Mode 2** | 📐 **設計済** | 純 C++20 `.rvxprofile` ローダ・`VoiceAnalysisBus`・`VoiceEngineRouter` の段階実装（Strangler Phase 0〜3） |
