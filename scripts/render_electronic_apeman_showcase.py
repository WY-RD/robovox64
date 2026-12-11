#!/usr/bin/env python3
"""
Render "Electronic Ape Man" & "Rydeen Joa" 15-Preset Showcase Demo for ROBOVOX-64.
Generates:
1. High-clarity English speech "Electronic Ape Man." via Samantha (mono 48kHz, clean RIFF PCM).
2. Dedicated "ジョア！" (Kyoko) + "Joa!" (Samantha) shout input & vocoded companion file
   (demo_audio/apeman_showcase/rydeen_joa_shout.wav) for Preset 14: RYDEEN JOA.
3. Fluent, natural Japanese announcements of preset name and acoustic features via Kyoko.
4. ROBOVOX-64 processed vocoder audio for all 15 factory presets.
5. Studio Loudness Normalization (Target RMS -18.0 dBFS, Peak headroom <= -1.5 dBFS)
   across both Japanese narration and all 15 robot vocoder clips for seamless acoustic comparison.
6. Individual composite audio files per preset in demo_audio/apeman_showcase/
7. Master concatenated sequence demo: demo_audio/robovox_apeman_showcase_all_presets.wav
8. Timetable and acoustic manifest: demo_audio/ROBOVOX_APEMAN_SHOWCASE_TIMETABLE.md
Zero overlap, zero clipping, zero howling, zero loudness shock, zero speaker playback.
"""

import os
import subprocess
import tempfile
import warnings
import numpy as np
import scipy.io.wavfile as wavfile

TARGET_SR = 48000
PRE_GAP = 0.5          # Lead-in silence (sec)
POST_ANN_GAP = 0.8     # Silence between Japanese announcement and vocoder (sec)
INTER_CLIP_GAP = 0.5   # Silence between Ape Man and Joa! inside Preset 14 (sec)
POST_PRESET_GAP = 1.0  # Silence between presets (sec)

TARGET_RMS_DB = -18.0  # Studio mastering reference RMS for consistent perceptual loudness
MAX_PEAK_DB = -1.5     # True peak ceiling to guarantee zero clipping

PHRASE_EN = "Electronic Ape Man."

PRESETS_DATA = [
    {
        "index": 1,
        "id": "default",
        "name": "01: STUDIO DEFAULT",
        "short_name": "STUDIO DEFAULT",
        "announcement": "プリセット1、スタジオ・デフォルト。現代的で透明感のある標準16バンド・ボコーダーです。自然なピッチ追従とクリアな母音明瞭度で、あらゆる楽曲に馴染むバランスの良いサウンドです。",
        "desc": "現代的でクリアな標準16バンド・ボコーダー。自然なピッチ追従と高い母音明瞭度。"
    },
    {
        "index": 2,
        "id": "apeman",
        "name": "02: ELECTRONIC APEMAN",
        "short_name": "ELECTRONIC APEMAN",
        "announcement": "プリセット2、エレクトロニック・エイプマン。カール・バルトスの代表曲を忠実に再現した決定版チューニングです。重低音チェスト共鳴と冷徹な機械パルスによる、完全ドライなヴィンテージ・スピーチチップ音です。",
        "desc": "Karl Bartos 決定版チューニング。重低音チェスト共鳴、狭パルス、完全ドライな機械音。"
    },
    {
        "index": 3,
        "id": "apeman_open",
        "name": "03: APEMAN OPEN (CLASSIC)",
        "short_name": "APEMAN OPEN",
        "announcement": "プリセット3、エイプマン・オープン。初期デジタル特有の冷たい輝きを持つ、開放されたダイレクトなスピーチチップ音です。音割れのない明瞭な子音発音を備えています。",
        "desc": "開放された声道によるダイレクトなスピーチチップ音。初期デジタルの冷たい輝き。"
    },
    {
        "index": 4,
        "id": "apeman_tube",
        "name": "04: APEMAN TUBE (CLEAN CHIP)",
        "short_name": "APEMAN TUBE",
        "announcement": "プリセット4、エイプマン・チューブ。クリーンな音声合成チップに、プラスチックチューブの管内共鳴を付加しました。温かみのあるアコースティックな響きが特徴です。",
        "desc": "クリーンな音声チップに管内共鳴を付加した温かみのあるプラスチックチューブ響き。"
    },
    {
        "index": 5,
        "id": "apeman_grit",
        "name": "05: APEMAN GRIT (CHIP)",
        "short_name": "APEMAN GRIT",
        "announcement": "プリセット5、エイプマン・グリット。12ビットDACビットクラッシュとアナログVCAの飽和感を強調した、荒々しく攻撃的なヴィンテージ・チップサウンドです。",
        "desc": "12-bit DACクラッシュとVCAサチュレーションによる、ダーティで攻撃的なヴィンテージ音。"
    },
    {
        "index": 6,
        "id": "apeman_ambient",
        "name": "06: APEMAN AMBIENT (3xOSC)",
        "short_name": "APEMAN AMBIENT",
        "announcement": "プリセット6、エイプマン・アンビエント。3基のデチューン・オシレーターと左右に広がるBBDアナログコーラスによる、空間的でリッチなスタジオ・アンビエントです。",
        "desc": "3基のデチューン・オシレーターとBBDアナログコーラスによる、ワイドな空間アンビエント。"
    },
    {
        "index": 7,
        "id": "apeman_midi",
        "name": "07: APEMAN VOCODER (MIDI)",
        "short_name": "APEMAN VOCODER",
        "announcement": "プリセット7、エイプマン・ボコーダー・MIDI。表情豊かなピッチベンド追従と高い音楽性を備え、シンセリードや歌唱演奏に最適な和音ボコーダーです。",
        "desc": "MIDI和音・単音演奏対応のヴィンテージ3xOscポリフォニック・ボコーダー。"
    },
    {
        "index": 8,
        "id": "electric_cafe",
        "name": "08: ELECTRIC CAFE 1986",
        "short_name": "ELECTRIC CAFE",
        "announcement": "プリセット8、エレクトリック・カフェ 1986。クラフトワーク1986年の名盤を象徴する、鋭い中域と無機質でリズミカルなコンピューターボイスです。",
        "desc": "Kraftwerk 1986年『Electric Cafe』の鋭い中域と無機質なコンピューター音声。"
    },
    {
        "index": 9,
        "id": "votrax_raw",
        "name": "09: VOTRAX SC-01 RAW",
        "short_name": "VOTRAX RAW",
        "announcement": "プリセット9、ヴォトラックス・エスシー01・ロー。初期音声合成チップ直結の、完全モノトーンな音素合成サウンドです。強烈なバズ音と金属的レゾナンスが響きます。",
        "desc": "完全100%モノトーン音素合成。強烈な12-bit DACバズと金属的レゾナンス。"
    },
    {
        "index": 10,
        "id": "kling_klang",
        "name": "10: KLING KLANG STRINGS",
        "short_name": "KLING KLANG STRINGS",
        "announcement": "プリセット10、クリング・クラング・ストリングス。重厚なストリングス風キャリアに深いステレオコーラスを重ねた、幻想的で広大なボコーダー・アンサンブルです。",
        "desc": "ストリングス風キャリアに深いアンサンブルコーラスを重ねた幻想的サウンド。"
    },
    {
        "index": 11,
        "id": "digital_love",
        "name": "11: DIGITAL LOVE",
        "short_name": "DIGITAL LOVE",
        "announcement": "プリセット11、デジタル・ラブ。ダフト・パンクの名曲を再現した、歌うトークボックス・ボコーダーです。Aメジャーの明るいピッチスナップと、光沢あるフォルマントが特徴です。",
        "desc": "Daft Punk『Digital Love』(2001) トークボックス。Aメジャー・クオンタイズと光沢フォルマント。"
    },
    {
        "index": 12,
        "id": "dance_floor",
        "name": "12: DANCE FLOOR",
        "short_name": "DANCE FLOOR",
        "announcement": "プリセット12、ダンス・フロア。ザップ＆ロジャー・トラウトマンの代名詞、ミニモーグとビニールチューブによるフィジカルモデリング・トークボックスです。力強い喉元バイトが炸裂します。",
        "desc": "MinimoogデュアルVCO＋1.6mビニールチューブ共鳴。Dマイナー・ペンタトニックの喉元バイト。"
    },
    {
        "index": 13,
        "id": "computer_love",
        "name": "13: COMPUTER LOVE FM",
        "short_name": "COMPUTER LOVE FM",
        "announcement": "プリセット13、コンピューター・ラブ・エフエム。ヤマハDX100の4オペレーターFM音源とビニールチューブ共鳴を融合した、ガラスのように透明で煌びやかな結晶サウンドです。",
        "desc": "Yamaha DX100 4-Op FM（Solid Bass）＋1.6mビニールチューブ共鳴のクリスタル結晶サウンド。"
    },
    {
        "index": 14,
        "id": "rydeen_joa",
        "name": "14: RYDEEN JOA",
        "short_name": "RYDEEN JOA",
        "announcement": "プリセット14、ライディーン・ジョア。YMOの名曲『ライディーン』中間部の象徴的な掛け声を再現した、コルグ PS-3100 3バンド・バクトロール共鳴フィルター・モードです。エレクトロニック・エイプマンに続き、ジョアの掛け声も実演します。",
        "desc": "細野晴臣氏所有 KORG PS-3100（KLM-62 3バンド並列バクトロール共鳴器）＋[o]→[a]フォルマントスイープ。"
    },
    {
        "index": 15,
        "id": "harder_better",
        "name": "15: HARDER BETTER TALKER",
        "short_name": "HBFS TALKER",
        "announcement": "プリセット15、ハーダー・ベター・トーカー。ダフト・パンクのハードウェア、デジテック・トーカーを再現した、24次LPCオールポール格子・広帯域ヌヴォ・モードです。14.5キロヘルツまでの澄んだ高域と明瞭な歯擦音バイパスを備えています。",
        "desc": "Daft Punk『HBFS』(2001) DigiTech Talker（ADSP-2186 24次 LPC NuVo、14.5 kHz 広帯域＋無声歯擦音バイパス）。"
    },
    {
        "index": 16,
        "id": "blue_da_ba_dee",
        "name": "16: BLUE DA BA DEE",
        "short_name": "BLUE 65",
        "announcement": "プリセット16、ブルー・ダ・バ・ディー。エッフェル65の代表曲を再現した、ユーロダンス・ボーカリスト、TD-PSOLA ピッチ同期ハーモナイザー・モードです。",
        "desc": "Eiffel 65『Blue (Da Ba Dee)』(1998) DigiTech MIDI Vocalist 系 TD-PSOLA Gマイナー量子化＋鼻腔サイバー・ポップ質感。"
    }
]


def normalize_loudness(audio: np.ndarray, target_rms_db: float = TARGET_RMS_DB, max_peak_db: float = MAX_PEAK_DB) -> np.ndarray:
    """
    Normalizes audio segment to target RMS loudness while guaranteeing peak headroom.
    Eliminates jarring volume discrepancies across presets and between narration/robot voice.
    """
    rms = np.sqrt(np.mean(audio ** 2))
    if rms <= 1e-9:
        return audio

    target_rms = 10.0 ** (target_rms_db / 20.0)
    gain = target_rms / rms

    scaled = audio * gain
    peak = np.max(np.abs(scaled))
    max_peak = 10.0 ** (max_peak_db / 20.0)

    if peak > max_peak:
        scaled = scaled * (max_peak / peak)

    return scaled


def synthesize_speech(text: str, voice: str, channels: int = 2, normalize: bool = True) -> np.ndarray:
    """Synthesize clean speech using macOS `say -o` and convert to 48kHz float32 array."""
    with tempfile.TemporaryDirectory() as td:
        aiff = os.path.join(td, "speech.aiff")
        wav_raw = os.path.join(td, "speech_raw.wav")
        subprocess.run(["say", "-v", voice, text, "-o", aiff], check=True)
        subprocess.run(["afconvert", "-f", "WAVE", "-d", "LEI16@48000", "-c", str(channels), aiff, wav_raw], check=True)
        with warnings.catch_warnings():
            warnings.simplefilter("ignore")
            _, data = wavfile.read(wav_raw)

        data_float = data.astype(np.float32) / 32768.0
        if normalize:
            return normalize_loudness(data_float, target_rms_db=TARGET_RMS_DB, max_peak_db=MAX_PEAK_DB)
        return data_float


def format_time(s: float) -> str:
    m = int(s // 60)
    sec = s % 60
    return f"{m:02d}:{sec:05.2f}"


def main():
    project_dir = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    cli_bin = os.path.join(project_dir, "build", "robovox_cli")
    if not os.path.exists(cli_bin):
        raise FileNotFoundError(f"CLI binary not found at {cli_bin}. Please run 'cmake --build build' first.")

    showcase_dir = os.path.join(project_dir, "demo_audio", "apeman_showcase")
    os.makedirs(showcase_dir, exist_ok=True)

    master_output_path = os.path.join(project_dir, "demo_audio", "robovox_apeman_showcase_all_presets.wav")
    timetable_path = os.path.join(project_dir, "demo_audio", "ROBOVOX_APEMAN_SHOWCASE_TIMETABLE.md")

    total_presets = len(PRESETS_DATA)

    print("================================================================================")
    print(f"  ROBOVOX-64: 'Electronic Ape Man' {total_presets} Presets Showcase Demo Generation")
    print("  Fluent Japanese Announcements -> ROBOVOX Robot Voice ('Electronic Ape Man' + 'Joa!')")
    print("  Mastering: Studio Loudness Balanced (Target RMS: -18.0 dBFS, Peak <= -1.5 dBFS)")
    print("================================================================================")

    # 1. Generate base vocal input: "Electronic Ape Man."
    base_voice_path = os.path.join(showcase_dir, "raw_voice_electronic_apeman.wav")
    print(f"\n[1/4] Generating clean base voice: '{PHRASE_EN}' (Samantha, 48kHz mono, pure RIFF)...")
    base_float = synthesize_speech(PHRASE_EN, voice="Samantha", channels=1, normalize=False)
    base_int16 = np.clip(base_float * 32767.0, -32768.0, 32767.0).astype(np.int16)
    wavfile.write(base_voice_path, TARGET_SR, base_int16)
    base_dur = len(base_int16) / TARGET_SR
    print(f"      Base vocal generated: {os.path.relpath(base_voice_path, project_dir)} ({base_dur:.2f}s, clean RIFF)")

    # 2. Generate dedicated "ジョア！ / Joa!" input & companion vocoder file for Preset 14
    joa_raw_path = os.path.join(showcase_dir, "raw_voice_rydeen_joa.wav")
    joa_voc_path = os.path.join(showcase_dir, "rydeen_joa_shout.wav")
    print("\n[2/4] Generating dedicated 'ジョア！ / Joa!' input & KORG PS-3100 Resonator showcase...")
    joa_ja = synthesize_speech("ジョアァー！", voice="Kyoko", channels=1, normalize=True)
    joa_gap = np.zeros(int(TARGET_SR * 0.35), dtype=np.float32)
    joa_en = synthesize_speech("Joa!", voice="Samantha", channels=1, normalize=True)
    joa_raw_float = np.concatenate([joa_ja, joa_gap, joa_en], axis=0)
    joa_raw_int16 = np.clip(joa_raw_float * 32767.0, -32768.0, 32767.0).astype(np.int16)
    wavfile.write(joa_raw_path, TARGET_SR, joa_raw_int16)

    res_joa = subprocess.run(
        [cli_bin, "--in", joa_raw_path, "--out", joa_voc_path, "--preset", "rydeen_joa", "--normalize-input", "-12"],
        capture_output=True,
        text=True,
    )
    if res_joa.returncode != 0:
        raise RuntimeError(f"CLI failed for rydeen_joa shout: {res_joa.stderr}\n{res_joa.stdout}")
    with warnings.catch_warnings():
        warnings.simplefilter("ignore")
        _, joa_voc_data = wavfile.read(joa_voc_path)
    joa_voc_float = joa_voc_data.astype(np.float32) / 32768.0
    if joa_voc_float.ndim == 1:
        joa_voc_float = np.column_stack([joa_voc_float, joa_voc_float])
    joa_voc_norm = normalize_loudness(joa_voc_float, target_rms_db=TARGET_RMS_DB, max_peak_db=MAX_PEAK_DB)
    joa_voc_int16 = np.clip(joa_voc_norm * 32767.0, -32768.0, 32767.0).astype(np.int16)
    wavfile.write(joa_voc_path, TARGET_SR, joa_voc_int16)
    print(f"      Companion shout saved: {os.path.relpath(joa_voc_path, project_dir)} ({len(joa_voc_int16)/TARGET_SR:.2f}s)")

    track_segments = []
    timestamps = []
    current_sample = 0

    # Lead-in silence
    lead_in = np.zeros((int(TARGET_SR * PRE_GAP), 2), dtype=np.float32)
    track_segments.append(lead_in)
    current_sample += len(lead_in)

    print(f"\n[3/4] Processing {total_presets} Factory Presets (with Studio Loudness Normalization)...")

    for p in PRESETS_DATA:
        idx = p["index"]
        name = p["name"]
        pid = p["id"]
        ann = p["announcement"]
        print(f"\n  --- [{idx:02d}/{total_presets}] {name} ---")
        print(f"      アナウンス: {ann}")

        ann_start_s = current_sample / TARGET_SR

        # 1. Synthesize Japanese Announcement (stereo, normalized to -18 dBFS RMS)
        ann_audio = synthesize_speech(ann, voice="Kyoko", channels=2, normalize=True)
        track_segments.append(ann_audio)
        current_sample += len(ann_audio)

        # 2. Silence gap 1 (between announcement and vocoder)
        gap1 = np.zeros((int(TARGET_SR * POST_ANN_GAP), 2), dtype=np.float32)
        track_segments.append(gap1)
        current_sample += len(gap1)

        vocoder_start_s = current_sample / TARGET_SR

        # 3. Render ROBOVOX-64 vocoder voice ("Electronic Ape Man.")
        vocoder_only_path = os.path.join(showcase_dir, f"vocoder_{idx:02d}_{pid}.wav")
        cmd = [
            cli_bin,
            "--in", base_voice_path,
            "--out", vocoder_only_path,
            "--preset", pid,
            "--normalize-input", "-12"
        ]
        res = subprocess.run(cmd, capture_output=True, text=True)
        if res.returncode != 0:
            raise RuntimeError(f"CLI failed for preset {pid}: {res.stderr}\n{res.stdout}")

        with warnings.catch_warnings():
            warnings.simplefilter("ignore")
            _, voc_data = wavfile.read(vocoder_only_path)
        voc_float = voc_data.astype(np.float32) / 32768.0
        if voc_float.ndim == 1:
            voc_float = np.column_stack([voc_float, voc_float])

        voc_norm = normalize_loudness(voc_float, target_rms_db=TARGET_RMS_DB, max_peak_db=MAX_PEAK_DB)
        voc_int16 = np.clip(voc_norm * 32767.0, -32768.0, 32767.0).astype(np.int16)
        wavfile.write(vocoder_only_path, TARGET_SR, voc_int16)

        # For Preset 14 (rydeen_joa), append a 0.5s clean gap + the iconic "ジョア！ / Joa!" demonstration
        if pid == "rydeen_joa":
            inter_gap = np.zeros((int(TARGET_SR * INTER_CLIP_GAP), 2), dtype=np.float32)
            demo_payload = np.concatenate([voc_norm, inter_gap, joa_voc_norm], axis=0)
        else:
            demo_payload = voc_norm

        track_segments.append(demo_payload)
        current_sample += len(demo_payload)

        vocoder_end_s = current_sample / TARGET_SR

        # Save individual preset comparison WAV [Announce + Gap + Normalized Vocoder (+ Joa! on 14)]
        indiv_track = np.concatenate([ann_audio, gap1, demo_payload], axis=0)
        indiv_path = os.path.join(showcase_dir, f"preset_{idx:02d}_{pid}.wav")
        indiv_int16 = np.clip(indiv_track * 32767.0, -32768.0, 32767.0).astype(np.int16)
        wavfile.write(indiv_path, TARGET_SR, indiv_int16)

        # 4. Silence gap 2 (between presets)
        gap2 = np.zeros((int(TARGET_SR * POST_PRESET_GAP), 2), dtype=np.float32)
        track_segments.append(gap2)
        current_sample += len(gap2)

        v_peak_db = 20.0 * np.log10(max(np.max(np.abs(voc_norm)), 1e-9))
        v_rms_db = 20.0 * np.log10(max(np.sqrt(np.mean(voc_norm ** 2)), 1e-9))

        timestamps.append({
            "index": idx,
            "name": name,
            "short_name": p["short_name"],
            "id": pid,
            "ann_start": format_time(ann_start_s),
            "ann_start_s": ann_start_s,
            "voc_start": format_time(vocoder_start_s),
            "voc_start_s": vocoder_start_s,
            "voc_end": format_time(vocoder_end_s),
            "voc_end_s": vocoder_end_s,
            "indiv_file": os.path.relpath(indiv_path, project_dir),
            "vocoder_file": os.path.relpath(vocoder_only_path, project_dir),
            "voc_peak_db": v_peak_db,
            "voc_rms_db": v_rms_db,
            "announcement": ann,
            "desc": p["desc"]
        })
        print(f"      タイムライン: 説明開始 @ {format_time(ann_start_s)} | ロボット実演 @ {format_time(vocoder_start_s)} ~ {format_time(vocoder_end_s)} [Peak: {v_peak_db:.2f} dBFS, RMS: {v_rms_db:.2f} dBFS]")

    # 4. Concatenate Master Track
    print("\n[4/4] Assembling Master Track & Generating Timetable...")
    full_track = np.concatenate(track_segments, axis=0)
    full_peak = np.max(np.abs(full_track))
    full_peak_db = 20.0 * np.log10(max(full_peak, 1e-9))
    full_rms = np.sqrt(np.mean(full_track ** 2))
    full_rms_db = 20.0 * np.log10(max(full_rms, 1e-9))
    total_sec = len(full_track) / TARGET_SR

    full_int16 = np.clip(full_track * 32767.0, -32768.0, 32767.0).astype(np.int16)
    wavfile.write(master_output_path, TARGET_SR, full_int16)

    print("\n================================================================================")
    print("  マスター音源生成完了 (Master Audio Rendered)")
    print(f"  - 保存先ファイル:   {os.path.relpath(master_output_path, project_dir)}")
    print(f"  - 総再生時間:       {format_time(total_sec)} ({total_sec:.2f} 秒)")
    print(f"  - ピークレベル:     {full_peak_db:.2f} dBFS (クリッピング 0, ヘッドルーム十分)")
    print(f"  - RMS レベル:       {full_rms_db:.2f} dBFS (スタジオ均一ラウドネス)")
    print(f"  - プリセット個別:   demo_audio/apeman_showcase/ (全{total_presets}ファイル + rydeen_joa_shout.wav)")
    print("================================================================================")

    # Generate Markdown Timetable
    with open(timetable_path, "w", encoding="utf-8") as f:
        f.write(f"# ROBOVOX-64 「Electronic Ape Man」全{total_presets}プリセット聴感比較デモ タイムテーブル\n\n")
        f.write("- **入力フレーズ**: `\"Electronic Ape Man.\"` (Samantha 音声, 48,000 Hz / Mono) ＋ プリセット14専用 `\"ジョア！ / Joa!\"`\n")
        f.write("- **解説ナレーション**: Kyoko (日本語, スタジオ均一ラウドネス RMS: -18.0 dBFS)\n")
        f.write(f"- **マスター音源ファイル**: `demo_audio/{os.path.basename(master_output_path)}`\n")
        f.write("- **ライディーン「ジョア！」単体ファイル**: `demo_audio/apeman_showcase/rydeen_joa_shout.wav`\n")
        f.write(f"- **総再生時間**: `{format_time(total_sec)}` ({total_sec:.2f} 秒)\n")
        f.write(f"- **音響スペック**: 48,000 Hz / 16-bit Stereo PCM (Peak: {full_peak_db:.2f} dBFS, RMS: {full_rms_db:.2f} dBFS)\n")
        f.write(f"- **マスタリング設計**: ナレーションとボコーダー実演、および全{total_presets}プリセット間の音量をRMS -18.0 dBFS（True Peak <= -1.5 dBFS）で厳密に均一化。音量ショック・耳への急峻な負担を完全に排除。\n")
        f.write("- **無音分離設計**: アナウンスとロボット実演の間に 0.8秒、各プリセット間に 1.0秒の完全無音を挿入。**重なり・ハウリング・音響汚染は 100% ゼロ**。\n\n")
        f.write("## タイムテーブル一覧\n\n")
        f.write("| # | プリセット正式名称 | 識別子 | 日本語解説開始 | ロボット実演開始 | 実演終了 | 個別試聴ファイル | ロボット単体音源 | 音響特性サマリー |\n")
        f.write("| :-: | :--- | :--- | :-: | :-: | :-: | :---: | :---: | :--- |\n")
        for t in timestamps:
            f.write(f"| **{t['index']:02d}** | **{t['name']}** | `{t['id']}` | `{t['ann_start']}` | `{t['voc_start']}` | `{t['voc_end']}` | [`{os.path.basename(t['indiv_file'])}`]({t['indiv_file']}) | [`{os.path.basename(t['vocoder_file'])}`]({t['vocoder_file']}) | {t['desc']} |\n")
        f.write("\n## 各プリセットの日本語解説テキスト\n\n")
        for t in timestamps:
            f.write(f"### {t['name']} (`{t['id']}`)\n")
            f.write(f"- **日本語説明**: 「{t['announcement']}」\n")
            f.write(f"- **音響特性**: {t['desc']}\n")
            f.write(f"- **個別音源 (解説＋実演)**: `{t['indiv_file']}`\n")
            f.write(f"- **ロボット実演単体**: `{t['vocoder_file']}`\n")
            if t["id"] == "rydeen_joa":
                f.write("- **「ジョア！」専用実演音源**: `demo_audio/apeman_showcase/rydeen_joa_shout.wav`\n")
            f.write("\n")
        f.write("## 視聴・再生コマンド例\n\n")
        f.write("```bash\n")
        f.write(f"# 全{total_presets}プリセット通し再生\n")
        f.write("python3 scripts/play_apeman_showcase.py\n\n")
        f.write("# 個別プリセット再生（解説＋ロボット実演）\n")
        f.write("python3 scripts/play_apeman_showcase.py --preset 14\n")
        f.write("python3 scripts/play_apeman_showcase.py --preset rydeen_joa\n\n")
        f.write("# 14: RYDEEN JOA の「ジョア！ / Joa!」掛け声単体を試聴\n")
        f.write("python3 scripts/play_apeman_showcase.py --joa\n\n")
        f.write("# ロボットボイス実演のみを即座に試聴（解説スキップ）\n")
        f.write("python3 scripts/play_apeman_showcase.py --preset 2 --robot-only\n")
        f.write("python3 scripts/play_apeman_showcase.py --preset rydeen_joa --robot-only\n\n")
        f.write("# 原音（Samanthaのクリーン音声）の確認\n")
        f.write("python3 scripts/play_apeman_showcase.py --raw\n")
        f.write("```\n")

    print(f"  タイムテーブル保存完了: {os.path.relpath(timetable_path, project_dir)}")


if __name__ == "__main__":
    main()
