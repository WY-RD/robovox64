"""Pure NumPy/SciPy + ONNX Runtime MDX-Net vocal separator (UVR-MDX-NET-Voc_FT.onnx, zero PyTorch)."""

from __future__ import annotations

import math
import os
from pathlib import Path
from typing import Any

import numpy as np
from scipy import signal

MDX_N_FFT = 7680
MDX_HOP_LENGTH = 1024
MDX_DIM_F = 3072
MDX_DIM_T = 256
MDX_COMPENSATE = 1.021
MDX_SAMPLE_RATE = 44100
MDX_MODEL_FILENAME = "UVR-MDX-NET-Voc_FT.onnx"

_SESSION_CACHE: dict[tuple[str, tuple[str, ...]], Any] = {}


def find_bundled_onnx_model() -> Path | None:
    """Locate UVR-MDX-NET-Voc_FT.onnx across bundled and user-installed locations."""
    env_path = os.environ.get("ROBOVOX_ONNX_MODEL_PATH", "").strip()
    if env_path:
        p = Path(env_path).expanduser()
        if p.is_file():
            return p

    root = Path(__file__).resolve().parents[2]
    candidates = (
        Path.home() / "Library/Application Support/Jarvis Lab/ROBOVOX-64/profiler/models" / MDX_MODEL_FILENAME,
        root / "models" / MDX_MODEL_FILENAME,
        root / "build/poc_extraction/models/uvr" / MDX_MODEL_FILENAME,
    )
    for cand in candidates:
        if cand.is_file():
            return cand
    return None


def is_onnx_available(model_path: Path | str | None = None) -> bool:
    """Return True if onnxruntime is importable and the MDX-Net ONNX model exists."""
    try:
        import onnxruntime as ort  # noqa: F401
    except Exception:
        return False

    if model_path is not None:
        return Path(model_path).is_file()
    return find_bundled_onnx_model() is not None


def _ensure_stereo(audio: np.ndarray) -> np.ndarray:
    arr = np.asarray(audio, dtype=np.float32)
    if arr.ndim == 1:
        return np.stack([arr, arr], axis=1)
    if arr.ndim == 2 and arr.shape[1] == 1:
        return np.repeat(arr, 2, axis=1)
    if arr.ndim == 2 and arr.shape[1] >= 2:
        return arr[:, :2]
    raise ValueError(f"Unsupported audio shape for stereo separation: {arr.shape}")


def _resample_stereo(stereo: np.ndarray, src_sr: int, dst_sr: int) -> np.ndarray:
    if src_sr == dst_sr or len(stereo) == 0:
        return stereo.astype(np.float32, copy=False)
    g = math.gcd(int(src_sr), int(dst_sr))
    up = int(dst_sr) // g
    down = int(src_sr) // g
    resampled = signal.resample_poly(stereo.astype(np.float64), up, down, axis=0)
    return resampled.astype(np.float32)


def _reflect_pad_1d(x: np.ndarray, pad: int) -> np.ndarray:
    if pad <= 0:
        return x
    n = len(x)
    if n <= 1:
        return np.pad(x, (pad, pad), mode="edge")
    # np.pad(..., mode="reflect") handles pad >= n by repeating reflections in NumPy,
    # but for safety when n < pad + 1 on older edge cases, symmetric/reflect works for n >= 2.
    return np.pad(x, (pad, pad), mode="reflect")


def mdx_stft(
    stereo: np.ndarray,
    n_fft: int = MDX_N_FFT,
    hop_length: int = MDX_HOP_LENGTH,
) -> np.ndarray:
    """Compute unscaled rfft STFT with periodic Hann window and center reflect padding.

    Returns complex128 array of shape (2, n_fft // 2 + 1, n_frames).
    """
    st = _ensure_stereo(stereo)
    win = np.hanning(n_fft + 1)[:-1].astype(np.float64)
    pad = n_fft // 2
    n_bins = n_fft // 2 + 1

    specs = []
    for ch in range(2):
        x_pad = _reflect_pad_1d(st[:, ch].astype(np.float64), pad)
        n_frames = 1 + max(0, (len(x_pad) - n_fft) // hop_length)
        # Vectorized strided frame extraction
        strides = (x_pad.strides[0] * hop_length, x_pad.strides[0])
        frames = np.lib.stride_tricks.as_strided(
            x_pad,
            shape=(n_frames, n_fft),
            strides=strides,
        )
        spec = np.fft.rfft(frames * win[None, :], n=n_fft, axis=1).T  # (n_bins, n_frames)
        specs.append(spec)
    return np.stack(specs, axis=0).reshape(2, n_bins, -1)


def mdx_istft(
    spec: np.ndarray,
    orig_len: int,
    n_fft: int = MDX_N_FFT,
    hop_length: int = MDX_HOP_LENGTH,
) -> np.ndarray:
    """Invert mdx_stft using COLA sum(w^2) normalization and center unpadding.

    Returns float32 stereo array of shape (orig_len, 2).
    """
    if orig_len <= 0:
        return np.zeros((0, 2), dtype=np.float32)

    win = np.hanning(n_fft + 1)[:-1].astype(np.float64)
    w_sq = win * win
    pad = n_fft // 2
    n_frames = spec.shape[2]
    n_padded = max(orig_len + 2 * pad, (n_frames - 1) * hop_length + n_fft)

    out = np.zeros((orig_len, 2), dtype=np.float32)
    for ch in range(2):
        y_pad = np.zeros(n_padded, dtype=np.float64)
        w_sum = np.zeros(n_padded, dtype=np.float64)
        frames_time = np.fft.irfft(spec[ch].T, n=n_fft, axis=1)  # (n_frames, n_fft)
        for i in range(n_frames):
            s = i * hop_length
            y_pad[s : s + n_fft] += frames_time[i] * win
            w_sum[s : s + n_fft] += w_sq
        valid = w_sum > 1e-12
        y_pad[valid] /= w_sum[valid]
        out[:, ch] = y_pad[pad : pad + orig_len].astype(np.float32)
    return out


def _get_ort_session(model_path: Path, providers: list[str]) -> tuple[Any, list[str]]:
    import onnxruntime as ort

    available = set(ort.get_available_providers())
    filtered = [p for p in providers if p in available]
    if not filtered:
        filtered = ["CPUExecutionProvider"]

    key = (str(model_path), tuple(filtered))
    if key in _SESSION_CACHE:
        return _SESSION_CACHE[key], filtered

    opts = ort.SessionOptions()
    opts.graph_optimization_level = ort.GraphOptimizationLevel.ORT_ENABLE_ALL
    try:
        sess = ort.InferenceSession(str(model_path), sess_options=opts, providers=filtered)
    except Exception:
        filtered = ["CPUExecutionProvider"]
        key = (str(model_path), tuple(filtered))
        if key in _SESSION_CACHE:
            return _SESSION_CACHE[key], filtered
        sess = ort.InferenceSession(str(model_path), sess_options=opts, providers=filtered)

    _SESSION_CACHE[key] = sess
    return sess, filtered


def separate_vocals_onnx(
    stereo: np.ndarray,
    sr: int,
    model_path: Path | str | None = None,
) -> tuple[np.ndarray, np.ndarray, dict[str, Any]]:
    """Separate stereo audio into (vocals, other, meta) using UVR-MDX-NET-Voc_FT.onnx.

    Uses pure NumPy/SciPy STFT/ISTFT and ONNX Runtime (zero PyTorch).
    """
    st_in = _ensure_stereo(stereo)
    orig_len = len(st_in)
    if orig_len == 0:
        empty = np.zeros((0, 2), dtype=np.float32)
        return empty, empty, {"backend": "onnx_mdx_voc_ft", "model": "", "providers": []}

    resolved_model = Path(model_path) if model_path is not None else find_bundled_onnx_model()
    if resolved_model is None or not resolved_model.is_file():
        raise FileNotFoundError(f"{MDX_MODEL_FILENAME} not found in bundled paths or ROBOVOX_ONNX_MODEL_PATH")

    st_44k = _resample_stereo(st_in, sr, MDX_SAMPLE_RATE)
    len_44k = len(st_44k)

    spec = mdx_stft(st_44k, n_fft=MDX_N_FFT, hop_length=MDX_HOP_LENGTH)  # (2, 3841, T)
    n_frames = spec.shape[2]
    n_chunks = max(1, math.ceil(n_frames / float(MDX_DIM_T)))

    # Use CPUExecutionProvider for <= 1 chunk (<= ~6s) to avoid CoreML compile overhead;
    # use CoreMLExecutionProvider + CPU fallback for multi-chunk audio.
    if n_chunks <= 1:
        req_providers = ["CPUExecutionProvider"]
    else:
        req_providers = ["CoreMLExecutionProvider", "CPUExecutionProvider"]

    sess, active_providers = _get_ort_session(resolved_model, req_providers)
    input_name = sess.get_inputs()[0].name
    output_name = sess.get_outputs()[0].name

    padded_frames = n_chunks * MDX_DIM_T
    spec_sub = np.zeros((2, MDX_DIM_F, padded_frames), dtype=np.complex128)
    spec_sub[:, :, :n_frames] = spec[:, :MDX_DIM_F, :]
    spec_sub[:, :3, :] = 0.0

    out_sub = np.zeros_like(spec_sub)
    tensor = np.empty((1, 4, MDX_DIM_F, MDX_DIM_T), dtype=np.float32)

    for c in range(n_chunks):
        t0 = c * MDX_DIM_T
        t1 = t0 + MDX_DIM_T
        chunk = spec_sub[:, :, t0:t1]
        tensor[0, 0] = chunk[0].real.astype(np.float32)
        tensor[0, 1] = chunk[0].imag.astype(np.float32)
        tensor[0, 2] = chunk[1].real.astype(np.float32)
        tensor[0, 3] = chunk[1].imag.astype(np.float32)

        pred = sess.run([output_name], {input_name: tensor})[0]  # (1, 4, 3072, 256)
        pred[:, :, :3, :] = 0.0
        out_sub[0, :, t0:t1] = pred[0, 0].astype(np.float64) + 1j * pred[0, 1].astype(np.float64)
        out_sub[1, :, t0:t1] = pred[0, 2].astype(np.float64) + 1j * pred[0, 3].astype(np.float64)

    out_spec = np.zeros_like(spec)
    out_spec[:, :MDX_DIM_F, :] = out_sub[:, :, :n_frames]
    out_spec[:, :3, :] = 0.0

    vocals_44k = mdx_istft(out_spec, len_44k, n_fft=MDX_N_FFT, hop_length=MDX_HOP_LENGTH) * MDX_COMPENSATE
    other_44k = st_44k - vocals_44k

    vocals_out = _resample_stereo(vocals_44k, MDX_SAMPLE_RATE, sr)
    other_out = _resample_stereo(other_44k, MDX_SAMPLE_RATE, sr)

    # Match exact original length
    if len(vocals_out) > orig_len:
        vocals_out = vocals_out[:orig_len]
        other_out = other_out[:orig_len]
    elif len(vocals_out) < orig_len:
        pad_len = orig_len - len(vocals_out)
        vocals_out = np.pad(vocals_out, ((0, pad_len), (0, 0)))
        other_out = np.pad(other_out, ((0, pad_len), (0, 0)))

    meta = {
        "backend": "onnx_mdx_voc_ft",
        "model": str(resolved_model),
        "n_chunks": n_chunks,
        "providers": active_providers,
    }
    return vocals_out.astype(np.float32), other_out.astype(np.float32), meta
