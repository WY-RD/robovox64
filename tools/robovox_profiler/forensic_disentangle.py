"""Stage P3: 7-axis forensic vocal anatomy, MDL/BIC 12-bit scale/chord inference, and 16-band target envelope."""

from __future__ import annotations

import math
from typing import Any

import numpy as np

NOTE_NAMES = ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"]

# Exact match to VintageVocoder::bandCenter(k) = 112 * (7600/112)^(k/15)
BAND_CENTERS_16 = np.array(
    [112.0 * ((7600.0 / 112.0) ** (k / 15.0)) for k in range(16)],
    dtype=np.float64,
)

SCALE_TEMPLATES = {
    "Major": np.array([1, 0, 1, 0, 1, 1, 0, 1, 0, 1, 0, 1], dtype=np.float64),
    "NaturalMinor": np.array([1, 0, 1, 1, 0, 1, 0, 1, 1, 0, 1, 0], dtype=np.float64),
    "HarmonicMinor": np.array([1, 0, 1, 1, 0, 1, 0, 1, 1, 0, 0, 1], dtype=np.float64),
    "MinorPentatonic": np.array([1, 0, 0, 1, 0, 1, 0, 1, 0, 0, 1, 0], dtype=np.float64),
}


def compute_16band_envelope_db(audio: np.ndarray, sr: int) -> list[float]:
    if len(audio) == 0:
        return [-60.0] * 16
    n_fft = 4096
    hop = 1024
    win = np.hanning(n_fft).astype(np.float64)
    freqs = np.fft.rfftfreq(n_fft, d=1.0 / sr)
    psd_acc = np.zeros_like(freqs)
    frames = 0
    for s in range(0, max(1, len(audio) - n_fft + 1), hop):
        seg = audio[s : s + n_fft]
        if len(seg) < n_fft:
            seg = np.pad(seg, (0, n_fft - len(seg)))
        mag = np.abs(np.fft.rfft(seg.astype(np.float64) * win))
        psd_acc += mag * mag
        frames += 1
    psd_mean = psd_acc / max(1, frames)

    out_db = []
    for k, fc in enumerate(BAND_CENTERS_16):
        lo = fc * (2.0 ** (-0.25)) if k > 0 else 75.0
        hi = fc * (2.0 ** 0.25) if k < 15 else 9500.0
        mask = (freqs >= lo) & (freqs <= hi)
        e = float(np.mean(psd_mean[mask])) if np.any(mask) else 1e-12
        db = 10.0 * math.log10(max(e / (n_fft * n_fft), 1e-12))
        out_db.append(round(float(np.clip(db, -85.0, 6.0)), 2))
    return out_db


def _yin_f0_track_frames(audio: np.ndarray, sr: int) -> tuple[np.ndarray, np.ndarray, np.ndarray]:
    frame_len = max(1024, int(0.040 * sr))
    hop = max(256, int(0.015 * sr))
    min_lag = max(2, int(sr / 620.0))
    max_lag = min(frame_len // 2 - 2, int(sr / 65.0))
    starts = []
    f0s = []
    confs = []
    for s in range(0, max(1, len(audio) - frame_len + 1), hop):
        seg = audio[s : s + frame_len].astype(np.float64)
        rms = float(np.sqrt(np.mean(seg * seg) + 1e-12))
        if rms < 0.015:
            continue
        w = frame_len // 2
        x0 = seg[:w]
        d = np.zeros(max_lag + 1, dtype=np.float64)
        for tau in range(min_lag, max_lag + 1):
            diff = x0 - seg[tau : tau + w]
            d[tau] = float(np.dot(diff, diff))
        cmndf = np.ones(max_lag + 1, dtype=np.float64)
        running = 0.0
        for tau in range(min_lag, max_lag + 1):
            running += d[tau]
            cmndf[tau] = d[tau] * (tau - min_lag + 1) / max(running, 1e-12)
        region = cmndf[min_lag : max_lag + 1]
        best_rel = int(np.argmin(region))
        best_val = float(region[best_rel])
        if best_val < 0.28:
            tau = min_lag + best_rel
            starts.append(s)
            f0s.append(sr / float(tau))
            confs.append(1.0 - best_val)
    return (
        np.asarray(starts, dtype=np.int64),
        np.asarray(f0s, dtype=np.float64),
        np.asarray(confs, dtype=np.float64),
    )


def _yin_f0_track(audio: np.ndarray, sr: int) -> tuple[np.ndarray, np.ndarray]:
    _, f0s, confs = _yin_f0_track_frames(audio, sr)
    return f0s, confs


def _compute_polyphony_ratio(
    audio: np.ndarray,
    sr: int,
    frame_starts: np.ndarray,
    f0s: np.ndarray,
) -> float:
    """Measure energy ratio of spectral peaks that are NOT integer harmonics (k * f0(t) +-3.5%) across voiced frames."""
    if len(f0s) == 0 or len(audio) < 512:
        return 0.0

    n_fft = 4096 if len(audio) >= 4096 else 2048
    win = np.hanning(n_fft).astype(np.float64)
    freqs = np.fft.rfftfreq(n_fft, d=1.0 / sr)
    df = float(sr) / float(n_fft)
    band_idx = np.where((freqs >= 120.0) & (freqs <= 3200.0))[0]
    if len(band_idx) < 3:
        return 0.0

    non_harm_e = 0.0
    total_peak_e = 0.0
    for s, f0 in zip(frame_starts, f0s):
        if f0 <= 0.0:
            continue
        seg = audio[int(s) : int(s) + n_fft].astype(np.float64)
        if len(seg) < n_fft:
            seg = np.pad(seg, (0, n_fft - len(seg)))
        mag = np.abs(np.fft.rfft(seg * win))
        sub = mag[band_idx]
        max_sub = float(np.max(sub))
        if max_sub < 1e-9:
            continue
        thresh = 0.08 * max_sub

        for k in range(1, len(sub) - 1):
            beta = float(sub[k])
            if beta > thresh and beta >= sub[k - 1] and beta >= sub[k + 1]:
                alpha = float(sub[k - 1])
                gamma = float(sub[k + 1])
                denom = alpha - 2.0 * beta + gamma
                delta = 0.5 * (alpha - gamma) / denom if abs(denom) > 1e-12 else 0.0
                delta = float(np.clip(delta, -0.5, 0.5))
                f_peak = float(freqs[band_idx[k]]) + delta * df

                e = beta * beta
                total_peak_e += e
                k_near = max(1, int(round(f_peak / float(f0))))
                harm_f = k_near * float(f0)
                if abs(f_peak - harm_f) > 0.035 * harm_f:
                    non_harm_e += e

    return float(np.clip(non_harm_e / max(total_peak_e, 1e-12), 0.0, 1.0))


def _fallback_chord_f0s(audio: np.ndarray, sr: int) -> tuple[np.ndarray, np.ndarray]:
    """Estimate coarse root F0 per active frame when YIN rejects dense polyphonic chords."""
    n_fft = 4096 if len(audio) >= 4096 else 2048
    hop = max(512, n_fft // 4)
    win = np.hanning(n_fft).astype(np.float64)
    freqs = np.fft.rfftfreq(n_fft, d=1.0 / sr)
    band = (freqs >= 85.0) & (freqs <= 520.0)
    starts = []
    f0s = []
    for s in range(0, max(1, len(audio) - n_fft + 1), hop):
        seg = audio[s : s + n_fft].astype(np.float64)
        if len(seg) < n_fft:
            seg = np.pad(seg, (0, n_fft - len(seg)))
        if float(np.sqrt(np.mean(seg * seg) + 1e-12)) < 0.015:
            continue
        mag = np.abs(np.fft.rfft(seg * win))
        sub = mag[band]
        sub_f = freqs[band]
        if len(sub) and float(np.max(sub)) > 1e-9:
            # Pick lowest strong peak (>35% of max in 85-520 Hz) as root F0
            strong = np.where(sub >= 0.35 * float(np.max(sub)))[0]
            idx = int(strong[0]) if len(strong) else int(np.argmax(sub))
            starts.append(s)
            f0s.append(float(sub_f[idx]))
    return np.asarray(starts, dtype=np.int64), np.asarray(f0s, dtype=np.float64)


def _infer_scale_and_chord(
    f0s: np.ndarray,
    audio: np.ndarray,
    sr: int,
    frame_starts: np.ndarray | None = None,
) -> dict[str, Any]:
    if len(f0s) < 3:
        fb_starts, fb_f0s = _fallback_chord_f0s(audio, sr)
        poly_ratio = _compute_polyphony_ratio(audio, sr, fb_starts, fb_f0s) if len(fb_f0s) > 0 else 0.0
        auto_chord = "Lush7th" if poly_ratio > 0.48 else ("DiatonicTriad" if poly_ratio > 0.22 else "Off")
        med_f0 = float(np.median(fb_f0s)) if len(fb_f0s) > 0 else 146.83
        med_midi = float(69.0 + 12.0 * np.log2(med_f0 / 440.0))
        return {
            "median_f0_hz": round(med_f0, 2),
            "target_median_midi": round(med_midi, 2),
            "midi_std": 0.0,
            "root_pc": int(round(med_midi)) % 12,
            "scale_id": "Chromatic",
            "scale_mask_12": 4095,
            "retune_speed_ms": 15.0,
            "polyphony_ratio": round(poly_ratio, 3),
            "auto_chord_mode": auto_chord,
        }

    midi_vals = 69.0 + 12.0 * np.log2(f0s / 440.0)
    med_f0 = float(np.median(f0s))
    med_midi = float(np.median(midi_vals))
    midi_std = float(np.std(midi_vals))

    # Retune step slope: rapid transitions -> 0ms hard-tune; smooth vibrato -> 22ms
    diffs = np.abs(np.diff(midi_vals))
    step_jumps = float(np.mean(diffs > 0.75)) if len(diffs) > 0 else 0.0
    in_tune_frac = float(np.mean(np.abs(midi_vals - np.round(midi_vals)) < 0.22))
    retune_ms = 0.0 if (in_tune_frac > 0.78 and step_jumps > 0.06) else (22.0 if midi_std > 2.5 else 8.0)

    if frame_starts is None or len(frame_starts) != len(f0s):
        hop = max(256, int(0.015 * sr))
        frame_starts = np.arange(len(f0s), dtype=np.int64) * hop

    poly_ratio = _compute_polyphony_ratio(audio, sr, frame_starts, f0s)

    if poly_ratio > 0.48:
        auto_chord = "Lush7th"
    elif poly_ratio > 0.22:
        auto_chord = "DiatonicTriad"
    else:
        auto_chord = "Off"

    if midi_std < 0.85:
        root_pc = int(round(med_midi)) % 12
        return {
            "median_f0_hz": round(med_f0, 2),
            "target_median_midi": round(med_midi, 2),
            "midi_std": round(midi_std, 3),
            "root_pc": root_pc,
            "scale_id": "FixedMonotone",
            "scale_mask_12": 1,
            "retune_speed_ms": 0.0,
            "polyphony_ratio": round(poly_ratio, 3),
            "auto_chord_mode": auto_chord,
        }

    pc_hist = np.zeros(12, dtype=np.float64)
    for m in midi_vals:
        pc_hist[int(round(m)) % 12] += 1.0
    norm_hist = pc_hist / max(float(np.sum(pc_hist)), 1e-9)

    best_score = -1.0
    best_root = 0
    best_scale = "Major"
    best_mask = 0x0AB5
    for root in range(12):
        for s_name, tpl in SCALE_TEMPLATES.items():
            rolled = np.roll(tpl, root)
            in_scale = float(np.dot(norm_hist, rolled))
            # MDL/BIC parsimony penalty for smaller note sets
            k_notes = int(np.sum(tpl))
            penalty = 0.035 if k_notes <= 5 else 0.0
            tonic_bonus = 0.04 * (norm_hist[root] + norm_hist[(root + 7) % 12])
            score = in_scale + tonic_bonus - penalty
            if score > best_score:
                best_score = score
                best_root = root
                best_scale = s_name
                best_mask = sum((1 << i) for i in range(12) if tpl[i] > 0.5)

    return {
        "median_f0_hz": round(med_f0, 2),
        "target_median_midi": round(med_midi, 2),
        "midi_std": round(midi_std, 3),
        "root_pc": best_root,
        "scale_id": best_scale,
        "scale_mask_12": int(best_mask),
        "retune_speed_ms": round(retune_ms, 1),
        "polyphony_ratio": round(poly_ratio, 3),
        "auto_chord_mode": auto_chord,
    }


def _derive_archetype_and_hints(
    pitch_info: dict[str, Any],
    centroid_hz: float,
    hf_ratio: float,
    low_ratio: float,
    hi_comb_db: float,
    sh_rate_hz: float,
) -> tuple[str, list[str]]:
    midi_std = float(pitch_info["midi_std"])
    poly_ratio = float(pitch_info["polyphony_ratio"])
    auto_chord = str(pitch_info["auto_chord_mode"])
    retune_ms = float(pitch_info["retune_speed_ms"])

    if midi_std < 0.85:
        archetype = "CHIP/DROID"
    elif poly_ratio > 0.22:
        archetype = "CHORD-VOC"
    elif retune_ms <= 1.0 and midi_std > 1.2:
        archetype = "HARD-TUNE"
    elif centroid_hz < 1420.0 and low_ratio > 0.28:
        archetype = "TALKBOX"
    else:
        archetype = "VOCODER"

    hints: list[str] = []
    if auto_chord != "Off":
        hints.append(f"Polyphonic chord energy ({poly_ratio:.0%}) detected — Auto-Chord set to {auto_chord}.")
    else:
        hints.append("Monophonic carrier detected — Auto-Chord kept Off to avoid unwanted harmonies.")

    if archetype == "CHIP/DROID":
        hints.append("Fixed monotone pitch — SpeechLsi / MetallicDroid carrier locks robotic timbre.")
    elif archetype == "HARD-TUNE":
        hints.append("Stepped pitch transitions — 0ms Hard-Tune with Formant Preserve recommended.")
    elif archetype == "TALKBOX":
        hints.append("Strong 130-450 Hz talkbox body — keep Chorus subtle to preserve low-mid punch.")
    elif archetype == "VOCODER":
        hints.append(f"Rich harmonic comb ({hi_comb_db:.1f} dB) — classic multi-band vocoder carrier fit.")

    if hf_ratio > 0.24:
        hints.append("High consonant/sibilant energy (>3 kHz) — boost Consonant mix for articulation.")
    if sh_rate_hz > 25.0:
        hints.append(f"Articulation modulation peak near {sh_rate_hz:.0f} Hz — DataRate aligned.")

    return archetype, hints


def analyze_7axis_anatomy(isolated_mono: np.ndarray, sr: int) -> dict[str, Any]:
    """Perform 7-axis forensic acoustic deconstruction of an isolated vocal slice."""
    n_fft = 2048
    hop = 512
    win = np.hanning(n_fft).astype(np.float64)
    freqs = np.fft.rfftfreq(n_fft, d=1.0 / sr)
    mag_acc = np.zeros_like(freqs)
    frames = 0
    env_seq = []
    for s in range(0, max(1, len(isolated_mono) - n_fft + 1), hop):
        seg = isolated_mono[s : s + n_fft]
        if len(seg) < n_fft:
            seg = np.pad(seg, (0, n_fft - len(seg)))
        mag = np.abs(np.fft.rfft(seg.astype(np.float64) * win))
        mag_acc += mag
        env_seq.append(float(np.sqrt(np.mean(seg * seg) + 1e-12)))
        frames += 1

    mag_mean = mag_acc / max(1, frames)
    mag_sum = float(np.sum(mag_mean)) + 1e-9
    centroid_hz = float(np.sum(freqs * mag_mean) / mag_sum)
    hf_ratio = float(np.sum(mag_mean[freqs >= 3000.0]) / mag_sum)
    low_ratio = float(np.sum(mag_mean[(freqs >= 100.0) & (freqs <= 450.0)]) / mag_sum)

    # Harmonic comb depth (1.0 - 4.5 kHz peak-to-valley)
    comb_band = (freqs >= 1000.0) & (freqs <= 4500.0)
    comb_spec = mag_mean[comb_band]
    hi_comb_db = (
        20.0 * math.log10(float(np.percentile(comb_spec, 95) + 1e-9) / float(np.percentile(comb_spec, 15) + 1e-9))
        if len(comb_spec)
        else 6.0
    )

    # Envelope S&H / stutter modulation rate
    env_arr = np.asarray(env_seq, dtype=np.float64)
    sh_rate_hz = 40.0
    if len(env_arr) > 16:
        e_ac = np.abs(np.fft.rfft(env_arr - np.mean(env_arr)))
        e_freqs = np.fft.rfftfreq(len(env_arr), d=hop / float(sr))
        valid = (e_freqs >= 8.0) & (e_freqs <= 90.0)
        if np.any(valid):
            idx = int(np.argmax(e_ac[valid]))
            sh_rate_hz = float(e_freqs[valid][idx])

    frame_starts, f0s, _ = _yin_f0_track_frames(isolated_mono, sr)
    pitch_info = _infer_scale_and_chord(f0s, isolated_mono, sr, frame_starts=frame_starts)
    band_env_16 = compute_16band_envelope_db(isolated_mono, sr)

    gap_flags = []
    if pitch_info["polyphony_ratio"] > 0.22:
        gap_flags.append("AUTO_CHORD_VOICING")
    if pitch_info["retune_speed_ms"] <= 1.0 and pitch_info["midi_std"] > 1.2:
        gap_flags.append("HARD_TUNE_0MS_FORMANT")
    if hi_comb_db < 10.0 and hf_ratio > 0.24:
        gap_flags.append("DIRECT_VOCAL_TRANSIENT")

    # Engine ranking grounded in 7-axis measurements
    if pitch_info["midi_std"] < 0.85:
        ranked = ["SpeechLsi", "Osc3x", "MetallicDroid", "DigitechTalker"]
    elif hi_comb_db > 16.0 and centroid_hz > 1800.0:
        ranked = ["DigitechTalker", "Dx100Fm", "Osc3x", "DualHybrid"]
    elif centroid_hz < 1380.0 and low_ratio > 0.28:
        ranked = ["MoogTalk", "Osc3x", "KorgFormant", "Dx100Fm"]
    elif pitch_info["retune_speed_ms"] <= 1.0 or hi_comb_db < 11.0:
        ranked = ["EuroVocalistDirect", "Osc3x", "DualHybrid", "SamplingGlitch"]
    else:
        ranked = ["Osc3x", "MoogTalk", "EuroVocalistDirect", "KorgFormant"]

    archetype, ear_hints = _derive_archetype_and_hints(
        pitch_info, centroid_hz, hf_ratio, low_ratio, hi_comb_db, sh_rate_hz
    )

    return {
        "centroid_hz": round(centroid_hz, 1),
        "hf_ratio": round(hf_ratio, 4),
        "low_ratio": round(low_ratio, 4),
        "hi_comb_depth_db": round(hi_comb_db, 2),
        "sh_step_rate_hz": round(sh_rate_hz, 1),
        "target_band_env_16_db": band_env_16,
        "ranked_engines": ranked,
        "gap_flags": gap_flags,
        "archetype": archetype,
        "ear_hints": ear_hints,
        **pitch_info,
    }
