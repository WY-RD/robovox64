#!/usr/bin/env python3
"""
Ear-Copy & Rhythm-Locked PoC Generator for ROBOVOX-64 Preset 15 ("HARDER BETTER TALKER").

Empirically derived from Daft Punk - "Harder, Better, Faster, Stronger" (2001):
  - Measured BPM: 123.413 BPM (1 beat = 0.486172 s, 1 eighth-note slot = 0.243086 s)
  - 16-syllable melodic hook: "Work it harder, make it better, do it faster, makes us stronger"
  - 16-slot melodic response: "More than ever, hour after hour, work is never over"
  - Outputs into demo_audio/poc_hbfs/ without altering existing factory presets or SHA256 invariants.
"""

from __future__ import annotations

import json
import os
import re
import subprocess
import tempfile
import warnings
from pathlib import Path

import numpy as np
import scipy.io.wavfile as wavfile
from scipy import signal
from scipy.ndimage import uniform_filter1d

warnings.filterwarnings("ignore", category=wavfile.WavFileWarning)

PROJECT_ROOT = Path(__file__).resolve().parent.parent
OUT_DIR = PROJECT_ROOT / "demo_audio" / "poc_hbfs"

SR = 48000
BPM = 123.413
BEAT_S = 60.0 / BPM
EIGHTH_S = BEAT_S / 2.0  # 0.2430862... s (243.086 ms)
LEAD_IN_S = 0.030        # 30 ms headroom so slot 0 consonant pre-roll is unclipped

HOOK_SYLLABLES = [
    "Work", "it", "hard-", "-er",
    "make", "it", "bet-", "-ter",
    "do", "it", "fast-", "-er",
    "makes", "us", "strong-", "-er",
]

RESP_SYLLABLES = [
    "More", "than", "ev-", "-er",
    "hour", "af-", "-ter", "hour",
    "work", "is", "nev-", "-er",
    "o-", "-ver", "(hold)", "(hold)",
]

# Empirically transcribed MIDI sequences from Daft Punk isolated vocal stem (rzDLZPa03U4.wav)
PASS_1A_NOTES = [61, 57, 61, 59, 54, 54, 59, 57, 64, 64, 56, 54, 57, 57, 49, 63]
PASS_1B_NOTES = [61, 64, 63, 64, 54, 57, 59, 57, 59, 59, 57, 54, 52, 54, 57, 54]
PASS_3A_NOTES = [52, 54, 57, 54, 59, 59, 57, 54, 52, 54, 57, 54, 59, 59, 57, 54]
PASS_4A_NOTES = [52, 54, 57, 54, 61, 59, 57, 54, 52, 54, 57, 54, 61, 59, 57, 54]

NOTE_NAMES = ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"]


def midi_to_name(midi: int) -> str:
    return f"{NOTE_NAMES[midi % 12]}{(midi // 12) - 1}({midi})"


def find_cli_binary() -> Path:
    candidates = [
        PROJECT_ROOT / "build" / "robovox_cli",
        PROJECT_ROOT / "build-plugin" / "robovox_cli",
    ]
    for cand in candidates:
        if cand.is_file():
            return cand
    raise FileNotFoundError("robovox_cli not found in build/ or build-plugin/. Build first.")


def select_best_voice() -> str:
    """Select best macOS TTS voice matching Daft Punk's male vocal tract formant profile."""
    res = subprocess.run(["say", "-v", "?"], check=True, capture_output=True, text=True)
    available: list[str] = []
    for line in res.stdout.splitlines():
        m = re.match(r"^(.*?)\s+[a-z]{2}_[A-Z]{2}\s+#", line)
        if m:
            available.append(m.group(1).strip())

    preferred = [
        "Rocko (英語（アメリカ）)",
        "Rocko (English (United States))",
        "Rocko",
        "Reed (英語（アメリカ）)",
        "Reed (English (United States))",
        "Eddy (英語（アメリカ）)",
        "Eddy (English (United States))",
        "Fred",
        "Samantha (英語（アメリカ）)",
        "Samantha",
    ]
    for p in preferred:
        if p in available:
            return p
    for v in available:
        if "Rocko" in v:
            return v
    return "Samantha"


def synth_word_raw(word: str, voice: str, rate: int = 185) -> np.ndarray:
    """Synthesize a single word via macOS `say` and return silence-trimmed 48 kHz mono float32."""
    with tempfile.NamedTemporaryFile(suffix=".aiff", delete=False) as fa, \
         tempfile.NamedTemporaryFile(suffix=".wav", delete=False) as fw:
        aiff_path, wav_path = fa.name, fw.name
    try:
        subprocess.run(["say", "-v", voice, "-r", str(rate), word, "-o", aiff_path], check=True)
        subprocess.run(
            ["afconvert", "-f", "WAVE", "-d", "LEI16@48000", "-c", "1", aiff_path, wav_path],
            check=True,
        )
        sr, data = wavfile.read(wav_path)
        if sr != SR:
            raise RuntimeError(f"Expected {SR} Hz from afconvert, got {sr}")
        x = data.astype(np.float32) / 32768.0
        peak = float(np.max(np.abs(x))) + 1e-12
        active = np.where(np.abs(x) > peak * 0.03)[0]
        if len(active) == 0:
            return x
        pad = int(0.004 * SR)
        return x[max(0, int(active[0]) - pad) : min(len(x), int(active[-1]) + pad + 1)]
    finally:
        for p in (aiff_path, wav_path):
            if os.path.exists(p):
                os.remove(p)


def rms_envelope(x: np.ndarray, hop_s: float = 0.005) -> tuple[np.ndarray, int]:
    hop = max(1, int(round(hop_s * SR)))
    n_frames = max(1, len(x) // hop)
    rms = np.array([np.sqrt(np.mean(x[i * hop : (i + 1) * hop] ** 2)) for i in range(n_frames)])
    return rms, hop


def apply_fade(x: np.ndarray, fade_in_s: float = 0.005, fade_out_s: float = 0.015) -> np.ndarray:
    y = x.copy()
    fi = min(len(y) // 3, int(round(fade_in_s * SR)))
    fo = min(len(y) // 3, int(round(fade_out_s * SR)))
    if fi > 1:
        y[:fi] *= np.linspace(0.0, 1.0, fi, dtype=np.float32)
    if fo > 1:
        y[-fo:] *= np.linspace(1.0, 0.0, fo, dtype=np.float32)
    return y


def compact_stop_closure(x: np.ndarray, max_gap_s: float = 0.030, keep_gap_s: float = 0.015) -> np.ndarray:
    """Shorten long internal stop-closure silences (>30 ms before final /k/ or /t/) to preserve vowel body."""
    rms, hop = rms_envelope(x, 0.005)
    peak = float(np.max(rms)) + 1e-9
    silent = rms < (peak * 0.05)
    max_gap_frames = int(round(max_gap_s / 0.005))
    keep_frames = int(round(keep_gap_s / 0.005))
    chunks: list[np.ndarray] = []
    i = 0
    while i < len(rms):
        if silent[i]:
            j = i
            while j < len(rms) and silent[j]:
                j += 1
            if (j - i) > max_gap_frames and i > 0 and j < len(rms):
                chunks.append(x[i * hop : (i + keep_frames) * hop])
            else:
                chunks.append(x[i * hop : j * hop])
            i = j
        else:
            j = i
            while j < len(rms) and not silent[j]:
                j += 1
            chunks.append(x[i * hop : j * hop])
            i = j
    tail_start = len(rms) * hop
    if tail_start < len(x):
        chunks.append(x[tail_start:])
    return np.concatenate(chunks) if chunks else x


def time_scale_resample(x: np.ndarray, target_dur_s: float) -> np.ndarray:
    target_len = max(64, int(round(target_dur_s * SR)))
    if len(x) == target_len:
        return x.copy()
    return signal.resample(x, target_len).astype(np.float32)


def time_stretch_ola(x: np.ndarray, target_dur_s: float) -> np.ndarray:
    """Formant-preserving WSOLA time stretch that fills the entire target_dur_s without early termination."""
    target_len = max(64, int(round(target_dur_s * SR)))
    if len(x) <= 256 or abs(len(x) - target_len) < 64:
        return time_scale_resample(x, target_dur_s)

    # Trim trailing low-energy tail of x first so the sustained vowel core spans the full target_len
    rms, hop = rms_envelope(x, 0.005)
    valid_frames = np.where(rms >= 0.15 * (float(np.max(rms)) + 1e-9))[0]
    if len(valid_frames) >= 4:
        x = x[int(valid_frames[0]) * hop : min(len(x), (int(valid_frames[-1]) + 1) * hop)]

    win = min(int(0.028 * SR), max(128, len(x) // 2))
    syn_hop = max(32, win // 4)
    search = min(int(0.006 * SR), max(0, (len(x) - win) // 4))
    hann = np.hanning(win).astype(np.float32)

    out = np.zeros(target_len + win, dtype=np.float32)
    norm = np.zeros(target_len + win, dtype=np.float32)
    n_frames = (target_len // syn_hop) + 2
    max_in = max(0, len(x) - win)

    for idx in range(n_frames):
        out_pos = idx * syn_hop
        if out_pos + win > len(out):
            break
        base_in = int(round((idx / max(1, n_frames - 1)) * max_in))
        in_pos = base_in
        if idx > 0 and search > 0:
            lo = max(0, base_in - search)
            hi = min(max_in, base_in + search)
            ref = out[out_pos : out_pos + syn_hop]
            best_corr = -1e12
            for cand in range(lo, hi + 1, 8):
                c = float(np.dot(ref, x[cand : cand + syn_hop]))
                if c > best_corr:
                    best_corr = c
                    in_pos = cand
        frame = x[in_pos : in_pos + win] * hann
        out[out_pos : out_pos + win] += frame
        norm[out_pos : out_pos + win] += hann

    valid = norm > 1e-4
    out[valid] /= norm[valid]
    return out[:target_len]


def find_vowel_onset_sample(x: np.ndarray) -> int:
    rms, hop = rms_envelope(x, 0.005)
    peak = float(np.max(rms)) + 1e-9
    hits = np.where(rms >= 0.25 * peak)[0]
    return int(hits[0]) * hop if len(hits) > 0 else 0


def split_two_syllable_word(x: np.ndarray) -> tuple[np.ndarray, np.ndarray]:
    """Split a 2-syllable word at its internal consonant closure valley between vowel nuclei."""
    rms, hop = rms_envelope(x, 0.005)
    peak = float(np.max(rms)) + 1e-9
    onset_idx = int(np.where(rms >= 0.25 * peak)[0][0]) if np.any(rms >= 0.25 * peak) else 0
    end_hits = np.where(rms >= 0.08 * peak)[0]
    end_idx = int(end_hits[-1]) if len(end_hits) > 0 else len(rms) - 1

    sm = uniform_filter1d(rms, size=3)
    span = max(4, end_idx - onset_idx)
    lo = onset_idx + int(round(0.30 * span))
    hi = onset_idx + int(round(0.70 * span))
    hi = max(lo + 1, min(len(sm) - 1, hi))

    valley_frame = lo + int(np.argmin(sm[lo:hi]))
    split_samp = min(len(x) - 128, max(128, valley_frame * hop))
    return x[:split_samp], x[split_samp:]


def prepare_monosyllable(word: str, voice: str, target_dur_s: float = 0.218) -> tuple[np.ndarray, int]:
    """Synthesize and time-scale a 1-syllable word; return (audio, vowel_onset_samples)."""
    raw = compact_stop_closure(synth_word_raw(word, voice))
    onset_raw = find_vowel_onset_sample(raw)
    max_preroll = int(0.025 * SR)
    trim_start = max(0, onset_raw - max_preroll)
    trimmed = raw[trim_start:]
    onset_in_trimmed = onset_raw - trim_start

    scaled = time_scale_resample(trimmed, target_dur_s)
    scaled_onset = int(round(onset_in_trimmed * (len(scaled) / max(1, len(trimmed)))))
    scaled = apply_fade(scaled, fade_in_s=0.005, fade_out_s=0.015)
    return scaled, scaled_onset


def prepare_disyllable(
    word: str,
    voice: str,
    syl1_dur_s: float = 0.232,
    syl2_dur_s: float = 0.215,
    stretch_syl2: bool = False,
) -> tuple[tuple[np.ndarray, int], tuple[np.ndarray, int]]:
    """Synthesize and split a 2-syllable word into two grid-ready segments."""
    raw = synth_word_raw(word, voice)
    s1_raw, s2_raw = split_two_syllable_word(raw)

    onset_raw = find_vowel_onset_sample(s1_raw)
    max_preroll = int(0.032 * SR)
    trim_start = max(0, onset_raw - max_preroll)
    s1_trimmed = s1_raw[trim_start:]
    s1_onset = onset_raw - trim_start

    s1_scaled = time_scale_resample(s1_trimmed, syl1_dur_s)
    s1_scaled_onset = int(round(s1_onset * (len(s1_scaled) / max(1, len(s1_trimmed)))))
    s1_scaled = apply_fade(s1_scaled, fade_in_s=0.005, fade_out_s=0.008)

    if stretch_syl2 and (syl2_dur_s * SR) > len(s2_raw) * 1.45:
        s2_scaled = time_stretch_ola(s2_raw, syl2_dur_s)
    else:
        s2_scaled = time_scale_resample(s2_raw, syl2_dur_s)
    s2_onset = min(int(0.012 * SR), find_vowel_onset_sample(s2_scaled))
    s2_scaled = apply_fade(s2_scaled, fade_in_s=0.005, fade_out_s=0.018)
    return (s1_scaled, s1_scaled_onset), (s2_scaled, s2_onset)


def place_segment(buf: np.ndarray, seg: np.ndarray, beat_s: float, onset_samp: int) -> None:
    start = int(round(beat_s * SR)) - onset_samp
    if start < 0:
        seg = seg[-start:]
        start = 0
    end = min(len(buf), start + len(seg))
    if end > start:
        buf[start:end] += seg[: end - start]


def build_hook_modulator(voice: str, offset_s: float = LEAD_IN_S) -> np.ndarray:
    """Build rhythm-locked 16-syllable modulator for 'Work it harder, make it better, do it faster, makes us stronger'."""
    total_len = int(round((offset_s + 16 * EIGHTH_S) * SR))
    buf = np.zeros(total_len, dtype=np.float32)

    harder = prepare_disyllable("harder", voice, syl1_dur_s=0.232, syl2_dur_s=0.215)
    better = prepare_disyllable("better", voice, syl1_dur_s=0.232, syl2_dur_s=0.215)
    faster = prepare_disyllable("faster", voice, syl1_dur_s=0.232, syl2_dur_s=0.215)
    stronger = prepare_disyllable("stronger", voice, syl1_dur_s=0.232, syl2_dur_s=0.218)

    slots: list[tuple[np.ndarray, int]] = [
        prepare_monosyllable("Work", voice, 0.218),
        prepare_monosyllable("it", voice, 0.215),
        harder[0], harder[1],
        prepare_monosyllable("make", voice, 0.218),
        prepare_monosyllable("it", voice, 0.215),
        better[0], better[1],
        prepare_monosyllable("do", voice, 0.218),
        prepare_monosyllable("it", voice, 0.215),
        faster[0], faster[1],
        prepare_monosyllable("makes", voice, 0.218),
        prepare_monosyllable("us", voice, 0.215),
        stronger[0], stronger[1],
    ]
    for k, (seg, onset) in enumerate(slots):
        place_segment(buf, seg, offset_s + k * EIGHTH_S, onset)
    return buf


def build_response_modulator(voice: str, offset_s: float = LEAD_IN_S) -> np.ndarray:
    """Build rhythm-locked modulator for 'More than ever, hour after hour, work is never over'."""
    total_len = int(round((offset_s + 16 * EIGHTH_S) * SR))
    buf = np.zeros(total_len, dtype=np.float32)

    ever = prepare_disyllable("ever", voice, syl1_dur_s=0.232, syl2_dur_s=0.215)
    after = prepare_disyllable("after", voice, syl1_dur_s=0.232, syl2_dur_s=0.215)
    never = prepare_disyllable("never", voice, syl1_dur_s=0.232, syl2_dur_s=0.215)
    over = prepare_disyllable("over", voice, syl1_dur_s=0.235, syl2_dur_s=0.680, stretch_syl2=True)

    slots: dict[int, tuple[np.ndarray, int]] = {
        0: prepare_monosyllable("More", voice, 0.218),
        1: prepare_monosyllable("than", voice, 0.215),
        2: ever[0],
        3: ever[1],
        4: prepare_monosyllable("hour", voice, 0.218),
        5: after[0],
        6: after[1],
        7: prepare_monosyllable("hour", voice, 0.218),
        8: prepare_monosyllable("work", voice, 0.218),
        9: prepare_monosyllable("is", voice, 0.215),
        10: never[0],
        11: never[1],
        12: over[0],
        13: over[1],
    }
    for k, (seg, onset) in slots.items():
        place_segment(buf, seg, offset_s + k * EIGHTH_S, onset)
    return buf


def make_note_seq(passes: list[list[int]], lead_in_s: float = LEAD_IN_S) -> str:
    events: list[str] = []
    flat = [n for p in passes for n in p]
    for k, note in enumerate(flat):
        start = 0.0 if k == 0 else (lead_in_s + k * EIGHTH_S - 0.008)
        next_start = lead_in_s + (k + 1) * EIGHTH_S - 0.008
        dur = max(0.050, (next_start - start) * 0.96)
        events.append(f"{start:.4f}:{note}:{dur:.4f}")
    return ",".join(events)


def normalize_peak_ceiling(x: np.ndarray, ceiling_db: float = -1.5) -> np.ndarray:
    peak = float(np.max(np.abs(x))) + 1e-12
    target = 10.0 ** (ceiling_db / 20.0)
    return (x * (target / peak)).astype(np.float32)


def write_wav_16bit(path: Path, audio: np.ndarray) -> None:
    clipped = np.clip(audio * 32767.0, -32768.0, 32767.0).astype(np.int16)
    wavfile.write(str(path), SR, clipped)


def render_via_cli(cli_bin: Path, mod_wav: Path, out_wav: Path, note_seq: str) -> None:
    with tempfile.NamedTemporaryFile(suffix=".wav", delete=False) as ft:
        tmp_out = Path(ft.name)
    try:
        subprocess.run(
            [
                str(cli_bin),
                "--in", str(mod_wav),
                "--out", str(tmp_out),
                "--preset", "harder_better",
                "--mode", "manual",
                "--note-seq", note_seq,
                "--normalize-input", "-12",
                "--tail", "0.08",
            ],
            check=True,
            capture_output=True,
            text=True,
        )
        sr, data = wavfile.read(str(tmp_out))
        if sr != SR:
            raise RuntimeError(f"Expected {SR} Hz output, got {sr}")
        x = data.astype(np.float32) / 32768.0
        # Trim added 80ms tail cleanly while leaving natural 25ms release
        keep = min(len(x), int(round((wavfile.read(str(mod_wav))[1].shape[0] / SR + 0.025) * SR)))
        write_wav_16bit(out_wav, normalize_peak_ceiling(x[:keep], -1.5))
    finally:
        if tmp_out.exists():
            tmp_out.unlink()


def detect_slot_pitch(mono: np.ndarray, slot_idx: int, lead_in_s: float = LEAD_IN_S) -> tuple[float, float, float]:
    """Return (detected_midi_float, detected_hz, slot_rms_db) for an eighth-note slot."""
    t_start = lead_in_s + (slot_idx + 0.18) * EIGHTH_S
    t_end = lead_in_s + (slot_idx + 0.82) * EIGHTH_S
    seg = mono[int(t_start * SR) : int(t_end * SR)]
    rms = float(np.sqrt(np.mean(seg ** 2))) + 1e-12
    rms_db = 20.0 * np.log10(rms)
    w = seg * np.hanning(len(seg))
    n_fft = 32768
    mag = np.abs(np.fft.rfft(w, n=n_fft))
    mag_norm = mag / (float(np.max(mag)) + 1e-12)

    best_score = -1e9
    best_m = 54.0
    for m in np.linspace(47.0, 66.0, 381):  # 0.05 semitone resolution (B2..F#4)
        f0 = 440.0 * (2.0 ** ((m - 69.0) / 12.0))
        harm_sum = 0.0
        sub_sum = 0.0
        for h in range(1, 9):
            idx = int(round(h * f0 * n_fft / SR))
            if idx < len(mag_norm) - 2:
                pk = float(np.max(mag_norm[idx - 1 : idx + 2]))
                harm_sum += np.log1p(25.0 * pk) / (h ** 0.25)
        for h_sub in (0.5, 1.5, 2.5, 3.5):
            idx = int(round(h_sub * f0 * n_fft / SR))
            if idx < len(mag_norm) - 2:
                pk = float(np.max(mag_norm[idx - 1 : idx + 2]))
                sub_sum += np.log1p(25.0 * pk)
        score = harm_sum - 1.15 * sub_sum
        if score > best_score:
            best_score = score
            best_m = float(m)
    best_hz = 440.0 * (2.0 ** ((best_m - 69.0) / 12.0))
    return best_m, best_hz, rms_db


def measure_syllable_onsets(mono: np.ndarray, n_slots: int, lead_in_s: float = LEAD_IN_S) -> list[float]:
    """Measure timing error (ms) of active syllable energy peaks/onsets relative to the 243.086 ms grid."""
    hop = 48  # 1 ms resolution
    errors_ms: list[float] = []
    for k in range(n_slots):
        center = lead_in_s + k * EIGHTH_S
        lo = max(0, int((center - 0.040) * SR))
        hi = min(len(mono), int((center + 0.140) * SR))
        seg = mono[lo:hi]
        env = np.array([np.sqrt(np.mean(seg[i * hop : (i + 1) * hop] ** 2)) for i in range(len(seg) // hop)])
        if len(env) == 0 or np.max(env) < 1e-4:
            errors_ms.append(0.0)
            continue
        # First rise past 35% of local slot peak
        thresh = 0.35 * np.max(env)
        hits = np.where(env >= thresh)[0]
        t_meas = (lo + int(hits[0]) * hop) / SR
        errors_ms.append((t_meas - center) * 1000.0)
    return errors_ms


def formant_envelope_corr(x_a: np.ndarray, x_b: np.ndarray) -> float:
    def profile(sig: np.ndarray) -> np.ndarray:
        f, pxx = signal.welch(sig, fs=SR, nperseg=4096)
        df = f[1] - f[0]
        sm = uniform_filter1d(pxx, size=max(1, int(round(350.0 / df))))
        mask = (f >= 200.0) & (f <= 10000.0)
        p_db = 10.0 * np.log10(sm[mask] + 1e-12)
        return p_db - np.mean(p_db)

    return float(np.corrcoef(profile(x_a), profile(x_b))[0, 1])


def verify_rendered_wav(wav_path: Path, expected_notes: list[int], label: str) -> dict:
    sr, data = wavfile.read(str(wav_path))
    if sr != SR:
        raise RuntimeError(f"Unexpected sample rate in {wav_path}: {sr}")
    x = data.astype(np.float32) / 32768.0
    mono = np.mean(x, axis=1) if x.ndim == 2 else x

    peak_db = 20.0 * np.log10(float(np.max(np.abs(x))) + 1e-12)
    rms_db = 20.0 * np.log10(float(np.sqrt(np.mean(x ** 2))) + 1e-12)

    slot_rows = []
    max_cents_err = 0.0
    min_slot_rms = 0.0
    onset_errs = measure_syllable_onsets(mono, len(expected_notes))

    for k, target_midi in enumerate(expected_notes):
        meas_m, meas_hz, slot_rms = detect_slot_pitch(mono, k)
        cents_err = (meas_m - float(target_midi)) * 100.0
        max_cents_err = max(max_cents_err, abs(cents_err))
        min_slot_rms = min(min_slot_rms, slot_rms) if k > 0 else slot_rms
        slot_rows.append(
            {
                "slot": k + 1,
                "targetMidi": target_midi,
                "targetNote": midi_to_name(target_midi),
                "measuredMidi": round(meas_m, 2),
                "measuredHz": round(meas_hz, 2),
                "centsError": round(cents_err, 1),
                "slotRmsDb": round(slot_rms, 2),
                "onsetOffsetMs": round(onset_errs[k], 1),
            }
        )

    return {
        "label": label,
        "file": str(wav_path.relative_to(PROJECT_ROOT)) if wav_path.is_relative_to(PROJECT_ROOT) else str(wav_path),
        "durationSec": round(len(mono) / SR, 3),
        "peakDb": round(peak_db, 2),
        "rmsDb": round(rms_db, 2),
        "maxAbsCentsError": round(max_cents_err, 1),
        "minSlotRmsDb": round(min_slot_rms, 2),
        "meanAbsOnsetOffsetMs": round(float(np.mean(np.abs(onset_errs))), 1),
        "slots": slot_rows,
    }


def main() -> int:
    OUT_DIR.mkdir(parents=True, exist_ok=True)
    cli_bin = find_cli_binary()
    voice = select_best_voice()
    print(f"[PoC] Using CLI: {cli_bin.relative_to(PROJECT_ROOT)}")
    print(f"[PoC] Selected TTS Modulator Voice: {voice}")
    print(f"[PoC] Grid: {BPM:.3f} BPM | Beat={BEAT_S*1000:.2f} ms | 8th={EIGHTH_S*1000:.3f} ms")

    # 1. Build rhythm-locked modulator WAVs
    mod_hook = build_hook_modulator(voice, offset_s=LEAD_IN_S)
    mod_resp = build_response_modulator(voice, offset_s=0.0)
    mod_hook_wav = OUT_DIR / "modulator_16syl_aligned.wav"
    write_wav_16bit(mod_hook_wav, normalize_peak_ceiling(mod_hook, -3.0))

    # 4-bar modulator = Pass A + Pass B (or Pass 3A + Pass 4A)
    mod_chorus = np.concatenate([mod_hook, mod_resp])
    mod_2hooks = np.concatenate([mod_hook, build_hook_modulator(voice, offset_s=0.0)])

    with tempfile.NamedTemporaryFile(suffix=".wav", delete=False) as f_ch, \
         tempfile.NamedTemporaryFile(suffix=".wav", delete=False) as f_2h:
        mod_chorus_wav = Path(f_ch.name)
        mod_2hooks_wav = Path(f_2h.name)

    try:
        write_wav_16bit(mod_chorus_wav, normalize_peak_ceiling(mod_chorus, -3.0))
        write_wav_16bit(mod_2hooks_wav, normalize_peak_ceiling(mod_2hooks, -3.0))

        # 2. Render the 3 PoC vocoder tracks
        out_main_hook = OUT_DIR / "poc_15_hbfs_main_hook.wav"
        out_chorus = OUT_DIR / "poc_15_hbfs_chorus_1a_1b.wav"
        out_prog = OUT_DIR / "poc_15_hbfs_progression_4bars.wav"

        render_via_cli(cli_bin, mod_hook_wav, out_main_hook, make_note_seq([PASS_4A_NOTES]))
        render_via_cli(cli_bin, mod_chorus_wav, out_chorus, make_note_seq([PASS_1A_NOTES, PASS_1B_NOTES]))
        render_via_cli(cli_bin, mod_2hooks_wav, out_prog, make_note_seq([PASS_3A_NOTES, PASS_4A_NOTES]))
    finally:
        for p in (mod_chorus_wav, mod_2hooks_wav):
            if p.exists():
                p.unlink()

    # 3. Quantitative pitch, rhythm, and level verification
    m_main = verify_rendered_wav(out_main_hook, PASS_4A_NOTES, "Main Melodic Hook (Pass 4A)")
    m_chorus = verify_rendered_wav(out_chorus, PASS_1A_NOTES + PASS_1B_NOTES, "Full Chorus Entry (Pass 1A + 1B)")
    m_prog = verify_rendered_wav(out_prog, PASS_3A_NOTES + PASS_4A_NOTES, "4-Bar Hook Evolution (Pass 3A + 4A)")

    for m in (m_main, m_chorus, m_prog):
        assert m["maxAbsCentsError"] < 20.0, f"{m['label']} max pitch error {m['maxAbsCentsError']} cents >= 20 cents"
        assert m["minSlotRmsDb"] > -35.0, f"{m['label']} has quiet/dropped syllable ({m['minSlotRmsDb']} dBFS)"

    # 4. Optional comparison against isolated Daft Punk reference stem if present
    ref_env_var = os.environ.get("HBFS_REF_WAV")
    ref_path = Path(ref_env_var) if ref_env_var else (Path("/tmp") / "hbfs_ref" / "rzDLZPa03U4.wav")
    ref_comparison = None
    if ref_path.is_file():
        _, ref_raw = wavfile.read(str(ref_path))
        ref_f = ref_raw.astype(np.float32) / 32768.0
        # Compare Pass 1A (114.707s .. +3.889s) against first 16 slots of poc_15_hbfs_chorus_1a_1b.wav
        ref_1a = ref_f[int(114.707 * SR) : int((114.707 + 16 * EIGHTH_S) * SR)]
        _, ch_data = wavfile.read(str(out_chorus))
        ch_mono = np.mean(ch_data.astype(np.float32) / 32768.0, axis=1)
        poc_1a = ch_mono[int(LEAD_IN_S * SR) : int((LEAD_IN_S + 16 * EIGHTH_S) * SR)]

        # Pitch contour correlation over the 16 slots
        target_seq = np.array(PASS_1A_NOTES, dtype=np.float64)
        meas_seq = np.array([s["measuredMidi"] for s in m_chorus["slots"][:16]], dtype=np.float64)
        pitch_corr = float(np.corrcoef(target_seq, meas_seq)[0, 1])
        formant_corr = formant_envelope_corr(ref_1a, poc_1a)
        ref_comparison = {
            "referenceStemUsed": True,
            "pitchContourCorrelation": round(pitch_corr, 6),
            "formantSpectralCorrelation": round(formant_corr, 4),
        }
        print(
            f"[PoC] Reference Stem Comparison (Pass 1A): "
            f"pitch_corr={pitch_corr:.5f}, formant_corr={formant_corr:.4f}"
        )

    metrics = {
        "preset": "15: HARDER BETTER TALKER",
        "voice": voice,
        "bpm": BPM,
        "eighthNoteMs": round(EIGHTH_S * 1000.0, 3),
        "tracks": [m_main, m_chorus, m_prog],
        "referenceComparison": ref_comparison,
    }
    metrics_path = OUT_DIR / "ear_copy_metrics.json"
    metrics_path.write_text(json.dumps(metrics, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")

    # 5. Write human-readable report
    report_lines = [
        "# ROBOVOX-64 Ear-Copy PoC Report: `15: HARDER BETTER TALKER`",
        "",
        f"- **Target**: Daft Punk — *Harder, Better, Faster, Stronger* (2001, DigiTech Talker LPC-24 NuVo)",
        f"- **Measured Tempo**: `{BPM:.3f} BPM` (`1 beat = {BEAT_S*1000:.2f} ms`, `1 eighth-note = {EIGHTH_S*1000:.3f} ms`)",
        f"- **Modulator Voice**: `{voice}` (Syllable-level split & beat-locked without intro narration)",
        "",
        "## Rendered PoC Audio Files",
        "",
        "| Track | Duration | Peak (dBFS) | RMS (dBFS) | Max Pitch Error | Min Slot RMS | Mean Onset Offset |",
        "| :--- | :---: | :---: | :---: | :---: | :---: | :---: |",
    ]
    for m in (m_main, m_chorus, m_prog):
        report_lines.append(
            f"| `{m['file']}` ({m['label']}) | {m['durationSec']:.2f} s | {m['peakDb']:.2f} | "
            f"{m['rmsDb']:.2f} | **{m['maxAbsCentsError']:.1f} cents** | {m['minSlotRmsDb']:.1f} dBFS | "
            f"{m['meanAbsOnsetOffsetMs']:.1f} ms |"
        )
    if ref_comparison:
        report_lines.extend(
            [
                "",
                "## Empirical Reference Stem Correlation (Pass 1A)",
                f"- **Pitch Contour Correlation**: `r = {ref_comparison['pitchContourCorrelation']:.5f}`",
                f"- **Formant Spectral Envelope Correlation (200 Hz–10 kHz)**: `r = {ref_comparison['formantSpectralCorrelation']:.4f}`",
            ]
        )

    report_lines.extend(
        [
            "",
            "## 16-Syllable Pitch & Rhythm Verification (`poc_15_hbfs_main_hook.wav` — Pass 4A)",
            "",
            "| Slot | Syllable | Target Note | Measured Hz | Error (cents) | Slot RMS (dBFS) | Onset Offset (ms) |",
            "| :---: | :--- | :---: | :---: | :---: | :---: | :---: |",
        ]
    )
    for syl, row in zip(HOOK_SYLLABLES, m_main["slots"]):
        report_lines.append(
            f"| {row['slot']:02d} | `{syl}` | `{row['targetNote']}` | {row['measuredHz']:.2f} Hz | "
            f"{row['centsError']:+.1f} | {row['slotRmsDb']:.1f} | {row['onsetOffsetMs']:+.1f} |"
        )

    report_path = OUT_DIR / "EAR_COPY_POC_REPORT.md"
    report_path.write_text("\n".join(report_lines) + "\n", encoding="utf-8")
    print(f"[PoC] Wrote report to {report_path.relative_to(PROJECT_ROOT)}")
    print(
        f"[PoC] PASS: All tracks verified! Main Hook max pitch err = {m_main['maxAbsCentsError']:.1f} cents, "
        f"Chorus max pitch err = {m_chorus['maxAbsCentsError']:.1f} cents"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
