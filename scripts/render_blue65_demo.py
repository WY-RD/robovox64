#!/usr/bin/env python3
"""Render Auto-Mode Verse and Manual MIDI Chorus demonstrations for Preset 16 (BLUE DA BA DEE)."""

from __future__ import annotations

import shutil
import struct
import subprocess
import tempfile
import wave
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
OUT_DIR = ROOT / "demo_audio" / "blue65_demo"


def find_cli() -> Path:
    """Locate the compiled robovox_cli binary relative to the repository root."""
    candidates = [
        ROOT / "build" / "robovox_cli",
        ROOT / "build-plugin" / "robovox_cli_artefacts" / "Release" / "robovox_cli",
    ]
    for path in candidates:
        if path.is_file():
            return path
    raise FileNotFoundError("robovox_cli binary not found in build/ or build-plugin/")


def synth_tts_wav(text: str, dest_wav: Path, rate_wpm: int = 175) -> float:
    """Synthesize a clean 48 kHz mono 16-bit PCM WAV using macOS say and afconvert."""
    with tempfile.TemporaryDirectory() as tmp:
        aiff_path = Path(tmp) / "speech.aiff"
        cmd = ["say", "-v", "Daniel", "-r", str(rate_wpm), "-o", str(aiff_path), text]
        res = subprocess.run(cmd, capture_output=True, text=True)
        if res.returncode != 0:
            subprocess.run(["say", "-r", str(rate_wpm), "-o", str(aiff_path), text], check=True)
        subprocess.run(
            ["afconvert", "-f", "WAVE", "-d", "LEI16@48000", "-c", "1", str(aiff_path), str(dest_wav)],
            check=True,
        )
    with wave.open(str(dest_wav), "rb") as wf:
        return wf.getnframes() / float(wf.getframerate())


def build_g_minor_chorus_seq(total_sec: float) -> str:
    """Build a timed G-natural-minor MIDI note sequence ('start_s:note:dur_s,...') across the clip."""
    # G minor hook steps: D3(50), F3(53), G3(55), Bb3(58), C4(60), D4(62), Bb3(58), G3(55)
    melody = [55, 58, 60, 62, 58, 55, 53, 55, 58, 60, 58, 55, 50, 55]
    step = max(0.26, (total_sec + 0.20) / float(len(melody)))
    events = []
    for idx, note in enumerate(melody):
        start_s = idx * step
        dur_s = max(0.24, step * 0.96)
        events.append(f"{start_s:.2f}:{note}:{dur_s:.2f}")
    return ",".join(events)


def wav_peak_dbfs(wav_path: Path) -> float:
    """Measure peak amplitude in dBFS from an integer or float PCM WAV."""
    import math

    with wave.open(str(wav_path), "rb") as wf:
        sampwidth = wf.getsampwidth()
        raw = wf.readframes(wf.getnframes())
    if sampwidth == 2:
        samples = struct.unpack(f"<{len(raw) // 2}h", raw)
        peak = max((abs(s) / 32768.0 for s in samples), default=0.0)
    else:
        peak = 0.0
    return 20.0 * math.log10(max(peak, 1e-12))


def main() -> None:
    """Render Auto-Mode Verse and Manual MIDI Chorus demo WAVs into demo_audio/blue65_demo/."""
    if not shutil.which("say") or not shutil.which("afconvert"):
        raise RuntimeError("macOS 'say' and 'afconvert' utilities are required to run this script.")

    cli = find_cli()
    OUT_DIR.mkdir(parents=True, exist_ok=True)

    with tempfile.TemporaryDirectory() as tmp:
        tmp_dir = Path(tmp)
        verse_dry = tmp_dir / "verse_dry.wav"
        chorus_dry = tmp_dir / "chorus_dry.wav"

        verse_dur = synth_tts_wav(
            "Yo listen up, here is a story, about a little guy that lives in a blue world.",
            verse_dry,
            rate_wpm=178,
        )
        chorus_dur = synth_tts_wav(
            "I'm blue, da ba dee, da ba die, da ba dee, da ba die, da ba dee, da ba die.",
            chorus_dry,
            rate_wpm=168,
        )

        auto_out = OUT_DIR / "blue65_auto_verse.wav"
        midi_out = OUT_DIR / "blue65_midi_chorus.wav"

        subprocess.run(
            [
                str(cli),
                "--in",
                str(verse_dry),
                "--out",
                str(auto_out),
                "--preset",
                "blue_da_ba_dee",
                "--normalize-input",
                "-12",
            ],
            check=True,
        )

        note_seq = build_g_minor_chorus_seq(chorus_dur)
        subprocess.run(
            [
                str(cli),
                "--in",
                str(chorus_dry),
                "--out",
                str(midi_out),
                "--preset",
                "blue_da_ba_dee",
                "--mode",
                "manual",
                "--note-seq",
                note_seq,
                "--normalize-input",
                "-12",
            ],
            check=True,
        )

        print(f"Rendered Verse (Auto, {verse_dur:.2f}s dry) -> {auto_out} (peak {wav_peak_dbfs(auto_out):.2f} dBFS)")
        print(f"Rendered Chorus (MIDI, {chorus_dur:.2f}s dry) -> {midi_out} (peak {wav_peak_dbfs(midi_out):.2f} dBFS)")


if __name__ == "__main__":
    main()
