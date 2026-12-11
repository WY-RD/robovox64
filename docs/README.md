# ROBOVOX-64 v3.3.0 ドキュメント総索引 (Documentation Index)

> **原点コンセプト：「あの曲の、あのロボボイスを再現したい！」 (*"I want THAT robot voice from THAT song!"*)**  
> YMO『テクノポリス』、Kraftwerk、Zapp & Roger（トークボックス）、Daft Punk——あの名曲のロボットボイスを、複雑なパッチングなしで直感的かつ手軽に手に入れるためのドキュメント総索引です。

**ROBOVOX-64**（Model RV-64 — Vintage-to-Modern Robot Voice Vocoder & Any-Song Robot Voice Forge）の確定仕様書、アーキテクチャ設計書、実機回路図・商用VST調査、UIオーディション、Mode 1 楽曲分離・音響DNA学習 PoC、および実装ウォークスルーの公式ドキュメント一覧です。

---

## 1. 確定仕様・基本設計（Core Specifications & Architecture）

| ドキュメント | 内容 | ステータス |
| :--- | :--- | :---: |
| [MASTER_SPECIFICATION.md](./MASTER_SPECIFICATION.md) | `v3.0.0` マスター仕様書（コンセプト・Dual-Plane契約・APVTS全12パラメータ・16ファクトリープリセット・4層DSP） | **確定 (`v3.0.0`)** |
| [SPECIFICATION.md](../SPECIFICATION.md) | 製品技術仕様書（信号経路・レイテンシ契約・VST3/AU/Standalone/CLI 仕様・リアルタイム不変条件） | **確定 (`v3.0.0`)** |
| [CONCEPT_DEFINITION.md](./CONCEPT_DEFINITION.md) | コアコンセプト定義書（One-Click Instant Robot / Carrier-Optional 原則 / Non-Goals） | **確定** |
| [V2_FRAMEWORK_ARCHITECTURE.md](./V2_FRAMEWORK_ARCHITECTURE.md) | `v2.0.0` Carrier-Optional 4層 DSP フレームワーク設計書（`VoiceAnalysisBus` / `VoiceEngineRouter` / `PostCharacterChain`） | **実装・検証済** |
| [TWO_MODE_RESEARCH_ARCHITECTURE.md](./TWO_MODE_RESEARCH_ARCHITECTURE.md) | Mode 1（徹底調査・6ステージ解剖パイプライン）と Mode 2（即時再現）の境界契約設計書 | **確定** |

---

## 2. ユーザー向けマニュアル & カタログ（User Guides & Catalog）

| ドキュメント | 内容 |
| :--- | :--- |
| [README.md (English)](../README.md) | English GitHub landing page, concept story, `[SONG LEARN]` / `[BROWSE]`, build & CLI guide |
| [README.ja.md (日本語)](../README.ja.md) | 日本語版プロジェクト概要・原点ストーリー・ビルド・CLI・メンテナンス方針 |
| [USER_MANUAL_JA.md](./USER_MANUAL_JA.md) | 日本語公式ユーザーマニュアル原本 |
| [MANUAL.md](../MANUAL.md) | 操作マニュアル・FL Studio / Logic Pro / Ableton Live ルーティング・Q&A |
| [CATALOG.md](../CATALOG.md) | 全16ファクトリープリセット音響カタログ・SHA256 リファレンス |

---

## 3. 調査・計画・UIオーディション・実装ウォークスルー（Research, UX & Walkthrough）

| ドキュメント | 内容 |
| :--- | :--- |
| [VST_AND_HARDWARE_SCHEMATICS_RESEARCH.md](./VST_AND_HARDWARE_SCHEMATICS_RESEARCH.md) | 商用9 VST（VocalSynth 2, OVox, Synplant 2 Genopatch, Nectar 4 等）比較 ＆ 実機8系統回路図・サービスマニュアル調査 |
| [BRUSHUP_IMPLEMENTATION_PLAN.md](./BRUSHUP_IMPLEMENTATION_PLAN.md) | `v1.2.0` → `v2.0.0` ブラッシュアップ実装計画（Track 1〜3・承認・完了済） |
| [UI_AUDITION_REPORT.md](./UI_AUDITION_REPORT.md) | 4スキン統合UIオーディション・3層感覚ラベル・`CandidateTree`・`Touch-to-Explain` 設計決定報告 |
| [EVOLUTION_WALKTHROUGH_V120_V200.md](./EVOLUTION_WALKTHROUGH_V120_V200.md) | `v1.2.0`（Track 1+2）＆ `v2.0.0`（Track 3）全実装・CTest 19/19・Plugin 21/21・SHA256 16/16 完全一致ウォークスルー |
| [EVOLUTION_WALKTHROUGH_V300_ANY_SONG.md](./EVOLUTION_WALKTHROUGH_V300_ANY_SONG.md) | `v3.0.0`（Any-Song Robot Twin）Phase 1〜4 全実装・CTest 20/20 & 22/22・SHA256 16/16・`auval` 合格ウォークスルー |
| [CARRIER_OSCILLATOR_PHYSICAL_MODELING_RESEARCH.md](./CARRIER_OSCILLATOR_PHYSICAL_MODELING_RESEARCH.md) | `v1.1.0` キャリア発振器・実機回路準物理モデリング技術白書 |

---

## 4. Mode 1 楽曲分離・音響DNA学習 PoC レポート（`docs/poc/`）

| ドキュメント | 内容 |
| :--- | :--- |
| [01_ROBOT_VOICE_EXTRACTION_POC.md](./poc/01_ROBOT_VOICE_EXTRACTION_POC.md) | SOTA ボーカル分離（Mel-Band RoFormer + BS-RoFormer-SW）による『Digital Love』＆『More Bounce to the Ounce』ロボットボイス抽出 PoC |
| [02_ROBOT_VOICE_LEARNING_POC.md](./poc/02_ROBOT_VOICE_LEARNING_POC.md) | 抽出ステムからの LTAS / FIR / スケール量子化 / ゼロ仮定アブレーション学習 PoC |
| [03_GOLDEN_REFERENCE_VERIFICATION.md](./poc/03_GOLDEN_REFERENCE_VERIFICATION.md) | Original-Anchored 4軸客観ゲート ＆ A/B/X 耳判定コンソール設計・検証レポート |
| [04_DIGITAL_LOVE_TWO_MODE_POC.md](./poc/04_DIGITAL_LOVE_TWO_MODE_POC.md) | 2モード設計による『Digital Love』Stage R1〜R6 フォレンジック実証 PoC（v2 vs v3 収束比較） |

---

## 5. ビジュアル・回路図アセット（`docs/images/`）

- `./images/audition/` — 4スキン統合 UI スナップショット（`01_skin_light_tweaked.png` 〜 `10_preset_browser_drawer.png`）
- `./images/schematics/` — ハードウェア回路図・フィルター特性図（`sennheiser_vsm201_*`, `heil_talkbox_project195_*`）
- `./images/poc/` — Mode 1 PoC 計測チャート（SOTA 分離比較、LTAS/FIR、4軸スコアカード等 7枚）
