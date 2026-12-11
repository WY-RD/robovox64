# ROBOVOX-64「ラーニング段」実証実験レポート：音響 DNA 自動プロファイリング & `.rvxprofile` 生成 PoC

> [!IMPORTANT]
> **実証結論（Verdict: PROVEN）**: 前段で市販楽曲フルミックス（Daft Punk『Digital Love』／Zapp『Dance Floor』）から自動抽出したロボットボイス WAV を入力とし、**事前知識ゼロのブラインド最適化（約 35 秒 / 167 CLI 評価）で最適エンジン・7 マクロ・スケール・257-tap 最小位相 FIR 音響指紋を自動学習した `.rvxprofile` を生成できること** を実証しました。
> 英語・日本語の任意の生声に対して、未学習デフォルト比でスペクトル包絡 RMSE を **最大 78% 削減（9.79 dB → 2.17 dB）** し、既存の手動プリセットよりも実楽曲の音響 DNA に忠実なロボットボイスを一発で出力できました。

---

## 1. ラーニング・パイプラインのアーキテクチャ（4 段階自動同定）

```mermaid
flowchart LR
    Target["抽出済みロボットボイス WAV"] --> L1["Stage L1: Robot DNA v2 抽出<br>320-8000 Hz ケプストラム包絡 + 話者較正<br>ピッチ階段率 / S&H変調 / ステレオ幅"]
    L1 --> L2["Stage L2: 9アーキタイプ並列探索<br>ThreadPool(8) x build/robovox_cli (54評価)"]
    L2 -->|"上位2候補"| L3["Stage L3: Powell 連続最適化<br>7マクロノブ精密フィッティング"]
    L3 --> L4["Stage L4: 257-Tap 最小位相 FIR 指紋<br>EN/JA Universal Midpoint 残差設計"]
    L4 --> Prof[(".rvxprofile.json<br>エンジン + マクロ + スケール + FIR指紋")]
```

### PoC で解決した 2 つの技術課題
1. **話者・$F_0$ 依存の排除（Speaker-Calibrated DNA v2）**:
   - 高音域ボーカル（『Digital Love』$F_0 \approx 221\text{ Hz}$）の基音下限カットオフに引きずられないよう包絡比較帯域を **`320–8000 Hz`（36 対数ビン）** に設定し、プローブ話者固有の声道傾斜（`0.35 * (probe_base - univ_base)`）を差し引くことで、**日本語プローブから英語ターゲットを 4/5 ファミリー一致でブラインド復元** しました。
2. **257-Tap 最小位相 FIR によるギブス・ノッチ解消**:
   - 初期検証の 65-tap FIR（約 738 Hz 分解能）で発生した 750 Hz 付近の窓切り捨てノッチを、**257-tap 最小位相 FIR（約 187 Hz 分解能 @ 48 kHz）＋ Universal Midpoint（EN/JA 平均）残差設計** へ改修し、プリリンギングゼロのままターゲット包絡へ滑らかに収束させました。

---

## 2. 視覚検証エビデンス（スペクトル追従 & アブレーション）

![LTAS フォルマント/倍音包絡追従 & 257-Tap 最小位相 FIR 特性](../images/poc/profiler_ltas_and_fir_match.png)

---

![4条件アブレーション & 異言語ブラインド復元ベンチマーク](../images/poc/profiler_ablation_and_oracle.png)

---

## 3. 定量検証結果

### 3.1 Experiment 1: 異言語ブラインド復元テスト（英語ターゲット ← 日本語プローブ）
英語話者（[voice.wav](../../tests/fixtures/voice.wav)）の 5 種類の出力をラベル非公開で渡し、日本語話者プローブだけでエンジンファミリーを復元した結果（**ファミリー一致 4/5、距離削減 57.6%〜75.3%**）：

| ターゲットプリセット | 正解ファミリー | 学習同定アーキタイプ（ファミリー） | 一致 | DNA 距離変化 | 包絡 RMSE 変化 | 処理時間 |
| :--- | :---: | :--- | :---: | :---: | :---: | :---: |
| `11: DIGITAL LOVE` | `vocoder` | `osc3x_modern_glossy` (`vocoder`) | **OK** | `0.977 → 0.414` (`-57.6%`) | `6.00 → 2.61 dB` | 35.0 s |
| `12: DANCE FLOOR` | `talkbox` | `osc3x_retro` (`vocoder`) | MISS | `1.406 → 0.468` (`-66.7%`) | `6.95 → 2.22 dB` | 34.5 s |
| `02: ELECTRONIC APEMAN` | `speech_chip` | `speech_lsi` (`speech_chip`) | **OK** | `1.520 → 0.497` (`-67.3%`) | `8.58 → 2.44 dB` | 32.8 s |
| `16: BLUE DA BA DEE` | `cyber_vocal` | `euro_vocalist` (`cyber_vocal`) | **OK** | `1.781 → 0.440` (`-75.3%`) | `10.81 → 2.80 dB` | 36.1 s |
| `15: HARDER BETTER` | `talker_lpc` | `digitech_talker` (`talker_lpc`) | **OK** | `0.989 → 0.395` (`-60.1%`) | `6.37 → 3.07 dB` | 33.2 s |

### 3.2 Experiment 2: 実楽曲抽出コーパスから自動生成された `.rvxprofile`

| 項目 | Daft Punk『Digital Love』学習プロファイル | Zapp『Dance Floor』学習プロファイル |
| :--- | :--- | :--- |
| **出力ファイル** | [digital_love_learned.rvxprofile.json](../../build/poc_extraction/profiler/profiles/digital_love_learned.rvxprofile.json) | [dance_floor_learned.rvxprofile.json](../../build/poc_extraction/profiler/profiles/dance_floor_learned.rvxprofile.json) |
| **同定エンジン** | `euro_vocalist` (`--carrier vocalist --character modern`) | `korg_formant` (`--carrier korg --character modern`) |
| **自動推定スケール** | `Fixed Monotone (A)` ($F_0 = 221.2\text{ Hz}$) | `D Natural Minor` ($F_0 = 179.48\text{ Hz}$) |
| **学習マクロ値** | `robot=0.87`, `res=14.09`, `rate=151.3`, `formant=+2.44`, `cons=0.13`, `crush=0.71`, `chorus=0.36` | `robot=0.99`, `res=5.95`, `rate=141.7`, `formant=+1.19`, `cons=0.59`, `crush=0.21`, `chorus=0.70` |
| **所要時間 / 評価数** | `34.27 s` / `167` CLI 評価 | `37.83 s` / `167` CLI 評価 |

### 3.3 Experiment 3: 新規生声（英語 & 日本語）への一発変換 4 条件アブレーション（`raw_env_rmse_db`）

| ターゲット × 入力話者 | `01_default` | `02_macros_only` | `03_full_profile` (257-Tap FIR) | `04_factory_preset` (参考) |
| :--- | :---: | :---: | :---: | :---: |
| **Digital Love × 英語生声** | `8.93 dB` | `6.31 dB` | **`2.59 dB`** (`-71%`) | `7.95 dB` |
| **Digital Love × 日本語生声** | `9.79 dB` | `6.58 dB` | **`2.17 dB`** (`-78%`) | `8.74 dB` |
| **Dance Floor × 英語生声** | `5.43 dB` | `5.60 dB` | **`3.45 dB`** (`-36%`) | `5.60 dB` |
| **Dance Floor × 日本語生声** | `4.30 dB` | `2.66 dB` | **`2.73 dB`** (`-37%`) | `4.28 dB` |

*(注: `Dance Floor × 日本語生声` では Stage L3 時点で 2.66 dB まで収束しており、EN/JA 汎用 FIR 適用後も 2.73 dB とほぼ同等の高精度を維持しつつ、英語生声側を `5.60 → 3.45 dB` へ大幅改善しています。)*

---

## 4. 生成された試聴用 WAV ファイル一覧（48 kHz Stereo PCM16 / NaN・無音なし検証済）

- **Daft Punk『Digital Love』学習プロファイル変換結果**:
  - 英語生声 Full Profile: [digital_love_en/03_learned_full_profile.wav](../../build/poc_extraction/profiler/renders/digital_love_en/03_learned_full_profile.wav)（比較: [01_unlearned_default.wav](../../build/poc_extraction/profiler/renders/digital_love_en/01_unlearned_default.wav), [02_learned_macros_only.wav](../../build/poc_extraction/profiler/renders/digital_love_en/02_learned_macros_only.wav)）
  - 日本語生声 Full Profile: [digital_love_ja/03_learned_full_profile.wav](../../build/poc_extraction/profiler/renders/digital_love_ja/03_learned_full_profile.wav)（比較: [01_unlearned_default.wav](../../build/poc_extraction/profiler/renders/digital_love_ja/01_unlearned_default.wav), [02_learned_macros_only.wav](../../build/poc_extraction/profiler/renders/digital_love_ja/02_learned_macros_only.wav)）
- **Zapp『Dance Floor』学習プロファイル変換結果**:
  - 英語生声 Full Profile: [dance_floor_en/03_learned_full_profile.wav](../../build/poc_extraction/profiler/renders/dance_floor_en/03_learned_full_profile.wav)（比較: [01_unlearned_default.wav](../../build/poc_extraction/profiler/renders/dance_floor_en/01_unlearned_default.wav), [02_learned_macros_only.wav](../../build/poc_extraction/profiler/renders/dance_floor_en/02_learned_macros_only.wav)）
  - 日本語生声 Full Profile: [dance_floor_ja/03_learned_full_profile.wav](../../build/poc_extraction/profiler/renders/dance_floor_ja/03_learned_full_profile.wav)（比較: [01_unlearned_default.wav](../../build/poc_extraction/profiler/renders/dance_floor_ja/01_unlearned_default.wav), [02_learned_macros_only.wav](../../build/poc_extraction/profiler/renders/dance_floor_ja/02_learned_macros_only.wav)）

---

## 5. 回帰検証 & 本番 v2.0 統合への見通し

- **既存テスト**: `ctest --test-dir build --output-on-failure` — **16 / 16 Passed**（4.29 s）、`src/`・`tests/`・`presets/` は一切変更なし。
- **VST3/AU への組み込みコスト**: `.rvxprofile` の `spectral_fingerprint`（257-tap 最小位相 FIR）は C++20 `PostCharacterChain` 末尾にステレオ 257 タップのリングバッファ畳み込み（1 サンプルあたり 257 積和、ゼロヒープ確保）としてそのまま組み込み可能であり、**「音源なし・音源あり両対応の v2.0 フレームワーク ＋ 学習プロファイル一発読込」** の両輪が技術的に確立されました。
