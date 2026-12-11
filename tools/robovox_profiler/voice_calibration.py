"""User-voice acoustic analysis and profile calibration for ROBOVOX-64."""

from __future__ import annotations

import copy
import json
import math
import tempfile
from pathlib import Path
from typing import Any

import numpy as np

from .audio_io import load_audio_any, measure_lufs, save_wav_16
from .forensic_disentangle import (
    NOTE_NAMES,
    _yin_f0_track_frames,
    compute_16band_envelope_db,
)
from .inverse_fit import find_robovox_cli, render_via_cli


def _midi_to_note_name(midi: float) -> str:
    m = int(round(midi))
    octave = (m // 12) - 1
    return f"{NOTE_NAMES[m % 12]}{octave}"


def _prepare_calibration_probe(voice_wav_path: Path, target_sr: int = 48000, max_sec: float = 3.0) -> np.ndarray:
    mono, _, sr = load_audio_any(voice_wav_path, target_sr=target_sr)
    max_samples = int(round(max_sec * sr))
    if len(mono) > max_samples:
        mono = mono[:max_samples]
    elif 0 < len(mono) < sr:
        reps = int(math.ceil(sr / float(len(mono))))
        mono = np.tile(mono, reps)[:sr]
    rms = float(np.sqrt(np.mean(mono.astype(np.float64) ** 2) + 1e-12))
    if rms > 1e-6:
        mono = mono * (0.18 / rms)
    peak = float(np.max(np.abs(mono))) if len(mono) > 0 else 0.0
    if peak > 0.85:
        mono = mono * (0.85 / peak)
    return mono.astype(np.float32)


def analyze_user_voice(voice_wav_path: Path | str, target_sr: int = 48000) -> dict[str, Any]:
    """Analyze user's dry voice recording and compute bounded formant/consonant calibration offsets."""
    wav_path = Path(voice_wav_path)
    mono, _, sr = load_audio_any(wav_path, target_sr=target_sr)
    duration_sec = len(mono) / float(sr) if sr > 0 else 0.0

    rms = float(np.sqrt(np.mean(mono.astype(np.float64) ** 2) + 1e-12)) if len(mono) > 0 else 1e-9
    signal_rms_db = round(20.0 * math.log10(max(rms, 1e-9)), 2)
    quality_ok = bool(signal_rms_db > -42.0 and duration_sec >= 0.8)

    # F0 estimation via YIN with confidence-weighted median
    _, f0s, confs = _yin_f0_track_frames(mono, sr) if len(mono) >= 1024 else (np.array([]), np.array([]), np.array([]))
    if len(f0s) > 0:
        order = np.argsort(f0s)
        f0_sorted = f0s[order]
        w_sorted = np.maximum(confs[order], 1e-3)
        cdf = np.cumsum(w_sorted) / np.sum(w_sorted)
        idx = int(np.searchsorted(cdf, 0.5))
        user_f0_hz = float(f0_sorted[min(idx, len(f0_sorted) - 1)])
    else:
        user_f0_hz = 165.0

    user_f0_hz = round(float(np.clip(user_f0_hz, 60.0, 620.0)), 2)
    user_midi = round(69.0 + 12.0 * math.log2(max(user_f0_hz, 1e-3) / 440.0), 2)
    user_note = _midi_to_note_name(user_midi)

    # Spectral centroid & high-frequency sibilant ratio
    if len(mono) >= 512:
        n_fft = 4096 if len(mono) >= 4096 else 1024
        hop = n_fft // 4
        win = np.hanning(n_fft).astype(np.float64)
        freqs = np.fft.rfftfreq(n_fft, d=1.0 / sr)
        mag_acc = np.zeros_like(freqs)
        frames = 0
        for s in range(0, max(1, len(mono) - n_fft + 1), hop):
            seg = mono[s : s + n_fft].astype(np.float64)
            if len(seg) < n_fft:
                seg = np.pad(seg, (0, n_fft - len(seg)))
            mag_acc += np.abs(np.fft.rfft(seg * win))
            frames += 1
        mag_mean = mag_acc / max(1, frames)
        mag_sum = float(np.sum(mag_mean)) + 1e-12
        user_centroid_hz = float(np.sum(freqs * mag_mean) / mag_sum)
        user_hf_ratio = float(np.sum(mag_mean[freqs >= 2800.0]) / mag_sum)
    else:
        user_centroid_hz = 1450.0
        user_hf_ratio = 0.18

    user_centroid_hz = round(user_centroid_hz, 1)
    user_hf_ratio = round(float(np.clip(user_hf_ratio, 0.0, 1.0)), 4)
    user_band_env_16_db = compute_16band_envelope_db(mono, sr)

    # Bounded formant/consonant offsets relative to neutral vocal reference (centroid ~1450 Hz, hf ~0.18)
    raw_formant = 12.0 * math.log2(1450.0 / float(np.clip(user_centroid_hz, 450.0, 4200.0))) * 0.55
    recommended_formant_offset_st = round(float(np.clip(raw_formant, -3.0, 3.0)), 2)

    raw_cons = (0.18 - user_hf_ratio) * 0.75
    recommended_consonant_offset = round(float(np.clip(raw_cons, -0.12, 0.15)), 3)

    return {
        "user_f0_hz": user_f0_hz,
        "user_midi": user_midi,
        "user_note": user_note,
        "user_centroid_hz": user_centroid_hz,
        "user_hf_ratio": user_hf_ratio,
        "user_band_env_16_db": user_band_env_16_db,
        "recommended_formant_offset_st": recommended_formant_offset_st,
        "recommended_consonant_offset": recommended_consonant_offset,
        "signal_rms_db": signal_rms_db,
        "duration_sec": round(duration_sec, 3),
        "quality_ok": quality_ok,
    }


def adapt_profile_to_user_voice(
    profile: dict[str, Any],
    user_voice_path: Path | str,
    output_path: Path | str | None = None,
) -> tuple[dict[str, Any], dict[str, Any]]:
    """Adapt a .rvxprofile.json dict to a specific user's voice and optionally write to output_path."""
    voice_path = Path(user_voice_path)
    cal = analyze_user_voice(voice_path, target_sr=48000)
    adapted = copy.deepcopy(profile)

    cli_bin = find_robovox_cli()
    probe_mono = _prepare_calibration_probe(voice_path, target_sr=48000, max_sec=3.0) if cli_bin else None

    hint_msg = (
        f"Voice-calibrated: F0={cal['user_f0_hz']:.1f}Hz ({cal['user_note']}), "
        f"formant {cal['recommended_formant_offset_st']:+.2f}st, "
        f"consonant {cal['recommended_consonant_offset']:+.3f}"
    )

    with tempfile.TemporaryDirectory(prefix="robovox_voice_cal_") as td:
        td_path = Path(td)
        probe_wav = td_path / "user_probe.wav"
        if cli_bin is not None and probe_mono is not None and len(probe_mono) > 0:
            save_wav_16(probe_wav, probe_mono, 48000)

        for idx, variant in enumerate(adapted.get("variants", [])):
            params = variant.setdefault("params", {})
            cur_formant = float(params.get("formant", 0.0))
            cur_cons = float(params.get("consonant", 0.25))
            params["formant"] = round(
                float(np.clip(cur_formant + cal["recommended_formant_offset_st"], -5.0, 5.0)),
                2,
            )
            params["consonant"] = round(
                float(np.clip(cur_cons + cal["recommended_consonant_offset"], 0.10, 0.65)),
                3,
            )

            target_band_16 = variant.get("target_band_env_16_db")
            if (
                cli_bin is not None
                and probe_wav.is_file()
                and isinstance(target_band_16, list)
                and len(target_band_16) == 16
            ):
                try:
                    out_wav = td_path / f"cal_v{idx}.wav"
                    est_mono = render_via_cli(
                        cli_bin,
                        probe_wav,
                        out_wav,
                        str(variant.get("engine_id", "Auto")),
                        str(variant.get("scale_id", "AutoLegacy")),
                        int(variant.get("root_pc", 0)),
                        params,
                        auto_chord_mode=str(variant.get("auto_chord_mode", "Off")),
                        retune_ms=float(variant.get("retune_speed_ms", -1.0)),
                        formant_preserve=bool(variant.get("formant_preserve", False)),
                    )
                    est_bands = compute_16band_envelope_db(est_mono, 48000)
                    raw_diff = np.array(target_band_16, dtype=np.float64) - np.array(est_bands, dtype=np.float64)
                    raw_diff -= np.mean(raw_diff)
                    smoothed = np.convolve(np.pad(raw_diff, 1, mode="edge"), [0.25, 0.5, 0.25], mode="valid")
                    variant["residual_eq_16_db"] = [round(float(np.clip(x, -4.5, 4.5)), 2) for x in smoothed]

                    est_lufs = measure_lufs(est_mono, 48000)
                    variant["loudness_trim_db"] = round(float(np.clip(-16.0 - est_lufs, -10.0, 10.0)), 2)
                except Exception:
                    pass

            rationale = variant.setdefault("rationale", {})
            ear_hints = rationale.setdefault("ear_hints", [])
            if isinstance(ear_hints, list):
                ear_hints.append(hint_msg)

    adapted["voice_calibration"] = {
        "user_f0_hz": cal["user_f0_hz"],
        "user_midi": cal["user_midi"],
        "user_note": cal["user_note"],
        "formant_offset_st": cal["recommended_formant_offset_st"],
        "consonant_offset": cal["recommended_consonant_offset"],
        "quality_ok": cal["quality_ok"],
    }

    if output_path is not None:
        out_p = Path(output_path)
        out_p.parent.mkdir(parents=True, exist_ok=True)
        out_p.write_text(json.dumps(adapted, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")

    return adapted, cal
