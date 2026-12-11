#!/usr/bin/env python3
"""
Live-Voice Test Harness for ROBOVOX-64 Preset 15 ("HARDER BETTER TALKER").

Path 1 (① 生声でのテスト):
  1. Generates a 123.413 BPM count-in + eighth-note click guide (`click_123_413bpm.wav`)
     for speaking: "Work it harder, make it better, do it faster, makes us stronger".
  2. Accepts any live-voice recording (.wav, .m4a, .aiff, .mp3, .caf, etc.) or optional
     mic capture (`--record`), converts it to 48 kHz mono with an 80 Hz rumble HPF,
     trims leading silence to align syllable 1 to LEAD_IN_S (30 ms), and renders via:
       robovox_cli --preset harder_better --mode manual --note-seq ...
  3. Verifies pitch accuracy, slot RMS, onset timing, and compares against the TTS PoC
     output in demo_audio/poc_hbfs/ without touching factory presets or SHA256s.
"""

from __future__ import annotations

import argparse
import json
import os
import subprocess
import sys
import tempfile
from pathlib import Path

import numpy as np
import scipy.io.wavfile as wavfile
from scipy import signal

# Allow importing shared constants/metrics from scripts/poc_hbfs_earcopy.py
SCRIPT_DIR = Path(__file__).resolve().parent
if str(SCRIPT_DIR) not in sys.path:
    sys.path.insert(0, str(SCRIPT_DIR))

import poc_hbfs_earcopy as poc  # noqa: E402

PROJECT_ROOT = poc.PROJECT_ROOT
DEFAULT_OUT_DIR = poc.OUT_DIR / "live_voice"
SR = poc.SR
BPM = poc.BPM
BEAT_S = poc.BEAT_S
EIGHTH_S = poc.EIGHTH_S
LEAD_IN_S = poc.LEAD_IN_S


def generate_click_track(out_path: Path, n_slots: int = 16) -> Path:
    """Generate a 4-beat count-in + n_slots eighth-note guide click at 123.413 BPM."""
    out_path.parent.mkdir(parents=True, exist_ok=True)
    count_in_beats = 4
    count_in_s = count_in_beats * BEAT_S
    total_s = count_in_s + n_slots * EIGHTH_S + 0.25
    buf = np.zeros(int(round(total_s * SR)), dtype=np.float32)

    def add_beep(t_s: float, freq_hz: float, dur_s: float = 0.025, amp: float = 0.45) -> None:
        idx = int(round(t_s * SR))
        n = int(round(dur_s * SR))
        if idx < 0 or idx >= len(buf):
            return
        n = min(n, len(buf) - idx)
        t = np.arange(n, dtype=np.float32) / SR
        env = np.exp(-t / (dur_s * 0.28)).astype(np.float32)
        buf[idx : idx + n] += amp * np.sin(2.0 * np.pi * freq_hz * t) * env

    # 4-beat count-in (Beat 1 = high 1500 Hz, Beats 2-4 = 1000 Hz)
    for b in range(count_in_beats):
        add_beep(b * BEAT_S, 1500.0 if b == 0 else 1000.0, dur_s=0.035, amp=0.55)

    # Eighth-note syllable grid (downbeats louder/higher, off-beats softer/lower)
    for k in range(n_slots):
        t_k = count_in_s + k * EIGHTH_S
        is_beat = (k % 2) == 0
        add_beep(t_k, 1200.0 if is_beat else 750.0, dur_s=0.018, amp=0.28 if is_beat else 0.16)

    poc.write_wav_16bit(out_path, poc.normalize_peak_ceiling(buf, -3.0))
    return out_path


def decode_audio_to_48k_mono(input_path: Path) -> np.ndarray:
    """Decode WAV/M4A/AIFF/MP3/CAF to 48 kHz mono float32 using ffmpeg."""
    if not input_path.is_file():
        raise FileNotFoundError(f"Input audio not found: {input_path}")
    if input_path.stat().st_size == 0:
        raise ValueError(f"Input audio file is empty: {input_path}")

    with tempfile.NamedTemporaryFile(suffix=".wav", delete=False) as ft:
        tmp_wav = Path(ft.name)
    try:
        cmd = [
            "ffmpeg",
            "-y",
            "-hide_banner",
            "-loglevel",
            "error",
            "-i",
            str(input_path),
            "-ac",
            "1",
            "-ar",
            str(SR),
            "-c:a",
            "pcm_s16le",
            str(tmp_wav),
        ]
        res = subprocess.run(cmd, capture_output=True, text=True)
        if res.returncode != 0:
            raise RuntimeError(f"ffmpeg decode failed for {input_path}: {res.stderr.strip()}")
        sr, data = wavfile.read(str(tmp_wav))
        if sr != SR:
            raise RuntimeError(f"Expected {SR} Hz after decode, got {sr}")
        x = data.astype(np.float32) / 32768.0
        if len(x) == 0:
            raise ValueError(f"Decoded audio has 0 samples: {input_path}")
        return x
    finally:
        if tmp_wav.exists():
            tmp_wav.unlink()


def record_mic_to_wav(out_wav: Path, duration_s: float, device: str = ":0") -> Path:
    """Record live microphone input on macOS via ffmpeg avfoundation."""
    out_wav.parent.mkdir(parents=True, exist_ok=True)
    cmd = [
        "ffmpeg",
        "-y",
        "-hide_banner",
        "-loglevel",
        "error",
        "-f",
        "avfoundation",
        "-i",
        device,
        "-t",
        f"{duration_s:.2f}",
        "-ac",
        "1",
        "-ar",
        str(SR),
        "-c:a",
        "pcm_s16le",
        str(out_wav),
    ]
    res = subprocess.run(cmd, capture_output=True, text=True)
    if res.returncode != 0:
        raise RuntimeError(
            f"Microphone capture failed (device={device}): {res.stderr.strip()}. "
            "If running headless or without mic permission, record via Voice Memos/QuickTime and pass --input."
        )
    return out_wav


def apply_highpass_80hz(x: np.ndarray) -> np.ndarray:
    """Remove DC offset and sub-80 Hz mic handling/plosive rumble."""
    x = x - float(np.mean(x))
    sos = signal.butter(2, 80.0, btype="highpass", fs=SR, output="sos")
    return signal.sosfilt(sos, x).astype(np.float32)


def condition_live_modulator(
    raw: np.ndarray,
    n_slots: int,
    timing_mode: str = "trim",
    silence_thresh_ratio: float = 0.03,
) -> tuple[np.ndarray, dict]:
    """Condition live voice into a 48 kHz mono modulator aligned to LEAD_IN_S."""
    x = apply_highpass_80hz(raw)
    peak = float(np.max(np.abs(x)))
    if peak < 1e-4:
        raise ValueError(f"Input audio is effectively silent (peak={peak:.6f}). Check microphone/recording.")

    target_speech_s = n_slots * EIGHTH_S
    target_total_len = int(round((LEAD_IN_S + target_speech_s) * SR))

    # Use 15 ms RMS envelope with 2-frame (30 ms) persistence to ignore brief mic-handling clicks/taps
    rms_env, rms_hop = poc.rms_envelope(x, 0.015)
    rms_peak = float(np.max(rms_env)) if len(rms_env) > 0 else 0.0
    rms_thresh = max(rms_peak * max(silence_thresh_ratio, 0.06), 1e-4)
    above = rms_env > rms_thresh
    sustained = np.where(above[:-1] & above[1:])[0] if len(above) >= 2 else np.where(above)[0]

    if len(sustained) > 0:
        first_frame = int(sustained[0])
        last_frame = int(np.where(above)[0][-1])
        pad_pre = int(round(0.025 * SR))  # keep 25 ms consonant pre-roll before first sustained frame
        pad_post = int(round(0.030 * SR))
        start_idx = max(0, first_frame * rms_hop - pad_pre)
        end_idx = min(len(x), (last_frame + 1) * rms_hop + pad_post)
    else:
        active = np.where(np.abs(x) > peak * silence_thresh_ratio)[0]
        if len(active) == 0:
            raise ValueError("No active speech detected above silence threshold.")
        pad_pre = int(round(0.018 * SR))
        pad_post = int(round(0.025 * SR))
        start_idx = max(0, int(active[0]) - pad_pre)
        end_idx = min(len(x), int(active[-1]) + pad_post + 1)

    trimmed = x[start_idx:end_idx]
    active_dur_s = len(trimmed) / SR

    if timing_mode == "raw":
        out = x.copy()
        if len(out) < target_total_len:
            out = np.pad(out, (0, target_total_len - len(out)))
        else:
            out = out[:target_total_len]
    elif timing_mode == "stretch":
        stretched = poc.time_stretch_ola(trimmed, target_speech_s)
        out = np.zeros(target_total_len, dtype=np.float32)
        lead_samp = int(round(LEAD_IN_S * SR))
        copy_len = min(len(stretched), target_total_len - lead_samp)
        out[lead_samp : lead_samp + copy_len] = stretched[:copy_len]
    else:  # "trim" (default): preserve natural human consonant/vowel timing, align onset to LEAD_IN_S
        out = np.zeros(target_total_len, dtype=np.float32)
        lead_samp = int(round(LEAD_IN_S * SR))
        copy_len = min(len(trimmed), target_total_len - lead_samp)
        out[lead_samp : lead_samp + copy_len] = trimmed[:copy_len]

    out = poc.apply_fade(out, fade_in_s=0.003, fade_out_s=0.015)

    # Measure high-frequency consonant energy ratio (>2.5 kHz) on active speech
    sos_hf = signal.butter(2, 2500.0, btype="highpass", fs=SR, output="sos")
    hf = signal.sosfilt(sos_hf, trimmed)
    hf_ratio = float(np.sqrt(np.mean(hf ** 2)) / (np.sqrt(np.mean(trimmed ** 2)) + 1e-12))

    info = {
        "rawDurationSec": round(len(raw) / SR, 3),
        "trimmedSpeechDurationSec": round(active_dur_s, 3),
        "targetSpeechDurationSec": round(target_speech_s, 3),
        "durationRatio": round(active_dur_s / max(1e-6, target_speech_s), 3),
        "timingMode": timing_mode,
        "modulatorHfRatioAbove2500Hz": round(hf_ratio, 4),
    }
    return poc.normalize_peak_ceiling(out, -3.0), info


def get_pass_spec(pass_name: str) -> tuple[list[int], list[str], str]:
    if pass_name == "4a":
        return poc.PASS_4A_NOTES, poc.HOOK_SYLLABLES, "Main Melodic Hook (Pass 4A)"
    if pass_name == "1a1b":
        return poc.PASS_1A_NOTES + poc.PASS_1B_NOTES, poc.HOOK_SYLLABLES + poc.RESP_SYLLABLES, "Full Chorus (Pass 1A + 1B)"
    if pass_name == "3a4a":
        return poc.PASS_3A_NOTES + poc.PASS_4A_NOTES, poc.HOOK_SYLLABLES + poc.HOOK_SYLLABLES, "4-Bar Hook (Pass 3A + 4A)"
    raise ValueError(f"Unsupported --pass value: {pass_name}")


def rel_or_abs(p: Path) -> str:
    rp = p.resolve()
    return str(rp.relative_to(PROJECT_ROOT)) if rp.is_relative_to(PROJECT_ROOT) else str(rp)


def run_live_voice_test(
    input_path: Path,
    out_dir: Path,
    pass_name: str = "4a",
    timing_mode: str = "trim",
) -> dict:
    out_dir = out_dir.resolve()
    out_dir.mkdir(parents=True, exist_ok=True)
    notes, syllables, label = get_pass_spec(pass_name)
    n_slots = len(notes)

    click_wav = generate_click_track(out_dir / "click_123_413bpm.wav", n_slots=n_slots)
    raw = decode_audio_to_48k_mono(input_path)
    mod_audio, mod_info = condition_live_modulator(raw, n_slots=n_slots, timing_mode=timing_mode)

    mod_wav = out_dir / "live_modulator_48k.wav"
    out_wav = out_dir / f"live_15_hbfs_{pass_name}.wav"
    poc.write_wav_16bit(mod_wav, mod_audio)

    cli_bin = poc.find_cli_binary()
    passes = [notes[:16]] if n_slots == 16 else [notes[:16], notes[16:32]]
    note_seq = poc.make_note_seq(passes, lead_in_s=LEAD_IN_S)
    poc.render_via_cli(cli_bin, mod_wav, out_wav, note_seq)

    metrics = poc.verify_rendered_wav(out_wav, notes, f"Live Voice — {label}")

    # Optional A/B comparison against TTS PoC main hook
    tts_ref_wav = poc.OUT_DIR / "poc_15_hbfs_main_hook.wav"
    tts_comparison = None
    if pass_name == "4a" and tts_ref_wav.is_file():
        _, tts_data = wavfile.read(str(tts_ref_wav))
        _, live_data = wavfile.read(str(out_wav))
        tts_f = tts_data.astype(np.float32) / 32768.0
        live_f = live_data.astype(np.float32) / 32768.0
        tts_mono = np.mean(tts_f, axis=1) if tts_f.ndim == 2 else tts_f
        live_mono = np.mean(live_f, axis=1) if live_f.ndim == 2 else live_f
        n_cmp = min(len(tts_mono), len(live_mono))
        corr = poc.formant_envelope_corr(tts_mono[:n_cmp], live_mono[:n_cmp])
        tts_comparison = {
            "ttsRefFile": rel_or_abs(tts_ref_wav),
            "formantSpectralCorrVsTts": round(corr, 4),
        }

    # Optional comparison against isolated Daft Punk reference stem
    ref_env_var = os.environ.get("HBFS_REF_WAV")
    ref_path = Path(ref_env_var) if ref_env_var else (Path("/tmp") / "hbfs_ref" / "rzDLZPa03U4.wav")
    ref_comparison = None
    if ref_path.is_file():
        _, ref_raw = wavfile.read(str(ref_path))
        ref_f = ref_raw.astype(np.float32) / 32768.0
        if ref_f.ndim == 2:
            ref_f = np.mean(ref_f, axis=1)
        ref_1a = ref_f[int(114.707 * SR) : int((114.707 + 16 * EIGHTH_S) * SR)]
        _, live_data = wavfile.read(str(out_wav))
        live_f = live_data.astype(np.float32) / 32768.0
        live_mono = np.mean(live_f, axis=1) if live_f.ndim == 2 else live_f
        live_1a = live_mono[int(LEAD_IN_S * SR) : int((LEAD_IN_S + 16 * EIGHTH_S) * SR)]
        if len(ref_1a) > 0 and len(live_1a) == len(ref_1a):
            ref_comparison = {
                "formantSpectralCorrVsRef": round(poc.formant_envelope_corr(ref_1a, live_1a), 4),
            }

    dur_ok = (
        0.35 <= mod_info["durationRatio"] <= 2.50
        if timing_mode == "stretch"
        else 0.55 <= mod_info["durationRatio"] <= 1.55
    )
    passed = (
        metrics["maxAbsCentsError"] < 20.0
        and metrics["minSlotRmsDb"] > -35.0
        and dur_ok
    )

    summary = {
        "preset": "15: HARDER BETTER TALKER",
        "inputFile": str(input_path),
        "clickGuideFile": rel_or_abs(click_wav),
        "modulatorFile": rel_or_abs(mod_wav),
        "renderedFile": rel_or_abs(out_wav),
        "pass": pass_name,
        "passed": passed,
        "modulatorInfo": mod_info,
        "metrics": metrics,
        "ttsComparison": tts_comparison,
        "refComparison": ref_comparison,
    }

    (out_dir / "live_voice_metrics.json").write_text(
        json.dumps(summary, indent=2, ensure_ascii=False) + "\n", encoding="utf-8"
    )

    lines = [
        "# ROBOVOX-64 Live-Voice Test Report (`15: HARDER BETTER TALKER`)",
        "",
        f"- **Status**: `{'PASS' if passed else 'CHECK_TIMING_OR_LEVEL'}`",
        f"- **Input**: `{input_path}`",
        f"- **Click Guide (123.413 BPM)**: `{rel_or_abs(click_wav)}`",
        f"- **Rendered Output**: `{rel_or_abs(out_wav)}`",
        f"- **Timing Mode**: `{timing_mode}` (active speech `{mod_info['trimmedSpeechDurationSec']:.3f}s` vs target `{mod_info['targetSpeechDurationSec']:.3f}s`, ratio `{mod_info['durationRatio']:.3f}`)",
        f"- **Modulator HF Ratio (>2.5 kHz)**: `{mod_info['modulatorHfRatioAbove2500Hz']:.4f}`",
        f"- **Max Pitch Error**: `{metrics['maxAbsCentsError']:.1f} cents` (limit `< 20.0`)",
        f"- **Min Slot RMS**: `{metrics['minSlotRmsDb']:.2f} dBFS` (limit `> -35.0`)",
        f"- **Mean Abs Onset Offset**: `{metrics['meanAbsOnsetOffsetMs']:.1f} ms`",
    ]
    if tts_comparison:
        lines.append(f"- **Formant Spectral Corr vs TTS PoC**: `r = {tts_comparison['formantSpectralCorrVsTts']:.4f}`")
    if ref_comparison:
        lines.append(f"- **Formant Spectral Corr vs HBFS Ref**: `r = {ref_comparison['formantSpectralCorrVsRef']:.4f}`")

    lines.extend([
        "",
        "## Per-Slot Pitch & Rhythm Breakdown",
        "",
        "| Slot | Syllable | Target Note | Measured Hz | Error (cents) | Slot RMS (dBFS) | Onset Offset (ms) |",
        "| :---: | :--- | :---: | :---: | :---: | :---: | :---: |",
    ])
    for syl, row in zip(syllables, metrics["slots"]):
        lines.append(
            f"| {row['slot']:02d} | `{syl}` | `{row['targetNote']}` | {row['measuredHz']:.2f} Hz | "
            f"{row['centsError']:+.1f} | {row['slotRmsDb']:.1f} | {row['onsetOffsetMs']:+.1f} |"
        )

    report_path = out_dir / "LIVE_VOICE_TEST_REPORT.md"
    report_path.write_text("\n".join(lines) + "\n", encoding="utf-8")
    return summary


def main() -> int:
    parser = argparse.ArgumentParser(description="ROBOVOX-64 Live-Voice Test Harness for HBFS (Preset 15)")
    parser.add_argument("--input", type=Path, help="Path to live-voice recording (.wav, .m4a, .aiff, .mp3, .caf)")
    parser.add_argument("--record", type=float, default=0.0, help="Record N seconds from macOS mic via ffmpeg")
    parser.add_argument("--device", type=str, default=":0", help="avfoundation audio device (default ':0')")
    parser.add_argument("--make-click", action="store_true", help="Generate 123.413 BPM click track only and exit")
    parser.add_argument("--pass", dest="pass_name", choices=["4a", "1a1b", "3a4a"], default="4a")
    parser.add_argument("--timing", choices=["trim", "stretch", "raw"], default="trim")
    parser.add_argument("--out-dir", type=Path, default=DEFAULT_OUT_DIR)
    args = parser.parse_args()

    if args.make_click:
        n_slots = 16 if args.pass_name == "4a" else 32
        click_path = generate_click_track(args.out_dir / "click_123_413bpm.wav", n_slots=n_slots)
        print(f"[LiveVoice] Generated click guide: {click_path}")
        return 0

    if args.record > 0.0:
        rec_path = args.out_dir / "recorded_mic.wav"
        print(f"[LiveVoice] Recording {args.record:.1f}s from device '{args.device}' -> {rec_path}")
        input_path = record_mic_to_wav(rec_path, args.record, device=args.device)
    elif args.input is not None:
        input_path = args.input
    else:
        parser.error("Provide --input <file>, --record <sec>, or --make-click.")
        return 2

    summary = run_live_voice_test(input_path, args.out_dir, pass_name=args.pass_name, timing_mode=args.timing)
    m = summary["metrics"]
    print(
        f"[LiveVoice] {'PASS' if summary['passed'] else 'WARN'}: "
        f"max_pitch_err={m['maxAbsCentsError']:.1f} cents, "
        f"min_slot_rms={m['minSlotRmsDb']:.1f} dBFS, "
        f"dur_ratio={summary['modulatorInfo']['durationRatio']:.3f} -> {summary['renderedFile']}"
    )
    return 0 if summary["passed"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
