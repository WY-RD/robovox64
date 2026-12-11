"""Signal analysis helpers for the ROBOVOX-64 "Hello. Hello." end-to-end test.

All frame-based measures share one grid: 10 ms hops, frame k centred at k*10 ms + 5 ms.
"""
from dataclasses import dataclass
from pathlib import Path

import numpy as np
from scipy import signal
from scipy.io import wavfile

from test_wav_analysis import yin_track

HOP_S = 0.010
C3_HZ = 440.0 * 2.0 ** ((48 - 69) / 12.0)
# Engine band centres f_k = 120 * (6500/120)^(k/15); analysis bands span the geometric midpoints.
BAND_CENTRES = 120.0 * (6500.0 / 120.0) ** (np.arange(16) / 15.0)
_RATIO = (6500.0 / 120.0) ** (1.0 / 15.0)
BAND_EDGES = np.concatenate([BAND_CENTRES / np.sqrt(_RATIO), [BAND_CENTRES[-1] * np.sqrt(_RATIO)]])


@dataclass
class Audio:
    rate: int
    stereo: np.ndarray  # (n, 2) float64

    @property
    def mono(self) -> np.ndarray:
        return self.stereo.mean(axis=1)


def load(path: Path) -> Audio:
    rate, data = wavfile.read(path)
    x = data.astype(np.float64)
    if np.issubdtype(data.dtype, np.integer):
        x /= float(np.iinfo(data.dtype).max) + 1.0
    if x.ndim == 1:
        x = np.stack([x, x], axis=1)
    return Audio(rate, x)


def db(power, floor=1e-20):
    return 10.0 * np.log10(np.maximum(power, floor))


def frame_power(x: np.ndarray, rate: int) -> np.ndarray:
    hop = int(round(HOP_S * rate))
    n = len(x) // hop
    return np.mean(x[: n * hop].reshape(n, hop) ** 2, axis=1)


def frames_in(t0: float, t1: float, n: int) -> np.ndarray:
    """Indices of frames lying completely inside [t0, t1)."""
    k = np.arange(n)
    return k[(k * HOP_S >= t0) & ((k + 1) * HOP_S <= t1)]


def highpass_power(x: np.ndarray, rate: int, cutoff: float) -> np.ndarray:
    sos = signal.butter(8, cutoff, btype="high", fs=rate, output="sos")
    return frame_power(signal.sosfiltfilt(sos, x), rate)


def pitch_track(x: np.ndarray, rate: int, n_frames: int, win=640, hop=160):
    """YIN f0 / CMNDF minimum per grid frame. `win`/`hop` are in samples at YIN's internal 16 kHz;
    the signal is front-padded so that frame k is centred at (k + 0.5) * hop."""
    pad_front = int(round((win / 32000.0 - hop / 32000.0) * rate))
    padded = np.concatenate([np.zeros(pad_front), x, np.zeros(int(0.1 * rate))])
    f0, best, _ = yin_track(padded, rate, win=win, hop=hop)
    missing = max(0, n_frames - len(f0))
    f0 = np.pad(f0, (0, missing), constant_values=100.0)[:n_frames]
    best = np.pad(best, (0, missing), constant_values=1.0)[:n_frames]
    return f0, best


def band_energies(x: np.ndarray, rate: int, n_frames: int) -> np.ndarray:
    """(n_frames, 16) band powers in dB on the engine's 16 log bands; 2048-sample Hann STFT."""
    hop = int(round(HOP_S * rate))
    nper = 2048
    padded = np.concatenate([np.zeros(nper // 2 - hop // 2), x, np.zeros(nper)])
    freqs, _, z = signal.stft(padded, fs=rate, nperseg=nper, noverlap=nper - hop, boundary=None, padded=False)
    power = np.abs(z[:, :n_frames]) ** 2
    bands = np.stack([power[(freqs >= lo) & (freqs < hi)].sum(axis=0) for lo, hi in zip(BAND_EDGES[:-1], BAND_EDGES[1:])], axis=1)
    return db(bands, 1e-14)


def cents(f, ref):
    return 1200.0 * np.log2(np.asarray(f) / ref)


def fold_cents(c):
    """Fold a cents deviation into [-600, 600) (octave equivalence)."""
    return (np.asarray(c) + 600.0) % 1200.0 - 600.0


def pearson(a, b) -> float:
    a, b = np.asarray(a, float), np.asarray(b, float)
    if a.size < 3 or np.std(a) == 0.0 or np.std(b) == 0.0:
        return 0.0
    return float(np.corrcoef(a, b)[0, 1])


def time_normalise(m: np.ndarray, steps=50) -> np.ndarray:
    src = np.linspace(0.0, 1.0, m.shape[0])
    dst = np.linspace(0.0, 1.0, steps)
    return np.stack([np.interp(dst, src, m[:, j]) for j in range(m.shape[1])], axis=1)


def interior(mask: np.ndarray, margin: int) -> np.ndarray:
    """Frames of `mask` whose neighbours within +-margin frames are all in `mask`."""
    out = mask.copy()
    for s in range(1, margin + 1):
        out[s:] &= mask[:-s]
        out[:-s] &= mask[s:]
        out[:s] = False
        out[-s:] = False
    return out


def peak_frequency(x: np.ndarray, rate: int, n_frames: int, lo: float, hi: float) -> np.ndarray:
    """Per-frame frequency of the strongest spectral peak in [lo, hi] Hz (8192-sample Hann, parabolic)."""
    hop = int(round(HOP_S * rate))
    nper = 8192
    padded = np.concatenate([np.zeros(nper // 2 - hop // 2), x, np.zeros(nper)])
    freqs, _, z = signal.stft(padded, fs=rate, nperseg=nper, noverlap=nper - hop, boundary=None, padded=False)
    mag = db(np.abs(z[:, :n_frames]) ** 2, 1e-30)
    sel = np.flatnonzero((freqs >= lo) & (freqs <= hi))
    k = sel[np.argmax(mag[sel], axis=0)]
    cols = np.arange(mag.shape[1])
    a, b, c = mag[k - 1, cols], mag[k, cols], mag[k + 1, cols]
    den = a - 2.0 * b + c
    shift = np.where(np.abs(den) > 1e-12, 0.5 * (a - c) / np.where(np.abs(den) > 1e-12, den, 1.0), 0.0)
    return freqs[k] + np.clip(shift, -1.0, 1.0) * (freqs[1] - freqs[0])


def welch_db(x: np.ndarray, rate: int):
    freqs, psd = signal.welch(x, fs=rate, nperseg=16384)
    return freqs, db(psd, 1e-30)
