"""Normalizes the raw `say` render and detects word / syllable boundaries by energy.

Usage: e2e_segment.py raw.wav out.wav out.json [--voice NAME] [--phrase TEXT]

Method (10 ms frames, RMS in dBFS after -12 dBFS peak normalization):
- active frame: RMS > (loudest frame - 40 dB). Runs of active frames separated by < 80 ms are merged
  (no stop closures exist inside "Hello"); runs shorter than 100 ms are dropped. Exactly two words
  are required.
- syllable split ("Hel" | "lo"): the /l/ is the "darkest" sonorant of the word, so the split is the
  minimum of the 30 ms-smoothed spectral tilt (1-3 kHz band dB minus 150-1000 Hz band dB) inside
  20-60 % of the word (the window skips the /h/ onset and the long /oU/ decay). The loudness
  envelope itself is flat through /l/ for this voice, so it cannot be used.
- 300 ms of digital silence is prepended and 200 ms appended (the raw `say` render starts speaking
  after 10 ms), so leading / trailing silence can be asserted.
"""
import argparse
import json
import warnings
from pathlib import Path

import numpy as np
from scipy import signal
from scipy.io import wavfile

warnings.filterwarnings("ignore", category=wavfile.WavFileWarning)  # afconvert writes an extra chunk

FRAME_S = 0.010
TARGET_PEAK_DB = -12.0
LEAD_S, TRAIL_S = 0.30, 0.20


def frame_db(x: np.ndarray, rate: int) -> np.ndarray:
    hop = int(round(FRAME_S * rate))
    n = len(x) // hop
    frames = x[: n * hop].reshape(n, hop)
    return 10.0 * np.log10(np.mean(frames**2, axis=1) + 1e-20)


def active_runs(db: np.ndarray, gap_frames=8, min_frames=10):
    active = db > db.max() - 40.0
    edges = np.flatnonzero(np.diff(np.concatenate([[0], active.astype(int), [0]])))
    runs = [[int(s), int(e)] for s, e in zip(edges[::2], edges[1::2])]
    merged = []
    for run in runs:
        if merged and run[0] - merged[-1][1] < gap_frames:
            merged[-1][1] = run[1]
        else:
            merged.append(run)
    return [r for r in merged if r[1] - r[0] >= min_frames]


def band_db(x: np.ndarray, rate: int, lo: float, hi: float) -> np.ndarray:
    sos = signal.butter(4, [lo, hi], btype="band", fs=rate, output="sos")
    return frame_db(signal.sosfiltfilt(sos, x), rate)


def syllable_split(x: np.ndarray, rate: int, start: int, end: int) -> int:
    tilt = band_db(x, rate, 1000.0, 3000.0) - band_db(x, rate, 150.0, 1000.0)
    smooth = np.convolve(tilt, np.ones(3) / 3.0, mode="same")
    lo = start + int(0.20 * (end - start))
    hi = start + int(0.60 * (end - start))
    return lo + int(np.argmin(smooth[lo:hi]))


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("raw")
    ap.add_argument("out_wav")
    ap.add_argument("out_json")
    ap.add_argument("--voice", default="default")
    ap.add_argument("--phrase", default="")
    a = ap.parse_args()

    rate, data = wavfile.read(a.raw)
    x = data.astype(np.float64) / 32768.0
    x *= 10.0 ** (TARGET_PEAK_DB / 20.0) / np.max(np.abs(x))
    x = np.concatenate([np.zeros(int(LEAD_S * rate)), x, np.zeros(int(TRAIL_S * rate))])
    wavfile.write(a.out_wav, rate, np.round(x * 32767.0).astype(np.int16))

    db = frame_db(x, rate)
    runs = active_runs(db)
    if len(runs) != 2:
        raise SystemExit(f"expected 2 words, found {len(runs)} active regions: {runs}")
    words = []
    for start, end in runs:
        split = syllable_split(x, rate, start, end)
        words.append({"start": start * FRAME_S, "end": end * FRAME_S, "syllable_split": split * FRAME_S})
    seg = {
        "voice": a.voice,
        "phrase": a.phrase,
        "sample_rate": rate,
        "duration": len(x) / rate,
        "peak_dbfs": TARGET_PEAK_DB,
        "frame_s": FRAME_S,
        "active_threshold_db": float(db.max() - 40.0),
        "words": words,
        "gap": {"start": words[0]["end"], "end": words[1]["start"]},
        "syllables": [[w[a], w[b]] for w in words for a, b in (("start", "syllable_split"), ("syllable_split", "end"))],
    }
    Path(a.out_json).write_text(json.dumps(seg, indent=2))
    w1, w2 = words
    print(f"fixture: {a.out_wav} (voice: {a.voice}, {seg['duration']:.2f} s) | "
          f"word1 {w1['start']:.2f}-{w1['end']:.2f} s, gap {seg['gap']['start']:.2f}-{seg['gap']['end']:.2f} s, "
          f"word2 {w2['start']:.2f}-{w2['end']:.2f} s | splits {w1['syllable_split']:.2f}, {w2['syllable_split']:.2f}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
