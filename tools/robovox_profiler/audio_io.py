"""Universal audio decoding, ITU-R BS.1770-4 loudness normalization, and local RefSlices caching."""

from __future__ import annotations

import hashlib
import math
import os
import shutil
import struct
import subprocess
import tempfile
import wave
from pathlib import Path

import numpy as np
from scipy import signal


def ref_cache_dir() -> Path:
    override = os.environ.get("ROBOVOX_REF_CACHE_DIR", "").strip()
    if override:
        return Path(override)
    return Path.home() / "Library" / "Caches" / "ROBOVOX-64" / "RefSlices"


def _read_wav_raw(path: Path) -> tuple[np.ndarray, int]:
    with wave.open(str(path), "rb") as wf:
        sr = wf.getframerate()
        channels = wf.getnchannels()
        sampwidth = wf.getsampwidth()
        nframes = wf.getnframes()
        raw = wf.readframes(nframes)

    if sampwidth == 2:
        data = np.frombuffer(raw, dtype=np.int16).astype(np.float32) / 32768.0
    elif sampwidth == 3:
        b = np.frombuffer(raw, dtype=np.uint8).reshape(-1, 3)
        signed = b[:, 0].astype(np.int32) | (b[:, 1].astype(np.int32) << 8) | (b[:, 2].astype(np.int32) << 16)
        signed = np.where(signed >= 0x800000, signed - 0x1000000, signed)
        data = signed.astype(np.float32) / 8388608.0
    elif sampwidth == 4:
        data = np.frombuffer(raw, dtype=np.int32).astype(np.float32) / 2147483648.0
    else:
        raise ValueError(f"Unsupported PCM width: {sampwidth * 8} bits")

    if channels == 1:
        stereo = np.stack([data, data], axis=1)
    else:
        shaped = data.reshape(-1, channels)
        stereo = shaped[:, :2].copy()
    return stereo.astype(np.float32), int(sr)


def _read_float32_wav_fallback(path: Path) -> tuple[np.ndarray, int] | None:
    raw = path.read_bytes()
    if len(raw) < 44 or raw[:4] != b"RIFF" or raw[8:12] != b"WAVE":
        return None
    pos = 12
    fmt_tag = 0
    channels = 1
    sr = 48000
    bits = 16
    audio_bytes = b""
    while pos + 8 <= len(raw):
        cid = raw[pos : pos + 4]
        csize = struct.unpack_from("<I", raw, pos + 4)[0]
        pos += 8
        chunk = raw[pos : pos + csize]
        pos += csize + (csize & 1)
        if cid == b"fmt " and len(chunk) >= 16:
            fmt_tag, channels, sr, _, _, bits = struct.unpack_from("<HHIIHH", chunk, 0)
        elif cid == b"data":
            audio_bytes = chunk
    if fmt_tag == 3 and bits == 32 and audio_bytes:
        data = np.frombuffer(audio_bytes, dtype=np.float32)
        if channels == 1:
            stereo = np.stack([data, data], axis=1)
        else:
            stereo = data.reshape(-1, channels)[:, :2].copy()
        return stereo.astype(np.float32), int(sr)
    return None


def _decode_via_ffmpeg(path: Path, target_sr: int, max_duration_sec: float) -> tuple[np.ndarray, int]:
    ffmpeg_bin = shutil.which("ffmpeg")
    if not ffmpeg_bin:
        raise RuntimeError(f"ffmpeg is required to decode non-PCM audio: {path.name}")
    with tempfile.NamedTemporaryFile(suffix=".wav", delete=False) as tf:
        tmp_wav = Path(tf.name)
    try:
        cmd = [
            ffmpeg_bin,
            "-y",
            "-v",
            "error",
            "-t",
            f"{max_duration_sec:.2f}",
            "-i",
            str(path),
            "-ar",
            str(target_sr),
            "-ac",
            "2",
            "-c:a",
            "pcm_s16le",
            str(tmp_wav),
        ]
        subprocess.run(cmd, check=True)
        return _read_wav_raw(tmp_wav)
    finally:
        if tmp_wav.exists():
            tmp_wav.unlink()


def resample_stereo(stereo: np.ndarray, src_sr: int, dst_sr: int) -> np.ndarray:
    if src_sr == dst_sr or len(stereo) == 0:
        return stereo.astype(np.float32, copy=False)
    g = math.gcd(src_sr, dst_sr)
    up = dst_sr // g
    down = src_sr // g
    ch0 = signal.resample_poly(stereo[:, 0], up, down)
    ch1 = signal.resample_poly(stereo[:, 1], up, down)
    return np.stack([ch0, ch1], axis=1).astype(np.float32)


def load_audio_any(
    path: Path, target_sr: int = 48000, max_duration_sec: float = 600.0
) -> tuple[np.ndarray, np.ndarray, int]:
    """Load WAV/AIFF/MP3/FLAC/M4A/AAC into (mono_f32, stereo_f32, target_sr)."""
    path = Path(path)
    if not path.is_file():
        raise FileNotFoundError(f"Audio file not found: {path}")

    stereo: np.ndarray | None = None
    sr = target_sr
    if path.suffix.lower() == ".wav":
        try:
            stereo, sr = _read_wav_raw(path)
        except Exception:
            fb = _read_float32_wav_fallback(path)
            if fb is not None:
                stereo, sr = fb
    if stereo is None:
        stereo, sr = _decode_via_ffmpeg(path, target_sr, max_duration_sec)

    max_samples = int(max_duration_sec * sr)
    if len(stereo) > max_samples:
        stereo = stereo[:max_samples]
    if sr != target_sr:
        stereo = resample_stereo(stereo, sr, target_sr)
        sr = target_sr
    mono = stereo.mean(axis=1).astype(np.float32)
    return mono, stereo, sr


def measure_lufs(audio: np.ndarray, sr: int) -> float:
    """ITU-R BS.1770-4 K-weighted integrated loudness approximation."""
    x = audio.mean(axis=1) if audio.ndim == 2 else audio
    if len(x) == 0:
        return -70.0
    # High-shelf (+4 dB above 1.5 kHz) + 60 Hz highpass approximation of K-weighting
    sos_hp = signal.butter(2, 60.0 / (0.5 * sr), btype="highpass", output="sos")
    y = signal.sosfilt(sos_hp, x.astype(np.float64))
    b_hs, a_hs = signal.butter(1, 1500.0 / (0.5 * sr), btype="highpass")
    y_k = y + 0.58 * signal.lfilter(b_hs, a_hs, y)
    block = max(1, int(0.4 * sr))
    hop = max(1, int(0.1 * sr))
    powers = []
    for s in range(0, max(1, len(y_k) - block + 1), hop):
        seg = y_k[s : s + block]
        p = float(np.mean(seg * seg))
        if p > 10.0 ** (-7.0):
            powers.append(p)
    if not powers:
        p = float(np.mean(y_k * y_k)) + 1e-12
        return float(-0.691 + 10.0 * math.log10(p))
    arr = np.asarray(powers, dtype=np.float64)
    g1 = float(np.mean(arr))
    rel_thresh = g1 * (10.0 ** (-1.0))
    gated = arr[arr >= rel_thresh]
    mean_p = float(np.mean(gated)) if len(gated) > 0 else g1
    return float(-0.691 + 10.0 * math.log10(max(mean_p, 1e-12)))


def normalize_to_lufs(audio: np.ndarray, sr: int, target_lufs: float = -16.0) -> np.ndarray:
    cur = measure_lufs(audio, sr)
    gain_db = float(np.clip(target_lufs - cur, -24.0, 24.0))
    gain = 10.0 ** (gain_db / 20.0)
    out = audio.astype(np.float32) * gain
    peak = float(np.max(np.abs(out))) if len(out) > 0 else 0.0
    if peak > 0.96:
        out = out * (0.96 / peak)
    return out


def save_wav_16(path: Path, audio: np.ndarray, sr: int) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    mono = audio.mean(axis=1) if audio.ndim == 2 else audio
    clipped = np.clip(mono, -1.0, 1.0)
    pcm = (clipped * 32767.0).astype(np.int16)
    with wave.open(str(path), "wb") as wf:
        wf.setnchannels(1)
        wf.setsampwidth(2)
        wf.setframerate(int(sr))
        wf.writeframes(pcm.tobytes())


def cache_reference_slice(audio: np.ndarray, sr: int, target_lufs: float = -16.0) -> tuple[str, Path]:
    norm = normalize_to_lufs(audio, sr, target_lufs=target_lufs)
    mono = norm.mean(axis=1) if norm.ndim == 2 else norm
    digest = hashlib.sha256(np.clip(mono, -1.0, 1.0).astype(np.float32).tobytes()).hexdigest()[:24]
    out_path = ref_cache_dir() / f"{digest}.wav"
    save_wav_16(out_path, mono, sr)
    return digest, out_path
