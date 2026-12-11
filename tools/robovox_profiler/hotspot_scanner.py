"""Stage P1: Full-song waveform preview and 2-axis (S_robo x S_speech) hotspot scanner."""

from __future__ import annotations

import math
from typing import Any

import numpy as np

ARCHETYPES = ("VOCODER", "CHORD-VOC", "TALKBOX", "HARD-TUNE", "CHIP/DROID")


def _compute_waveform_peaks(mono: np.ndarray, n_bins: int) -> list[float]:
    if len(mono) == 0 or n_bins <= 0:
        return [0.0] * max(0, n_bins)
    edges = np.linspace(0, len(mono), n_bins + 1, dtype=int)
    peaks = []
    for k in range(n_bins):
        seg = mono[edges[k] : edges[k + 1]]
        peaks.append(float(np.max(np.abs(seg))) if len(seg) > 0 else 0.0)
    max_pk = max(max(peaks), 1e-6)
    return [round(p / max_pk, 4) for p in peaks]


def _frame_robot_and_speech_scores(mono: np.ndarray, sr: int) -> tuple[np.ndarray, np.ndarray, np.ndarray]:
    frame_len = max(1024, int(0.050 * sr))
    hop = max(512, int(0.025 * sr))
    n_frames = max(1, (max(0, len(mono) - frame_len)) // hop + 1)

    win = np.hanning(frame_len).astype(np.float32)
    freqs = np.fft.rfftfreq(frame_len, d=1.0 / sr)
    s_robo = np.zeros(n_frames, dtype=np.float32)
    s_speech = np.zeros(n_frames, dtype=np.float32)
    times = np.zeros(n_frames, dtype=np.float32)

    vocal_band = (freqs >= 120.0) & (freqs <= 4500.0)
    syllable_band = (freqs >= 300.0) & (freqs <= 3200.0)
    prev_env = 0.0

    for idx in range(n_frames):
        start = idx * hop
        seg = mono[start : start + frame_len]
        if len(seg) < frame_len:
            seg = np.pad(seg, (0, frame_len - len(seg)))
        times[idx] = (start + 0.5 * frame_len) / float(sr)
        rms = float(np.sqrt(np.mean(seg * seg) + 1e-12))
        if rms < 0.015:
            prev_env = 0.0
            continue

        mag = np.abs(np.fft.rfft(seg * win))
        spec = mag[vocal_band] + 1e-9
        # Harmonic comb / spectral peakiness in vocal band
        geo = float(np.exp(np.mean(np.log(spec))))
        arith = float(np.mean(spec))
        flatness = geo / max(arith, 1e-9)
        comb_score = float(np.clip((0.55 - flatness) / 0.40, 0.0, 1.0))

        # Pitch stability via autocorrelation peak strength
        x = (seg - np.mean(seg)) * win
        ac = np.correlate(x, x, mode="full")[frame_len - 1 :]
        min_lag = max(1, int(sr / 520.0))
        max_lag = min(len(ac) - 1, int(sr / 65.0))
        ac_peak = float(np.max(ac[min_lag:max_lag]) / max(ac[0], 1e-9)) if max_lag > min_lag else 0.0
        s_robo[idx] = float(np.clip(0.55 * comb_score + 0.45 * np.clip((ac_peak - 0.20) / 0.55, 0.0, 1.0), 0.0, 1.0))

        # Speech modulation / syllabic activity in 300-3200 Hz
        syl_e = float(np.sqrt(np.mean(mag[syllable_band] ** 2) + 1e-12))
        mod_delta = abs(syl_e - prev_env) / max(syl_e + prev_env, 1e-6)
        prev_env = syl_e
        vocal_ratio = float(np.sum(mag[syllable_band]) / max(float(np.sum(mag)), 1e-9))
        s_speech[idx] = float(np.clip(0.65 * vocal_ratio * 2.1 + 0.35 * min(1.0, mod_delta * 2.5), 0.0, 1.0))

    return times, s_robo, s_speech


def _classify_hotspot_archetype(seg: np.ndarray, sr: int) -> str:
    """Classify a candidate vocal slice into one of the 5 ROBOVOX-64 archetypes."""
    if len(seg) < 512:
        return "VOCODER"

    n_fft = 2048
    hop = 512
    win = np.hanning(n_fft).astype(np.float64)
    freqs = np.fft.rfftfreq(n_fft, d=1.0 / sr)
    mag_acc = np.zeros_like(freqs)
    f0s: list[float] = []
    non_harm_e = 0.0
    tot_peak_e = 0.0
    frames = 0

    min_lag = max(2, int(sr / 520.0))
    max_lag = min(n_fft // 2 - 2, int(sr / 65.0))
    band_idx = np.where((freqs >= 150.0) & (freqs <= 2600.0))[0]

    for s in range(0, max(1, len(seg) - n_fft + 1), hop):
        chunk = seg[s : s + n_fft].astype(np.float64)
        if len(chunk) < n_fft:
            chunk = np.pad(chunk, (0, n_fft - len(chunk)))
        rms = float(np.sqrt(np.mean(chunk * chunk) + 1e-12))
        if rms < 0.015:
            continue
        mag = np.abs(np.fft.rfft(chunk * win))
        mag_acc += mag
        frames += 1

        # Quick autocorrelation F0 for archetype pitch variance & chord ratio
        xc = (chunk - np.mean(chunk)) * win
        ac = np.correlate(xc, xc, mode="full")[n_fft - 1 :]
        if max_lag > min_lag and ac[0] > 1e-9:
            rel = int(np.argmax(ac[min_lag:max_lag]))
            strength = float(ac[min_lag + rel] / ac[0])
            if strength > 0.32:
                f0 = sr / float(min_lag + rel)
                f0s.append(f0)
                # Local spectral peaks in 150-2600 Hz
                sub_mag = mag[band_idx]
                thresh = 0.12 * float(np.max(sub_mag) + 1e-9)
                for k in range(1, len(sub_mag) - 1):
                    if sub_mag[k] > thresh and sub_mag[k] >= sub_mag[k - 1] and sub_mag[k] >= sub_mag[k + 1]:
                        fp = float(freqs[band_idx[k]])
                        e = float(sub_mag[k] ** 2)
                        tot_peak_e += e
                        k_near = max(1, int(round(fp / f0)))
                        tol = max(0.035 * k_near * f0, 0.75 * (sr / float(n_fft)))
                        if abs(fp - k_near * f0) > tol:
                            non_harm_e += e

    if frames == 0:
        return "VOCODER"

    mag_mean = mag_acc / float(frames)
    mag_sum = float(np.sum(mag_mean)) + 1e-9
    centroid_hz = float(np.sum(freqs * mag_mean) / mag_sum)
    low_body_ratio = float(np.sum(mag_mean[(freqs >= 130.0) & (freqs <= 950.0)]) / mag_sum)
    hf_ratio = float(np.sum(mag_mean[freqs >= 3000.0]) / mag_sum)

    comb_spec = mag_mean[(freqs >= 1000.0) & (freqs <= 4500.0)]
    comb_db = (
        20.0 * math.log10(float(np.percentile(comb_spec, 95) + 1e-9) / float(np.percentile(comb_spec, 15) + 1e-9))
        if len(comb_spec)
        else 10.0
    )

    poly_ratio = non_harm_e / max(tot_peak_e, 1e-12)
    midi_vals = 69.0 + 12.0 * np.log2(np.asarray(f0s, dtype=np.float64) / 440.0) if len(f0s) >= 3 else np.array([])
    midi_std = float(np.std(midi_vals)) if len(midi_vals) >= 3 else 0.0
    diffs = np.abs(np.diff(midi_vals)) if len(midi_vals) >= 3 else np.array([])
    step_jumps = float(np.mean(diffs > 0.75)) if len(diffs) > 0 else 0.0
    in_tune_frac = float(np.mean(np.abs(midi_vals - np.round(midi_vals)) < 0.22)) if len(midi_vals) >= 3 else 0.0

    if len(midi_vals) >= 3 and midi_std < 0.85:
        return "CHIP/DROID"
    if poly_ratio > 0.28:
        return "CHORD-VOC"
    if (len(midi_vals) >= 3 and in_tune_frac > 0.76 and step_jumps > 0.06) or (comb_db < 10.0 and hf_ratio > 0.22):
        return "HARD-TUNE"
    if centroid_hz < 1420.0 and low_body_ratio > 0.30:
        return "TALKBOX"
    return "VOCODER"


def _expand_phrase_window(
    joint_smooth: np.ndarray,
    peak_idx: int,
    min_frames: int,
    max_frames: int,
) -> tuple[int, int]:
    """Expand [left, right) around peak_idx along the vocal energy contour within [min_frames, max_frames]."""
    n = len(joint_smooth)
    thresh = max(0.035, 0.22 * float(joint_smooth[peak_idx]))
    left = peak_idx
    right = peak_idx + 1

    # Allow bridging 1-frame micro-dips (< 25ms)
    while left > 0 and (right - left) < max_frames:
        if joint_smooth[left - 1] >= thresh:
            left -= 1
        elif left >= 2 and joint_smooth[left - 2] >= thresh:
            left -= 2
        else:
            break

    while right < n and (right - left) < max_frames:
        if joint_smooth[right] >= thresh:
            right += 1
        elif right + 1 < n and joint_smooth[right + 1] >= thresh:
            right += 2
        else:
            break

    # Enforce minimum phrase length (1.8s)
    while (right - left) < min_frames and (left > 0 or right < n):
        if left > 0 and (right == n or joint_smooth[left - 1] >= joint_smooth[right]):
            left -= 1
        elif right < n:
            right += 1
        else:
            break

    if (right - left) > max_frames:
        half = max_frames // 2
        left = max(0, min(peak_idx - half, n - max_frames))
        right = min(n, left + max_frames)

    return left, right


def scan_song_hotspots(mono: np.ndarray, sr: int, n_waveform_bins: int = 240) -> dict[str, Any]:
    """Scan full audio track and return 240/960-bin waveform peaks + adaptive 1.8..6.0s robot-voice hotspots."""
    duration_sec = len(mono) / float(sr) if sr > 0 else 0.0
    if len(mono) == 0:
        return {
            "duration_sec": 0.0,
            "waveform_peaks": [0.0] * n_waveform_bins,
            "waveform_peaks_960": [0.0] * 960,
            "hotspots": [],
        }

    peaks_240 = _compute_waveform_peaks(mono, n_waveform_bins)
    peaks_960 = _compute_waveform_peaks(mono, 960)

    times, s_robo, s_speech = _frame_robot_and_speech_scores(mono, sr)
    joint = s_robo * s_speech

    if duration_sec <= 2.5:
        archetype = _classify_hotspot_archetype(mono, sr)
        hotspots = [
            {
                "start_sec": 0.0,
                "end_sec": round(duration_sec, 3),
                "duration_sec": round(duration_sec, 3),
                "score": round(float(np.mean(joint)), 4),
                "s_robo": round(float(np.mean(s_robo)), 4),
                "s_speech": round(float(np.mean(s_speech)), 4),
                "archetype": archetype,
            }
        ]
        return {
            "duration_sec": round(duration_sec, 3),
            "waveform_peaks": peaks_240,
            "waveform_peaks_960": peaks_960,
            "hotspots": hotspots,
        }

    hop_sec = float(times[1] - times[0]) if len(times) > 1 else 0.025
    min_frames = max(4, int(round(1.8 / hop_sec)))
    max_frames = max(min_frames + 1, int(round(6.0 / hop_sec)))

    kernel = np.array([0.25, 0.5, 0.25], dtype=np.float32)
    joint_smooth = np.convolve(np.pad(joint, 1, mode="edge"), kernel, mode="valid")

    stride = max(1, int(round(0.35 / hop_sec)))
    candidates: list[dict[str, Any]] = []
    seen_spans: set[tuple[int, int]] = set()
    for p_idx in range(0, len(joint_smooth), stride):
        local_end = min(len(joint_smooth), p_idx + stride)
        peak_idx = p_idx + int(np.argmax(joint_smooth[p_idx:local_end]))
        l_idx, r_idx = _expand_phrase_window(joint_smooth, peak_idx, min_frames, max_frames)
        if (l_idx, r_idx) in seen_spans:
            continue
        seen_spans.add((l_idx, r_idx))

        st = max(0.0, float(times[l_idx]) - 0.025)
        en = min(duration_sec, float(times[min(r_idx - 1, len(times) - 1)]) + 0.025)
        dur = max(1.8, min(6.0, en - st))
        en = min(duration_sec, st + dur)
        seg_j = joint[l_idx:r_idx]
        score = float(np.mean(seg_j))
        candidates.append(
            {
                "start_sec": round(st, 3),
                "end_sec": round(en, 3),
                "duration_sec": round(en - st, 3),
                "score": round(score, 4),
                "s_robo": round(float(np.mean(s_robo[l_idx:r_idx])), 4),
                "s_speech": round(float(np.mean(s_speech[l_idx:r_idx])), 4),
            }
        )

    candidates.sort(key=lambda c: c["score"], reverse=True)

    selected: list[dict[str, Any]] = []
    for c in candidates:
        overlaps = False
        for s in selected:
            ov = max(0.0, min(c["end_sec"], s["end_sec"]) - max(c["start_sec"], s["start_sec"]))
            min_d = max(0.1, min(c["duration_sec"], s["duration_sec"]))
            if ov / min_d > 0.30:
                overlaps = True
                break
        if not overlaps:
            i0 = int(round(c["start_sec"] * sr))
            i1 = int(round(c["end_sec"] * sr))
            c["archetype"] = _classify_hotspot_archetype(mono[i0:i1], sr)
            selected.append(c)
            if len(selected) >= 4:
                break

    return {
        "duration_sec": round(duration_sec, 3),
        "waveform_peaks": peaks_240,
        "waveform_peaks_960": peaks_960,
        "hotspots": selected,
    }
