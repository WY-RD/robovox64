#!/usr/bin/env python3
"""Generate clean -18 dBFS RMS normalized 48 kHz 16-bit mono dry vocal audition phrases."""

from __future__ import annotations

import shutil
import subprocess
import tempfile
import wave
from pathlib import Path
from typing import Sequence

import numpy as np

SAMPLE_RATE = 48000
TARGET_RMS_DBFS = -18.0
MIN_DURATION_S = 3.2
MAX_DURATION_S = 4.0
FADE_MS = 15.0


def _read_wav_mono_f64(path: Path) -> tuple[np.ndarray, int]:
    with wave.open(str(path), "rb") as wf:
        sr = wf.getframerate()
        n_channels = wf.getnchannels()
        sampwidth = wf.getsampwidth()
        n_frames = wf.getnframes()
        raw = wf.readframes(n_frames)

    if sampwidth == 2:
        data = np.frombuffer(raw, dtype=np.int16).astype(np.float64) / 32768.0
    elif sampwidth == 4:
        data = np.frombuffer(raw, dtype=np.int32).astype(np.float64) / 2147483648.0
    else:
        raise ValueError(f"Unsupported sample width {sampwidth} in {path}")

    if n_channels > 1:
        data = data.reshape(-1, n_channels).mean(axis=1)
    return data, sr


def _write_wav_16bit_mono(path: Path, samples: np.ndarray, sr: int = SAMPLE_RATE) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    clipped = np.clip(samples, -1.0, 1.0)
    pcm = np.round(clipped * 32767.0).astype(np.int16)
    with wave.open(str(path), "wb") as wf:
        wf.setnchannels(1)
        wf.setsampwidth(2)
        wf.setframerate(sr)
        wf.writeframes(pcm.tobytes())


def _apply_fades(samples: np.ndarray, sr: int = SAMPLE_RATE, fade_ms: float = FADE_MS) -> np.ndarray:
    out = samples.copy()
    n_fade = min(int(round(sr * fade_ms / 1000.0)), len(out) // 4)
    if n_fade > 0:
        ramp = np.linspace(0.0, 1.0, n_fade, dtype=np.float64)
        out[:n_fade] *= ramp
        out[-n_fade:] *= ramp[::-1]
    return out


def _trim_silence(samples: np.ndarray, threshold_db: float = -48.0, pad_samples: int = 2400) -> np.ndarray:
    thresh = 10.0 ** (threshold_db / 20.0)
    idx = np.where(np.abs(samples) > thresh)[0]
    if len(idx) == 0:
        return samples
    start = max(0, int(idx[0]) - pad_samples)
    end = min(len(samples), int(idx[-1]) + pad_samples)
    return samples[start:end]


def _fit_duration(samples: np.ndarray, sr: int = SAMPLE_RATE) -> np.ndarray:
    min_len = int(round(MIN_DURATION_S * sr))
    max_len = int(round(MAX_DURATION_S * sr))
    if len(samples) > max_len:
        return samples[:max_len]
    if len(samples) < min_len:
        pad_total = min_len - len(samples)
        pad_left = min(int(0.08 * sr), pad_total // 4)
        pad_right = pad_total - pad_left
        return np.pad(samples, (pad_left, pad_right), mode="constant")
    return samples


def _normalize_rms(samples: np.ndarray, target_dbfs: float = TARGET_RMS_DBFS) -> np.ndarray:
    target_amp = 10.0 ** (target_dbfs / 20.0)
    scaled = samples.copy()
    for _ in range(4):
        rms = float(np.sqrt(np.mean(scaled * scaled) + 1e-12))
        scaled = scaled * (target_amp / rms)
        peak = float(np.max(np.abs(scaled)))
        if peak <= 0.95:
            break
        # Soft-limit peaks above 0.85 while preserving RMS target on next pass
        knee = 0.85
        over = np.abs(scaled) > knee
        scaled[over] = np.sign(scaled[over]) * (knee + 0.10 * np.tanh((np.abs(scaled[over]) - knee) / 0.10))
    return np.clip(scaled, -0.98, 0.98)


def _resample_linear(samples: np.ndarray, src_sr: int, dst_sr: int) -> np.ndarray:
    if src_sr == dst_sr:
        return samples
    ratio = dst_sr / src_sr
    n_out = int(round(len(samples) * ratio))
    x_old = np.linspace(0.0, 1.0, len(samples), endpoint=False)
    x_new = np.linspace(0.0, 1.0, n_out, endpoint=False)
    return np.interp(x_new, x_old, samples)


def _synthesize_with_say(text: str, voice: str | None, rate: int) -> np.ndarray | None:
    if shutil.which("say") is None or shutil.which("afconvert") is None:
        return None
    with tempfile.TemporaryDirectory() as tmpdir:
        tmp = Path(tmpdir)
        aiff_path = tmp / "speech.aiff"
        wav_path = tmp / "speech.wav"
        cmd = ["say"]
        if voice:
            cmd.extend(["-v", voice])
        cmd.extend(["-r", str(rate), "-o", str(aiff_path), text])
        try:
            subprocess.run(cmd, check=True, capture_output=True)
        except subprocess.CalledProcessError:
            if voice is None:
                return None
            # Fallback to default system voice
            cmd_fallback = ["say", "-r", str(rate), "-o", str(aiff_path), text]
            try:
                subprocess.run(cmd_fallback, check=True, capture_output=True)
            except subprocess.CalledProcessError:
                return None

        try:
            subprocess.run(
                [
                    "afconvert",
                    "-f",
                    "WAVE",
                    "-d",
                    f"LEI16@{SAMPLE_RATE}",
                    "-c",
                    "1",
                    str(aiff_path),
                    str(wav_path),
                ],
                check=True,
                capture_output=True,
            )
        except subprocess.CalledProcessError:
            return None

        audio, sr = _read_wav_mono_f64(wav_path)
        if sr != SAMPLE_RATE:
            audio = _resample_linear(audio, sr, SAMPLE_RATE)
        return audio


def _biquad_bandpass(samples: np.ndarray, freq_hz: float, q: float, sr: int = SAMPLE_RATE) -> np.ndarray:
    w0 = 2.0 * np.pi * freq_hz / sr
    alpha = np.sin(w0) / (2.0 * q)
    b0 = alpha
    b1 = 0.0
    b2 = -alpha
    a0 = 1.0 + alpha
    a1 = -2.0 * np.cos(w0)
    a2 = 1.0 - alpha

    b0 /= a0
    b1 /= a0
    b2 /= a0
    a1 /= a0
    a2 /= a0

    y = np.empty_like(samples)
    x1 = x2 = y1 = y2 = 0.0
    for i in range(len(samples)):
        x0 = samples[i]
        out = b0 * x0 + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2
        y[i] = out
        x2, x1 = x1, x0
        y2, y1 = y1, out
    return y


def _generate_melodic_sing_phrase() -> np.ndarray:
    """Synthesize a clear diatonic sung vocal phrase: A3 -> C#4 -> E4 -> D4 -> B3 -> A3."""
    # Notes: (freq_hz, duration_s, vowel_formants_hz, consonant_type)
    # Consonant types: 'l', 'd', 'm', 't', 'n', 's'
    melody: Sequence[tuple[float, float, tuple[float, float, float], str]] = [
        (220.00, 0.55, (730.0, 1180.0, 2600.0), "l"),   # A3  "Laa"
        (277.18, 0.55, (680.0, 1300.0, 2550.0), "d"),   # C#4 "Daa"
        (329.63, 0.60, (310.0, 2200.0, 2950.0), "m"),   # E4  "Mee"
        (293.66, 0.55, (350.0, 920.0, 2400.0), "t"),    # D4  "Too"
        (246.94, 0.55, (530.0, 1840.0, 2650.0), "n"),   # B3  "Neh"
        (220.00, 0.80, (710.0, 1150.0, 2580.0), "s"),   # A3  "Saa"
    ]

    rng = np.random.default_rng(6401)
    chunks: list[np.ndarray] = []

    for f0, dur_s, (f1, f2, f3), cons in melody:
        n = int(round(dur_s * SAMPLE_RATE))
        t = np.arange(n, dtype=np.float64) / SAMPLE_RATE

        # Gentle vibrato after 110 ms onset
        vib_env = np.clip((t - 0.11) / 0.14, 0.0, 1.0)
        inst_f0 = f0 * (2.0 ** ((0.12 * vib_env * np.sin(2.0 * np.pi * 5.2 * t)) / 12.0))
        phase = np.cumsum(inst_f0 / SAMPLE_RATE) % 1.0

        # Rosenberg-style glottal pulse + harmonic richness
        pulse = np.where(
            phase < 0.42,
            0.5 * (1.0 - np.cos(np.pi * phase / 0.42)),
            np.where(phase < 0.58, np.cos(0.5 * np.pi * (phase - 0.42) / 0.16), 0.0),
        )
        # Differentiate glottal pulse for crisp vocal harmonics
        glottal = np.diff(pulse, prepend=pulse[0]) * 8.0 + 0.25 * (2.0 * phase - 1.0)
        breath = rng.normal(0.0, 0.035, n)
        source = glottal + breath

        # Parallel 3-formant vocal tract resonance
        v1 = _biquad_bandpass(source, f1, 8.5) * 1.15
        v2 = _biquad_bandpass(source, f2, 11.0) * 0.70
        v3 = _biquad_bandpass(source, f3, 14.0) * 0.35
        vowel = v1 + v2 + v3

        # Amplitude envelope with crisp attack and smooth release
        atk = min(int(0.025 * SAMPLE_RATE), n // 4)
        rel = min(int(0.045 * SAMPLE_RATE), n // 4)
        env = np.ones(n, dtype=np.float64)
        env[:atk] = np.linspace(0.0, 1.0, atk)
        env[-rel:] = np.linspace(1.0, 0.0, rel)
        voiced = vowel * env

        # Consonant onset articulation
        cons_sig = np.zeros(n, dtype=np.float64)
        if cons in ("t", "s"):
            c_len = int((0.085 if cons == "s" else 0.038) * SAMPLE_RATE)
            noise = rng.normal(0.0, 1.0, c_len)
            hp_freq = 4200.0 if cons == "s" else 3100.0
            burst = _biquad_bandpass(noise, hp_freq, 1.8)
            c_env = np.hanning(c_len)
            cons_sig[:c_len] = burst * c_env * (0.42 if cons == "s" else 0.55)
        elif cons == "d":
            c_len = int(0.030 * SAMPLE_RATE)
            burst = _biquad_bandpass(rng.normal(0.0, 1.0, c_len), 1800.0, 2.2)
            cons_sig[:c_len] = burst * np.hanning(c_len) * 0.40
        elif cons in ("m", "n", "l"):
            c_len = int(0.055 * SAMPLE_RATE)
            murmur = np.sin(2.0 * np.pi * f0 * t[:c_len]) * 0.35
            cons_sig[:c_len] = murmur * np.hanning(c_len)

        chunks.append(voiced + cons_sig)

    phrase = np.concatenate(chunks)
    return phrase


def main() -> None:
    repo_root = Path(__file__).resolve().parent.parent
    out_dir = repo_root / "presets" / "audition"
    out_dir.mkdir(parents=True, exist_ok=True)
    fixture_wav = repo_root / "tests" / "fixtures" / "voice.wav"

    # 1. 01_en_robot_phrase.wav
    en_audio = _synthesize_with_say(
        "Robovox sixty-four. Transforming human voice into classic robot speech.",
        voice="Daniel",
        rate=178,
    )
    if en_audio is None:
        if not fixture_wav.exists():
            raise FileNotFoundError(f"Fallback fixture not found: {fixture_wav}")
        en_audio, sr = _read_wav_mono_f64(fixture_wav)
        if sr != SAMPLE_RATE:
            en_audio = _resample_linear(en_audio, sr, SAMPLE_RATE)
    en_audio = _fit_duration(_trim_silence(en_audio))
    en_audio = _normalize_rms(_apply_fades(en_audio))
    _write_wav_16bit_mono(out_dir / "01_en_robot_phrase.wav", en_audio)

    # 2. 02_ja_vocal_phrase.wav
    ja_audio = _synthesize_with_say(
        "ロボボックス・シックスティフォー。人間の声をロボットボイスへ変換します。",
        voice="Kyoko",
        rate=198,
    )
    if ja_audio is None:
        ja_audio = _generate_melodic_sing_phrase()
    ja_audio = _fit_duration(_trim_silence(ja_audio))
    ja_audio = _normalize_rms(_apply_fades(ja_audio))
    _write_wav_16bit_mono(out_dir / "02_ja_vocal_phrase.wav", ja_audio)

    # 3. 03_melodic_sing_phrase.wav
    sing_audio = _generate_melodic_sing_phrase()
    sing_audio = _fit_duration(_trim_silence(sing_audio))
    sing_audio = _normalize_rms(_apply_fades(sing_audio))
    _write_wav_16bit_mono(out_dir / "03_melodic_sing_phrase.wav", sing_audio)

    for fname in (
        "01_en_robot_phrase.wav",
        "02_ja_vocal_phrase.wav",
        "03_melodic_sing_phrase.wav",
    ):
        p = out_dir / fname
        data, sr = _read_wav_mono_f64(p)
        rms_db = 20.0 * np.log10(float(np.sqrt(np.mean(data * data) + 1e-12)))
        dur = len(data) / sr
        size_kb = p.stat().st_size / 1024.0
        print(f"{fname}: {dur:.2f}s | {sr}Hz | {size_kb:.1f} KB | RMS {rms_db:.2f} dBFS")


if __name__ == "__main__":
    main()
