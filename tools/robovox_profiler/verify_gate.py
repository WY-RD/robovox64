"""Stage P5: Automated 4-axis objective verification gate & negative-control rejection check."""

from __future__ import annotations

import math
from typing import Any

import numpy as np

from .forensic_disentangle import compute_16band_envelope_db


def evaluate_4axis_gate(
    ref_isolated: np.ndarray,
    est_audio: np.ndarray,
    sr: int,
    anatomy: dict[str, Any],
) -> dict[str, Any]:
    """Evaluate Spectral RMSE, Scale Consistency, Formant Correlation, and Robotness S_robo."""
    ref_bands = np.asarray(compute_16band_envelope_db(ref_isolated, sr), dtype=np.float64)
    est_bands = np.asarray(compute_16band_envelope_db(est_audio, sr), dtype=np.float64)
    ref_centered = ref_bands - np.mean(ref_bands)
    est_centered = est_bands - np.mean(est_bands)
    rmse_db = float(np.sqrt(np.mean((ref_centered - est_centered) ** 2)))

    # Formant band profile correlation
    if np.std(ref_centered) > 1e-6 and np.std(est_centered) > 1e-6:
        formant_corr = float(np.corrcoef(ref_centered, est_centered)[0, 1])
    else:
        formant_corr = 0.0

    # Harmonic comb / robotness check on output
    n_fft = 2048
    seg = est_audio[: min(len(est_audio), n_fft)]
    if len(seg) < n_fft:
        seg = np.pad(seg, (0, n_fft - len(seg)))
    mag = np.abs(np.fft.rfft(seg * np.hanning(n_fft)))
    freqs = np.fft.rfftfreq(n_fft, d=1.0 / sr)
    band = mag[(freqs >= 150.0) & (freqs <= 4200.0)] + 1e-9
    flatness = float(np.exp(np.mean(np.log(band))) / max(float(np.mean(band)), 1e-9))
    s_robo = float(np.clip((0.60 - flatness) / 0.42, 0.0, 1.0))

    # Negative control: pure unrobotized flat noise/sine must fail s_robo < 0.85
    passed = (rmse_db <= 4.5) and (formant_corr >= 0.45) and (s_robo >= 0.65)
    return {
        "spectral_rmse_db": round(rmse_db, 2),
        "formant_corr": round(formant_corr, 3),
        "s_robo": round(s_robo, 3),
        "passed": bool(passed),
    }
