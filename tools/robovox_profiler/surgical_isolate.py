"""Stage P2: Slice-targeted vocal isolation (BS-RoFormer / ONNX MDX-Net + Phase-Coherent Vocoder Re-Fusion)."""

from __future__ import annotations

import shutil
import subprocess
import tempfile
from pathlib import Path
from typing import Any

import numpy as np
from scipy import ndimage, signal

from .audio_io import load_audio_any, save_wav_16
from .onnx_separator import is_onnx_available, separate_vocals_onnx


def _comodulation_scores(mag_m: np.ndarray, hi_env: np.ndarray, fs_env: float) -> np.ndarray:
    """Compute per-bin 2-16 Hz envelope Pearson correlation with speech modulator envelope."""
    n_bins, n_frames = mag_m.shape
    if n_frames < 16 or fs_env <= 34.0:
        return np.zeros(n_bins, dtype=np.float32)

    nyq = 0.5 * fs_env
    lo = max(0.02, 2.0 / nyq)
    hi = min(0.95, 16.0 / nyq)
    if hi <= lo:
        return np.zeros(n_bins, dtype=np.float32)

    sos = signal.butter(2, [lo, hi], btype="bandpass", output="sos")
    if n_frames >= 18:
        hi_bp = signal.sosfiltfilt(sos, hi_env.astype(np.float64))
        mag_bp = signal.sosfiltfilt(sos, mag_m.astype(np.float64), axis=1)
    else:
        hi_bp = signal.sosfilt(sos, hi_env.astype(np.float64))
        mag_bp = signal.sosfilt(sos, mag_m.astype(np.float64), axis=1)

    x_c = hi_bp - np.mean(hi_bp)
    x_norm = float(np.linalg.norm(x_c))
    if x_norm < 1e-12:
        return np.zeros(n_bins, dtype=np.float32)

    y_c = mag_bp - np.mean(mag_bp, axis=1, keepdims=True)
    y_norm = np.linalg.norm(y_c, axis=1)
    corr = (y_c @ x_c) / np.maximum(y_norm * x_norm, 1e-12)
    return np.clip((corr - 0.15) / 0.55, 0.0, 1.0).astype(np.float32)


def _coherent_refusion_and_dereverb(stereo_slice: np.ndarray, sr: int) -> tuple[np.ndarray, dict[str, Any]]:
    """Fast deterministic center-vocal extraction, 2-16 Hz comodulated re-fusion, and <115 Hz kick suppression."""
    if stereo_slice.ndim == 1:
        mid = stereo_slice.astype(np.float32)
        side = np.zeros_like(mid)
    else:
        mid = 0.5 * (stereo_slice[:, 0] + stereo_slice[:, 1])
        side = 0.5 * (stereo_slice[:, 0] - stereo_slice[:, 1])

    # Check if input is already mono/dry (side energy negligible)
    mid_rms = float(np.sqrt(np.mean(mid * mid) + 1e-12))
    side_rms = float(np.sqrt(np.mean(side * side) + 1e-12))
    is_dry_stem = side_rms < 0.05 * mid_rms

    n_fft = 2048
    hop = 512
    _, _, Z_mid = signal.stft(mid, fs=sr, nperseg=n_fft, noverlap=n_fft - hop)
    _, _, Z_side = signal.stft(side, fs=sr, nperseg=n_fft, noverlap=n_fft - hop)
    freqs = np.fft.rfftfreq(n_fft, d=1.0 / sr)

    mag_m = np.abs(Z_mid)
    mag_s = np.abs(Z_side)

    # 1. Center-priority lead/karaoke mask (suppresses stereo backing harmony & wide pads)
    if is_dry_stem:
        lead_mask = np.ones_like(mag_m, dtype=np.float32)
    else:
        ratio = (mag_m * mag_m) / (mag_m * mag_m + 1.8 * mag_s * mag_s + 1e-10)
        lead_mask = np.clip(ratio, 0.15, 1.0).astype(np.float32)

    # 2. Harmonic-percussive median filtering (suppresses broadband drums/hi-hats while keeping vocal harmonics)
    harm = ndimage.median_filter(mag_m, size=(1, 9))
    perc = ndimage.median_filter(mag_m, size=(9, 1))
    h_mask = (harm * harm) / (harm * harm + 0.65 * perc * perc + 1e-10)

    # 3. Coherent 2-16 Hz syllabic envelope re-fusion & comodulated vocoder harmonic preservation
    hi_band = (freqs >= 1200.0) & (freqs <= 4500.0)
    body_band = (freqs >= 130.0) & (freqs <= 950.0)
    hi_env = np.mean(mag_m[hi_band, :], axis=0)
    fs_env = float(sr) / float(hop)
    comod_score = _comodulation_scores(mag_m, hi_env, fs_env)

    # Smooth late-reverb subtraction (Dereverb)
    reverb_floor = ndimage.minimum_filter1d(mag_m, size=15, axis=1)
    dry_gain = np.clip(1.0 - 0.55 * (reverb_floor / (mag_m + 1e-9)), 0.25, 1.0)

    full_mask = lead_mask * (0.45 + 0.55 * h_mask) * dry_gain
    # Preserve 130-950 Hz body wherever high-band speech envelope is active
    hi_gate = np.clip(hi_env / (np.percentile(hi_env, 75) + 1e-9), 0.25, 1.0)[None, :]
    full_mask[body_band, :] = np.maximum(full_mask[body_band, :], 0.85 * lead_mask[body_band, :] * hi_gate)

    # Preserve speech-comodulated vocoder synth-carrier harmonics in 115-4500 Hz
    vocal_harm_band = (freqs >= 115.0) & (freqs <= 4500.0)
    comod_preserve = 0.88 * lead_mask[vocal_harm_band, :] * comod_score[vocal_harm_band, None] * hi_gate
    full_mask[vocal_harm_band, :] = np.maximum(full_mask[vocal_harm_band, :], comod_preserve)

    # Attenuate un-comodulated mono bass/drum bleed in 115-250 Hz
    low_bass_band = (freqs >= 115.0) & (freqs < 250.0)
    bass_gate = np.where(comod_score[low_bass_band] < 0.20, 0.35 + 3.25 * comod_score[low_bass_band], 1.0)[:, None]
    full_mask[low_bass_band, :] *= bass_gate

    # Suppress <115 Hz transient kick & sub-bass
    sub_band = freqs < 115.0
    sub_roll = np.clip((freqs[sub_band] - 45.0) / 70.0, 0.01, 0.35)[:, None]
    kick_supp = np.where(perc[sub_band, :] > 1.15 * harm[sub_band, :], 0.12, 0.50)
    full_mask[sub_band, :] *= sub_roll * kick_supp

    # Preserve >2.8 kHz consonants during unvoiced speech transients
    sib_band = freqs >= 2800.0
    full_mask[sib_band, :] = np.maximum(full_mask[sib_band, :], 0.65 * lead_mask[sib_band, :])

    _, isolated = signal.istft(Z_mid * full_mask, fs=sr, nperseg=n_fft, noverlap=n_fft - hop)
    isolated = isolated[: len(mid)].astype(np.float32)
    band_energy = np.sum(mag_m[vocal_harm_band, :] ** 2, axis=1)
    weighted_comod = float(np.sum(band_energy * comod_score[vocal_harm_band]) / max(float(np.sum(band_energy)), 1e-12))
    return isolated, {
        "backend": "deterministic_refusion_dsp",
        "is_dry_stem": is_dry_stem,
        "side_suppression_db": round(20.0 * float(np.log10(max(mid_rms, 1e-6) / max(side_rms, 1e-6))), 2),
        "mean_comodulation": round(weighted_comod, 3),
    }


def _onnx_refusion_postprocess(
    vocals_st: np.ndarray,
    other_st: np.ndarray,
    sr: int,
    onnx_meta: dict[str, Any],
) -> tuple[np.ndarray, dict[str, Any]]:
    """Recover 2-16 Hz syllabic-comodulated 130-3400 Hz vocoder harmonics from `other` and suppress <115 Hz kick."""
    v_mono = vocals_st.mean(axis=1).astype(np.float32) if vocals_st.ndim == 2 else vocals_st.astype(np.float32)
    o_mono = other_st.mean(axis=1).astype(np.float32) if other_st.ndim == 2 else other_st.astype(np.float32)

    if len(v_mono) < 512:
        return v_mono, {
            "backend": "onnx_mdx_voc_ft_refusion",
            "model": onnx_meta.get("model", ""),
            "n_chunks": onnx_meta.get("n_chunks", 1),
            "providers": onnx_meta.get("providers", []),
            "is_dry_stem": False,
            "mean_comodulation": 0.0,
        }

    n_fft = 2048
    hop = 512
    _, _, Z_v = signal.stft(v_mono, fs=sr, nperseg=n_fft, noverlap=n_fft - hop)
    _, _, Z_o = signal.stft(o_mono, fs=sr, nperseg=n_fft, noverlap=n_fft - hop)
    freqs = np.fft.rfftfreq(n_fft, d=1.0 / sr)

    mag_v = np.abs(Z_v)
    mag_o = np.abs(Z_o)
    hi_band = (freqs >= 1200.0) & (freqs <= 4500.0)
    hi_env = np.mean(mag_v[hi_band, :], axis=0)
    fs_env = float(sr) / float(hop)
    comod_other = _comodulation_scores(mag_o, hi_env, fs_env)
    hi_gate = np.clip(hi_env / (np.percentile(hi_env, 75) + 1e-9), 0.20, 1.0)[None, :]

    Z_fused = Z_v.copy()
    harm_band = (freqs >= 130.0) & (freqs <= 3400.0)
    recovery_gain = 0.55 * comod_other[harm_band, None] * hi_gate
    Z_fused[harm_band, :] += Z_o[harm_band, :] * recovery_gain

    sub_band = freqs < 115.0
    sub_roll = np.clip((freqs[sub_band] - 45.0) / 70.0, 0.01, 0.25)[:, None]
    Z_fused[sub_band, :] *= sub_roll

    _, isolated = signal.istft(Z_fused, fs=sr, nperseg=n_fft, noverlap=n_fft - hop)
    isolated = isolated[: len(v_mono)].astype(np.float32)

    mag_fused = np.abs(Z_fused)
    comod_fused = _comodulation_scores(mag_fused, hi_env, fs_env)
    band_energy = np.sum(mag_fused[harm_band, :] ** 2, axis=1)
    mean_comod = float(np.sum(band_energy * comod_fused[harm_band]) / max(float(np.sum(band_energy)), 1e-12))
    return isolated, {
        "backend": "onnx_mdx_voc_ft_refusion",
        "model": onnx_meta.get("model", ""),
        "n_chunks": onnx_meta.get("n_chunks", 1),
        "providers": onnx_meta.get("providers", []),
        "is_dry_stem": False,
        "mean_comodulation": round(mean_comod, 3),
    }


def isolate_vocal_slice(
    stereo: np.ndarray,
    sr: int,
    start_sec: float,
    duration_sec: float,
    deep_ml: bool = False,
    use_onnx: bool = True,
) -> tuple[np.ndarray, np.ndarray, dict[str, Any]]:
    """Crop [start_sec, start_sec + duration_sec] and isolate the clean robot-vocal lead."""
    total_sec = len(stereo) / float(sr)
    s_clamped = float(np.clip(start_sec, 0.0, max(0.0, total_sec - 0.5)))
    d_clamped = float(np.clip(duration_sec, 1.0, max(1.0, total_sec - s_clamped)))

    pad_s = min(0.5, s_clamped)
    pad_e = min(0.5, max(0.0, total_sec - (s_clamped + d_clamped)))
    i0 = int(round((s_clamped - pad_s) * sr))
    i1 = int(round((s_clamped + d_clamped + pad_e) * sr))
    padded = stereo[i0:i1]

    # Exact unpadded target slice for original-anchored [REF] A/B comparison
    u0 = int(round(s_clamped * sr))
    u1 = int(round((s_clamped + d_clamped) * sr))
    raw_slice = stereo[u0:u1].mean(axis=1).astype(np.float32)

    pad_samples_pre = int(round(pad_s * sr))
    exact_len = u1 - u0

    if deep_ml:
        poc_py = Path("build/poc_extraction/.venv/bin/python")
        if poc_py.is_file():
            try:
                with tempfile.TemporaryDirectory(prefix="robovox_ml_iso_") as td:
                    td_path = Path(td)
                    in_wav = td_path / "slice.wav"
                    save_wav_16(in_wav, padded, sr)
                    cmd = [
                        str(poc_py),
                        "-m",
                        "audio_separator.utils.cli",
                        str(in_wav),
                        "--output_dir",
                        str(td_path),
                        "--output_format",
                        "WAV",
                        "--single_stem",
                        "Vocals",
                        "-m",
                        "model_bs_roformer_ep_317_sdr_12.9755.ckpt",
                    ]
                    subprocess.run(cmd, check=True, capture_output=True, timeout=180)
                    stems = list(td_path.glob("*Vocals*.wav"))
                    if stems:
                        iso_mono, _, _ = load_audio_any(stems[0], target_sr=sr)
                        iso_crop = iso_mono[pad_samples_pre : pad_samples_pre + exact_len]
                        return iso_crop, raw_slice, {"backend": "bs_roformer_1297_mps", "is_dry_stem": False}
            except Exception:
                pass

    if (use_onnx or deep_ml) and is_onnx_available():
        try:
            vocals_st, other_st, onnx_meta = separate_vocals_onnx(padded, sr)
            iso_padded, meta = _onnx_refusion_postprocess(vocals_st, other_st, sr, onnx_meta)
            iso_crop = iso_padded[pad_samples_pre : pad_samples_pre + exact_len]
            return iso_crop, raw_slice, meta
        except Exception:
            pass

    iso_padded, meta = _coherent_refusion_and_dereverb(padded, sr)
    iso_crop = iso_padded[pad_samples_pre : pad_samples_pre + exact_len]
    return iso_crop, raw_slice, meta
