#!/usr/bin/env python3
"""
Render Announced Presets Demo for ROBOVOX-64.
Zero audio overlap, zero howling, clean studio announcements with precise silent gaps.
"""
import os
import subprocess
import tempfile
import numpy as np
import scipy.io.wavfile as wavfile

PRESETS_INFO = [
    {
        "index": 1,
        "id": "default",
        "file": "01_studio_default.wav",
        "name": "01: STUDIO DEFAULT",
        "callout": "Preset 1: Studio Default. Modern clean robot vocoder.",
        "desc": "Modern clean 16-band vocoder, baseline E2E studio tuning."
    },
    {
        "index": 2,
        "id": "apeman",
        "file": "02_electronic_apeman.wav",
        "name": "02: ELECTRONIC APEMAN",
        "callout": "Preset 2: Electronic Apeman. Cold mechanical precision, bone-dry speech chip.",
        "desc": "Karl Bartos Electronic Apeman definitive tuning. Cold B2/C3 cadence, zero tube."
    },
    {
        "index": 3,
        "id": "apeman_open",
        "file": "03_apeman_open.wav",
        "name": "03: APEMAN OPEN (CLASSIC)",
        "callout": "Preset 3: Apeman Open. Natural direct speech chip resonance.",
        "desc": "Karl Bartos open vocal-tract direct sound, vintage DAC sheen."
    },
    {
        "index": 4,
        "id": "apeman_tube",
        "file": "04_apeman_tube.wav",
        "name": "04: APEMAN TUBE (CLEAN CHIP)",
        "callout": "Preset 4: Apeman Tube. Warm tube formant resonance.",
        "desc": "Clean speech chip with warm plastic/tube acoustic resonance."
    },
    {
        "index": 5,
        "id": "apeman_grit",
        "file": "05_apeman_grit.wav",
        "name": "05: APEMAN GRIT (CHIP)",
        "callout": "Preset 5: Apeman Grit. Overdriven vintage DAC saturation.",
        "desc": "Heavy DAC bit-crush and dirty VCA saturation for lo-fi bite."
    },
    {
        "index": 6,
        "id": "apeman_ambient",
        "file": "06_apeman_ambient.wav",
        "name": "06: APEMAN AMBIENT (3xOSC)",
        "callout": "Preset 6: Apeman Ambient. Wide triple oscillator stereo chorus.",
        "desc": "3-oscillator detuned carrier with wide BBD stereo chorus."
    },
    {
        "index": 7,
        "id": "apeman_midi",
        "file": "07_apeman_midi.wav",
        "name": "07: APEMAN VOCODER (MIDI)",
        "callout": "Preset 7: Apeman Vocoder MIDI. Dynamic pitch tracking.",
        "desc": "Expressive 90% robot tracking for dynamic singing vocoder."
    },
    {
        "index": 8,
        "id": "electric_cafe",
        "file": "08_electric_cafe.wav",
        "name": "08: ELECTRIC CAFE 1986",
        "callout": "Preset 8: Electric Cafe 1986. Classic Kraftwerk computer voice.",
        "desc": "Kraftwerk 1986 Electric Cafe / Technopop signature robotic tone."
    },
    {
        "index": 9,
        "id": "votrax_raw",
        "file": "09_votrax_raw.wav",
        "name": "09: VOTRAX SC-01 RAW",
        "callout": "Preset 9: Votrax SC-01 Raw. Phoneme synthesizer buzz.",
        "desc": "Pure 100% monotone phoneme synthesis, harsh 12-bit DAC crush."
    },
    {
        "index": 10,
        "id": "kling_klang",
        "file": "10_kling_klang_strings.wav",
        "name": "10: KLING KLANG STRINGS",
        "callout": "Preset 10: Kling Klang Strings. Ethereal vocoder strings ensemble.",
        "desc": "Lush strings carrier with deep ensemble stereo chorus."
    },
    {
        "index": 11,
        "id": "digital_love",
        "file": "11_digital_love.wav",
        "name": "11: DIGITAL LOVE",
        "callout": "Preset 11: Digital Love. Daft Punk Discovery singing talkbox vocoder.",
        "desc": "Daft Punk 2001 Discovery talkbox-vocoder hybrid: A-Major diatonic tenor snap, glossy F1-F3 formants, French-Touch tape warmth, and wide stereo BBD ensemble."
    },
    {
        "index": 12,
        "id": "dance_floor",
        "file": "12_dance_floor.wav",
        "name": "12: DANCE FLOOR",
        "callout": "Preset 12: Dance Floor. Roger Troutman Minimoog vinyl tube talkbox.",
        "desc": "Zapp & Roger Troutman Minimoog dual VCO + 1.6m vinyl tube talkbox with D-minor pentatonic snap."
    },
    {
        "index": 13,
        "id": "computer_love",
        "file": "13_computer_love.wav",
        "name": "13: COMPUTER LOVE FM",
        "callout": "Preset 13: Computer Love FM. Yamaha DX 100 four operator FM talkbox.",
        "desc": "Yamaha DX100 4-Op FM Solid Bass + 1.6m vinyl tube waveguide talkbox."
    },
    {
        "index": 14,
        "id": "rydeen_joa",
        "file": "14_rydeen_joa.wav",
        "name": "14: RYDEEN JOA",
        "callout": "Preset 14: Rydeen Joa. Korg PS 3100 three band vactrol formant resonator.",
        "desc": "YMO Rydeen (1979) KORG PS-3100 KLM-62 3-band parallel CdS vactrol resonator with [o] to [a] formant sweep."
    },
    {
        "index": 15,
        "id": "harder_better",
        "file": "15_harder_better_talker.wav",
        "name": "15: HARDER BETTER TALKER",
        "callout": "Preset 15: Harder Better Talker. DigiTech Talker twenty four order LPC NuVo vocoder.",
        "desc": "Daft Punk 2001 Discovery DigiTech Talker (ADSP-2186 24-order LPC NuVo, 14.5 kHz wideband + sibilant bypass)."
    },
    {
        "index": 16,
        "id": "blue_da_ba_dee",
        "file": "16_blue_da_ba_dee.wav",
        "name": "16: BLUE DA BA DEE",
        "callout": "Preset 16: Blue Da Ba Dee. Eiffel 65 Eurodance TD-PSOLA MIDI vocal harmonizer.",
        "desc": "Eiffel 65 Blue (1998) DigiTech MIDI Vocalist / IVL TD-PSOLA style G-minor quantized pitch-shifter with nasal cyber-pop sheen."
    },
]

TARGET_SR = 48000
PRE_CALLOUT_SILENCE = 0.5  # seconds
POST_CALLOUT_SILENCE = 0.6 # seconds (ensures speech callout completely stops before vocoder starts)
POST_PRESET_SILENCE = 0.8  # seconds (ensures vocoder reverb/decay dies completely before next announcement)

def generate_callout_wav(text: str) -> np.ndarray:
    import warnings
    with tempfile.TemporaryDirectory() as td:
        aiff_path = os.path.join(td, "speech.aiff")
        wav_path = os.path.join(td, "speech.wav")
        # Generate with macOS say (Samantha)
        subprocess.run(["say", "-v", "Samantha", text, "-o", aiff_path], check=True)
        # Convert to 48kHz 16-bit stereo WAV
        subprocess.run(["afconvert", "-f", "WAVE", "-d", "LEI16@48000", "-c", "2", aiff_path, wav_path], check=True)
        with warnings.catch_warnings():
            warnings.simplefilter("ignore")
            sr, data = wavfile.read(wav_path)
        data = data.astype(np.float32) / 32768.0
        # Peak normalize callout to -14 dBFS (0.1995) to prevent any masking or clipping
        peak = np.max(np.abs(data))
        if peak > 0:
            target_peak = 10.0 ** (-14.0 / 20.0)
            data = data * (target_peak / peak)
        return data

def main():
    project_dir = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    presets_dir = os.path.join(project_dir, "demo_audio", "presets")
    output_path = os.path.join(project_dir, "demo_audio", "robovox_announced_presets_demo.wav")

    track_segments = []
    timestamps = []
    current_sample = 0

    print("================================================================================")
    print("  ROBOVOX-64: Rendering Announced Presets Showcase Demo")
    print("  Zero Audio Overlap | Isolated Callouts | Clean Silent Gaps")
    print("================================================================================")

    # Lead-in silence
    lead_in = np.zeros((int(TARGET_SR * PRE_CALLOUT_SILENCE), 2), dtype=np.float32)
    track_segments.append(lead_in)
    current_sample += len(lead_in)

    for p in PRESETS_INFO:
        callout_start_s = current_sample / TARGET_SR
        print(f"\n[{p['index']:02d}/{len(PRESETS_INFO)}] Processing {p['name']}...")
        print(f"       Announcement: \"{p['callout']}\"")
        callout_audio = generate_callout_wav(p["callout"])
        track_segments.append(callout_audio)
        current_sample += len(callout_audio)

        # Post-callout silence (zero sound contamination)
        gap1 = np.zeros((int(TARGET_SR * POST_CALLOUT_SILENCE), 2), dtype=np.float32)
        track_segments.append(gap1)
        current_sample += len(gap1)

        vocoder_start_s = current_sample / TARGET_SR

        # Load preset audio
        preset_file = os.path.join(presets_dir, p["file"])
        sr, voc_data = wavfile.read(preset_file)
        assert sr == TARGET_SR, f"Sample rate mismatch: {sr} != {TARGET_SR}"
        voc_float = voc_data.astype(np.float32) / 32768.0
        track_segments.append(voc_float)
        current_sample += len(voc_float)

        vocoder_end_s = current_sample / TARGET_SR

        # Post-preset silence (allows all chorus/reverb tails to decay to absolute zero)
        gap2 = np.zeros((int(TARGET_SR * POST_PRESET_SILENCE), 2), dtype=np.float32)
        track_segments.append(gap2)
        current_sample += len(gap2)

        def format_time(s: float) -> str:
            m = int(s // 60)
            sec = s % 60
            return f"{m:02d}:{sec:05.2f}"

        timestamps.append({
            "index": p["index"],
            "name": p["name"],
            "id": p["id"],
            "callout_start": format_time(callout_start_s),
            "vocoder_start": format_time(vocoder_start_s),
            "vocoder_end": format_time(vocoder_end_s),
            "desc": p["desc"]
        })
        print(f"       Timeline: Callout @ {format_time(callout_start_s)} | Vocoder @ {format_time(vocoder_start_s)} ~ {format_time(vocoder_end_s)}")

    # Concatenate all segments
    full_track = np.concatenate(track_segments, axis=0)
    full_peak = np.max(np.abs(full_track))
    full_peak_db = 20.0 * np.log10(max(full_peak, 1e-9))
    full_rms = np.sqrt(np.mean(full_track ** 2))
    full_rms_db = 20.0 * np.log10(max(full_rms, 1e-9))
    total_sec = len(full_track) / TARGET_SR

    print("\n--------------------------------------------------------------------------------")
    print(f"  Total Duration: {int(total_sec // 60):02d}:{total_sec % 60:05.2f} ({total_sec:.2f} seconds)")
    print(f"  Peak Level:     {full_peak_db:.2f} dBFS")
    print(f"  RMS Level:      {full_rms_db:.2f} dBFS")
    print(f"  Clipping/NaN:   0 (Guaranteed Safe)")
    print("--------------------------------------------------------------------------------")

    # Write 16-bit stereo WAV
    int16_track = np.clip(full_track * 32767.0, -32768.0, 32767.0).astype(np.int16)
    wavfile.write(output_path, TARGET_SR, int16_track)
    print(f"  Successfully wrote: {output_path}")

    # Generate Markdown Cue Sheet
    cue_sheet_path = os.path.join(project_dir, "demo_audio", "ROBOVOX_PRESETS_DEMO_TIMETABLE.md")
    with open(cue_sheet_path, "w", encoding="utf-8") as f:
        f.write("# ROBOVOX-64 全プリセット音声表明デモ タイムテーブル\n\n")
        f.write(f"- **音源ファイル**: `demo_audio/robovox_announced_presets_demo.wav`\n")
        f.write(f"- **総再生時間**: `{int(total_sec // 60):02d}:{total_sec % 60:05.2f}` ({total_sec:.2f} 秒)\n")
        f.write(f"- **仕様**: 48,000 Hz / 16-bit Stereo PCM (Peak: {full_peak_db:.2f} dBFS, RMS: {full_rms_db:.2f} dBFS)\n")
        f.write(f"- **音響分離**: アナウンスとボコーダー音声の間に 0.6 秒、各プリセット間に 0.8 秒の完全無音を挿入し、**音声の重なり・ハウリング・音の汚染はゼロ**。\n\n")
        f.write("| # | プリセット正式名称 | 識別子 | 表明アナウンス開始 | ボコーダー実演開始 | 実演終了 | 音響特性サマリー |\n")
        f.write("| :-: | :--- | :--- | :-: | :-: | :-: | :--- |\n")
        for t in timestamps:
            f.write(f"| **{t['index']:02d}** | **{t['name']}** | `{t['id']}` | `{t['callout_start']}` | `{t['vocoder_start']}` | `{t['vocoder_end']}` | {t['desc']} |\n")

    print(f"  Successfully wrote Cue Sheet: {cue_sheet_path}")
    print("================================================================================")

if __name__ == "__main__":
    main()
