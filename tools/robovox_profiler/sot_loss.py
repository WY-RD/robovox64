"""1D 2-Wasserstein Spectral Optimal Transport (ICASSP 2024 arXiv:2312.14507) + Multi-Resolution Loss."""

from __future__ import annotations

import numpy as np
from scipy import signal

_BAND_CENTERS_16 = np.array(
    [112.0 * ((7600.0 / 112.0) ** (k / 15.0)) for k in range(16)],
    dtype=np.float64,
)


def _frame_sot_w2(
    mag_ref: np.ndarray,
    mag_est: np.ndarray,
    log_pos: np.ndarray,
    n_quantiles: int = 128,
) -> float:
    """Compute mean frame-wise 1D 2-Wasserstein distance over normalized power spectra."""
    p_ref = mag_ref * mag_ref + 1e-12
    p_est = mag_est * mag_est + 1e-12

    # Frame energy weighting so silent frames do not dominate
    frame_w = np.sqrt(np.sum(p_ref, axis=0))
    frame_w = frame_w / max(float(np.sum(frame_w)), 1e-12)

    cdf_ref = np.cumsum(p_ref, axis=0)
    cdf_ref /= np.maximum(cdf_ref[-1:, :], 1e-12)
    cdf_est = np.cumsum(p_est, axis=0)
    cdf_est /= np.maximum(cdf_est[-1:, :], 1e-12)

    q_grid = np.linspace(0.0, 1.0, n_quantiles, dtype=np.float64)
    total_w2 = 0.0
    n_frames = mag_ref.shape[1]
    for t in range(n_frames):
        inv_ref = np.interp(q_grid, cdf_ref[:, t], log_pos)
        inv_est = np.interp(q_grid, cdf_est[:, t], log_pos)
        total_w2 += float(frame_w[t]) * float(np.mean((inv_ref - inv_est) ** 2))
    return total_w2


def _band16_log_env_rmse(x: np.ndarray, y: np.ndarray, sr: int) -> float:
    """Compute mean-centered 16-band log-envelope RMSE (normalized by 12 dB)."""
    n_fft = min(2048, len(x))
    hop = max(128, n_fft // 4)
    win = np.hanning(n_fft).astype(np.float64)
    freqs = np.fft.rfftfreq(n_fft, d=1.0 / sr)
    px = np.zeros_like(freqs)
    py = np.zeros_like(freqs)
    frames = 0
    for s in range(0, max(1, len(x) - n_fft + 1), hop):
        sx = x[s : s + n_fft]
        sy = y[s : s + n_fft]
        if len(sx) < n_fft:
            sx = np.pad(sx, (0, n_fft - len(sx)))
            sy = np.pad(sy, (0, n_fft - len(sy)))
        mx = np.abs(np.fft.rfft(sx * win))
        my = np.abs(np.fft.rfft(sy * win))
        px += mx * mx
        py += my * my
        frames += 1

    px /= max(1, frames)
    py /= max(1, frames)
    bx = np.zeros(16, dtype=np.float64)
    by = np.zeros(16, dtype=np.float64)
    for k, fc in enumerate(_BAND_CENTERS_16):
        lo = fc * (2.0 ** (-0.25)) if k > 0 else 75.0
        hi = fc * (2.0 ** 0.25) if k < 15 else 9500.0
        mask = (freqs >= lo) & (freqs <= hi)
        if np.any(mask):
            bx[k] = 10.0 * np.log10(max(float(np.mean(px[mask])), 1e-12))
            by[k] = 10.0 * np.log10(max(float(np.mean(py[mask])), 1e-12))
    bx -= np.mean(bx)
    by -= np.mean(by)
    rmse_db = float(np.sqrt(np.mean((bx - by) ** 2)))
    return rmse_db / 12.0


def _modulation_spectrum_8_90_loss(x: np.ndarray, y: np.ndarray, sr: int) -> float:
    """Compute L1 distance between normalized 8-90 Hz amplitude modulation spectra."""
    hop = max(32, int(0.004 * sr))  # ~250 Hz envelope rate (Nyquist 125 Hz > 90 Hz)
    frame_len = hop * 2
    if len(x) < frame_len * 8:
        return 0.0

    n_frames = (len(x) - frame_len) // hop + 1
    env_x = np.empty(n_frames, dtype=np.float64)
    env_y = np.empty(n_frames, dtype=np.float64)
    for i in range(n_frames):
        s = i * hop
        sx = x[s : s + frame_len]
        sy = y[s : s + frame_len]
        env_x[i] = float(np.sqrt(np.mean(sx * sx) + 1e-12))
        env_y[i] = float(np.sqrt(np.mean(sy * sy) + 1e-12))

    win = np.hanning(n_frames).astype(np.float64)
    mx = np.abs(np.fft.rfft((env_x - np.mean(env_x)) * win))
    my = np.abs(np.fft.rfft((env_y - np.mean(env_y)) * win))
    mod_freqs = np.fft.rfftfreq(n_frames, d=hop / float(sr))
    band = (mod_freqs >= 8.0) & (mod_freqs <= 90.0)
    if not np.any(band):
        return 0.0
    sx_b = mx[band]
    sy_b = my[band]
    sx_b = sx_b / max(float(np.sum(sx_b)), 1e-12)
    sy_b = sy_b / max(float(np.sum(sy_b)), 1e-12)
    return float(np.sum(np.abs(sx_b - sy_b)))


def multi_resolution_sot_loss(ref: np.ndarray, est: np.ndarray, sr: int) -> float:
    """Combined L_SOT (W2^2) + L_lin + 16-band log-envelope RMSE + 8-90 Hz modulation spectrum loss."""
    n = min(len(ref), len(est))
    if n < 512:
        return 10.0
    x = ref[:n].astype(np.float64)
    y = est[:n].astype(np.float64)

    # Normalize overall RMS so timbre loss is independent of raw level trim
    x = x / max(float(np.sqrt(np.mean(x * x))), 1e-6)
    y = y / max(float(np.sqrt(np.mean(y * y))), 1e-6)

    loss_total = 0.0
    fft_sizes = (512, 1024, 2048)
    for n_fft in fft_sizes:
        hop = n_fft // 4
        win = signal.windows.flattop(n_fft, sym=False)
        _, _, Zx = signal.stft(x, fs=sr, window=win, nperseg=n_fft, noverlap=n_fft - hop)
        _, _, Zy = signal.stft(y, fs=sr, window=win, nperseg=n_fft, noverlap=n_fft - hop)
        mx = np.abs(Zx)
        my = np.abs(Zy)
        freqs = np.fft.rfftfreq(n_fft, d=1.0 / sr)
        # Normalized log-frequency ground coordinates [0, 1] above 40 Hz
        log_f = np.log2(np.maximum(freqs, 40.0) / 40.0)
        log_pos = log_f / max(float(log_f[-1]), 1.0)

        w2 = _frame_sot_w2(mx, my, log_pos, n_quantiles=96)
        l_lin = float(np.mean(np.abs(mx - my))) / max(float(np.mean(mx)), 1e-6)
        loss_total += w2 + 0.05 * l_lin

    sot_mean = loss_total / len(fft_sizes)
    env16_loss = _band16_log_env_rmse(x, y, sr)
    mod_loss = _modulation_spectrum_8_90_loss(x, y, sr)
    return float(sot_mean + 0.12 * env16_loss + 0.15 * mod_loss)
