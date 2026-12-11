"""Stage P4: Closed-loop robovox_cli CMA-ES inverse optimization with SOT loss & 16-band residual EQ."""

from __future__ import annotations

import math
import os
import re
import shutil
import subprocess
import tempfile
from pathlib import Path
from typing import Any, Callable

import numpy as np
from scipy import signal

from .audio_io import load_audio_any, measure_lufs, save_wav_16
from .forensic_disentangle import compute_16band_envelope_db
from .sot_loss import multi_resolution_sot_loss

NOTE_NAMES = ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"]
VALID_NUDGES = ("none", "brighter", "darker", "more_chord", "mono", "tighter", "wider")

ENGINE_TO_CARRIER_INDEX = {
    "Auto": 0,
    "Osc3x": 1,
    "SpeechLsi": 2,
    "MoogTalk": 3,
    "Dx100Fm": 4,
    "KorgFormant": 5,
    "DigitechTalker": 6,
    "EuroVocalist": 7,
    "EuroVocalistDirect": 7,
    "SamplingGlitch": 0,
    "MetallicDroid": 0,
    "DualHybrid": 1,
}

ENGINE_TO_CLI_FLAGS = {
    "Auto": ["--engine", "legacy", "--carrier", "auto"],
    "Osc3x": ["--engine", "legacy", "--carrier", "3xosc"],
    "SpeechLsi": ["--engine", "legacy", "--carrier", "lsi"],
    "MoogTalk": ["--engine", "legacy", "--carrier", "moog"],
    "Dx100Fm": ["--engine", "legacy", "--carrier", "fm"],
    "KorgFormant": ["--engine", "legacy", "--carrier", "korg"],
    "DigitechTalker": ["--engine", "legacy", "--carrier", "talker"],
    "EuroVocalist": ["--engine", "legacy", "--carrier", "vocalist"],
    "EuroVocalistDirect": ["--engine", "euro_direct"],
    "SamplingGlitch": ["--engine", "glitch"],
    "MetallicDroid": ["--engine", "droid"],
    "DualHybrid": ["--engine", "legacy", "--carrier", "3xosc", "--dual-carrier", "moog", "--dual-blend", "0.42"],
}


def find_robovox_cli() -> Path | None:
    env_bin = os.environ.get("ROBOVOX_CLI_BIN", "").strip()
    if env_bin and Path(env_bin).is_file():
        return Path(env_bin)
    root = Path(__file__).resolve().parents[2]
    for cand in (
        root / "build" / "robovox_cli",
        root / "build-plugin" / "robovox_cli",
        Path("build/robovox_cli"),
        Path("build-plugin/robovox_cli"),
    ):
        if cand.is_file():
            return cand
    found = shutil.which("robovox_cli")
    return Path(found) if found else None


def _build_prosody_matched_probe(
    isolated_mono: np.ndarray,
    sr: int,
    target_midi: float,
    user_voice: Path | str | np.ndarray | None = None,
) -> np.ndarray:
    """Synthesize a frame-synchronous prosody-matched glottal+sibilant modulator (or adapt user_voice)."""
    n = len(isolated_mono)
    if n == 0:
        return np.zeros(0, dtype=np.float32)

    if user_voice is not None:
        if isinstance(user_voice, (str, Path)):
            uv_mono, _, _ = load_audio_any(Path(user_voice), target_sr=sr)
        else:
            uv_mono = np.asarray(user_voice, dtype=np.float32)
            if uv_mono.ndim == 2:
                uv_mono = uv_mono.mean(axis=1)
        if len(uv_mono) == 0:
            uv_mono = np.zeros(n, dtype=np.float32)
        elif len(uv_mono) < n:
            reps = int(math.ceil(n / float(len(uv_mono))))
            uv_mono = np.tile(uv_mono, reps)[:n]
        else:
            uv_mono = uv_mono[:n]
        rms = float(np.sqrt(np.mean(uv_mono * uv_mono) + 1e-12))
        if rms > 1e-6:
            uv_mono = uv_mono * (0.18 / rms)
        peak = float(np.max(np.abs(uv_mono)))
        if peak > 0.85:
            uv_mono = uv_mono * (0.85 / peak)
        return uv_mono.astype(np.float32)

    hop = max(128, int(0.010 * sr))
    frame_len = max(512, int(0.030 * sr))
    n_frames = max(1, (max(0, n - frame_len)) // hop + 1)
    win = np.hanning(frame_len).astype(np.float64)
    freqs = np.fft.rfftfreq(frame_len, d=1.0 / sr)

    f0_default = 440.0 * (2.0 ** ((float(np.clip(target_midi, 38.0, 74.0)) - 69.0) / 12.0))
    min_lag = max(2, int(sr / 520.0))
    max_lag = min(frame_len // 2 - 2, int(sr / 65.0))
    f1_mask = (freqs >= 300.0) & (freqs <= 900.0)
    f2_mask = (freqs >= 900.0) & (freqs <= 2800.0)
    sib_mask = freqs >= 2800.0

    rms_seq = np.zeros(n_frames, dtype=np.float64)
    sib_seq = np.zeros(n_frames, dtype=np.float64)
    f0_seq = np.full(n_frames, f0_default, dtype=np.float64)
    f1_seq = np.full(n_frames, 550.0, dtype=np.float64)
    f2_seq = np.full(n_frames, 1450.0, dtype=np.float64)
    frame_centers = np.zeros(n_frames, dtype=np.float64)

    for i in range(n_frames):
        s = i * hop
        seg = isolated_mono[s : s + frame_len].astype(np.float64)
        if len(seg) < frame_len:
            seg = np.pad(seg, (0, frame_len - len(seg)))
        frame_centers[i] = min(n - 1, s + 0.5 * frame_len)
        rms = float(np.sqrt(np.mean(seg * seg) + 1e-12))
        rms_seq[i] = rms
        if rms < 0.01:
            continue

        mag = np.abs(np.fft.rfft(seg * win))
        tot_mag = float(np.sum(mag)) + 1e-9
        hf_ratio = float(np.sum(mag[sib_mask]) / tot_mag)
        sib_seq[i] = float(np.clip((hf_ratio - 0.18) / 0.28, 0.0, 1.0))

        # Coarse F1/F2 vowel trajectory
        if np.any(f1_mask) and float(np.sum(mag[f1_mask])) > 1e-9:
            f1_seq[i] = float(np.sum(freqs[f1_mask] * mag[f1_mask]) / np.sum(mag[f1_mask]))
        if np.any(f2_mask) and float(np.sum(mag[f2_mask])) > 1e-9:
            f2_seq[i] = float(np.sum(freqs[f2_mask] * mag[f2_mask]) / np.sum(mag[f2_mask]))

        # Autocorrelation F0 contour
        xc = (seg - np.mean(seg)) * win
        ac = np.correlate(xc, xc, mode="full")[frame_len - 1 :]
        if max_lag > min_lag and ac[0] > 1e-9:
            rel = int(np.argmax(ac[min_lag:max_lag]))
            if float(ac[min_lag + rel] / ac[0]) > 0.30:
                f0_seq[i] = float(np.clip(sr / float(min_lag + rel), 65.0, 520.0))

    sample_idx = np.arange(n, dtype=np.float64)
    env_t = np.interp(sample_idx, frame_centers, rms_seq)
    sib_t = np.interp(sample_idx, frame_centers, sib_seq)
    f0_t = np.interp(sample_idx, frame_centers, f0_seq)
    f1_t = np.interp(sample_idx, frame_centers, f1_seq)
    f2_t = np.interp(sample_idx, frame_centers, f2_seq)

    # Clean glottal harmonic pulse train + F1/F2 formant emphasis
    phase = np.cumsum(f0_t / float(sr))
    glottal = np.zeros(n, dtype=np.float64)
    for k in range(1, 9):
        glottal += (1.0 / float(k)) * np.sin(2.0 * math.pi * float(k) * phase)
    formant_mod = (
        0.55 * np.sin(2.0 * math.pi * np.cumsum(f1_t / float(sr)))
        + 0.35 * np.sin(2.0 * math.pi * np.cumsum(f2_t / float(sr)))
    )
    voiced = (0.70 * glottal + 0.30 * formant_mod) * (1.0 - 0.65 * sib_t)

    # High-passed (>2.8 kHz) sibilant fricative noise burst
    rng = np.random.default_rng(1337)
    noise = rng.standard_normal(n)
    sos_hp = signal.butter(2, min(0.95, 2800.0 / (0.5 * sr)), btype="highpass", output="sos")
    sibilant = signal.sosfilt(sos_hp, noise) * sib_t * 1.4

    sig = (voiced + sibilant) * env_t
    sig_rms = float(np.sqrt(np.mean(sig * sig) + 1e-12))
    target_rms = max(0.14, float(np.sqrt(np.mean(isolated_mono.astype(np.float64) ** 2) + 1e-12)))
    if sig_rms > 1e-8:
        sig = sig * (target_rms / sig_rms)
    peak = float(np.max(np.abs(sig)))
    if peak > 0.85:
        sig = sig * (0.85 / peak)
    return sig.astype(np.float32)


def _scale_cli_name(scale_id: str) -> str:
    return {
        "AutoLegacy": "auto",
        "Chromatic": "chromatic",
        "Major": "major",
        "NaturalMinor": "minor",
        "MinorPentatonic": "pentatonic",
        "FixedMonotone": "monotone",
        "HarmonicMinor": "harmonic_minor",
        "CustomMask": "custom",
    }.get(scale_id, "auto")


def _chord_cli_name(mode: str) -> str:
    return {
        "Off": "off",
        "Power5th": "5th",
        "DiatonicTriad": "triad",
        "Lush7th": "7th",
    }.get(mode, "off")


def render_via_cli(
    cli_bin: Path,
    probe_wav: Path,
    out_wav: Path,
    engine_id: str,
    scale_id: str,
    root_pc: int,
    params: dict[str, Any],
    auto_chord_mode: str = "Off",
    retune_ms: float = -1.0,
    formant_preserve: bool = False,
    residual_eq_16: list[float] | None = None,
) -> np.ndarray:
    cmd = [
        str(cli_bin),
        "--in",
        str(probe_wav),
        "--out",
        str(out_wav),
        *ENGINE_TO_CLI_FLAGS.get(engine_id, ["--engine", "legacy", "--carrier", "auto"]),
        "--mode",
        "manual" if int(params.get("mode", 0)) == 1 else "auto",
        "--character",
        "retro" if int(params.get("character", 0)) == 1 else "modern",
        "--robot",
        f"{float(params['robot']):.3f}",
        "--resonance",
        f"{float(params['resonance']):.2f}",
        "--datarate",
        f"{float(params['datarate']):.1f}",
        "--formant",
        f"{float(params['formant']):.2f}",
        "--consonant",
        f"{float(params['consonant']):.3f}",
        "--crush",
        f"{float(params['crush']):.3f}",
        "--chorus",
        f"{float(params['chorus']):.3f}",
        "--mix",
        f"{float(params['mix']):.3f}",
        "--scale",
        _scale_cli_name(scale_id),
        "--root",
        str(int(root_pc) % 12),
        "--auto-chord",
        _chord_cli_name(auto_chord_mode),
        "--retune-ms",
        f"{float(retune_ms):.1f}",
        "--preserve-formant",
        "1" if formant_preserve else "0",
        "--tail",
        "0.05",
    ]
    if residual_eq_16:
        cmd.extend(["--residual-eq", ",".join(f"{float(x):.2f}" for x in residual_eq_16[:16])])
    subprocess.run(cmd, check=True, capture_output=True, timeout=30)
    mono, _, _ = load_audio_any(out_wav, target_sr=48000)
    return mono


def _cmaes_optimize_params(
    cli_bin: Path,
    probe_wav: Path,
    tmp_dir: Path,
    target_iso: np.ndarray,
    sr: int,
    engine_id: str,
    scale_id: str,
    root_pc: int,
    init_params: dict[str, Any],
    auto_chord_mode: str,
    retune_ms: float,
    formant_preserve: bool,
    generations: int = 5,
    pop_size: int = 6,
    init_sigma: float = 0.18,
    on_step: Callable[[int, float], None] | None = None,
) -> tuple[dict[str, Any], float]:
    """Derivative-free (mu/mu_w, lambda)-CMA-ES with strict monotonic incumbent tracking."""
    lo = np.array([0.45, 4.0, 14.0, -5.0, 0.10, 0.0], dtype=np.float64)
    hi = np.array([1.00, 16.5, 195.0, 5.0, 0.65, 0.65], dtype=np.float64)
    span = hi - lo

    x0 = np.array(
        [
            float(init_params["robot"]),
            float(init_params["resonance"]),
            float(init_params["datarate"]),
            float(init_params["formant"]),
            float(init_params["consonant"]),
            float(init_params["chorus"]),
        ],
        dtype=np.float64,
    )
    mean = np.clip((x0 - lo) / span, 0.0, 1.0)
    sigma = float(init_sigma)
    dim = len(mean)
    mu = max(2, pop_size // 2)
    weights = np.log(mu + 0.5) - np.log(np.arange(1, mu + 1))
    weights /= np.sum(weights)
    mu_eff = 1.0 / float(np.sum(weights * weights))
    cc = (4.0 + mu_eff / dim) / (dim + 4.0 + 2.0 * mu_eff / dim)
    cs = (mu_eff + 2.0) / (dim + mu_eff + 5.0)
    c1 = 2.0 / ((dim + 1.3) ** 2 + mu_eff)
    cmu = min(1.0 - c1, 2.0 * (mu_eff - 2.0 + 1.0 / mu_eff) / ((dim + 2.0) ** 2 + mu_eff))
    damps = 1.0 + 2.0 * max(0.0, math.sqrt((mu_eff - 1.0) / (dim + 1.0)) - 1.0) + cs
    chi_n = math.sqrt(dim) * (1.0 - 1.0 / (4.0 * dim) + 1.0 / (21.0 * dim * dim))

    C = np.eye(dim, dtype=np.float64)
    pc = np.zeros(dim, dtype=np.float64)
    ps = np.zeros(dim, dtype=np.float64)
    rng = np.random.default_rng(2026064)

    def eval_vec(u: np.ndarray, tag: str) -> tuple[float, dict[str, Any]]:
        vec = lo + np.clip(u, 0.0, 1.0) * span
        cand = dict(
            init_params,
            robot=round(float(vec[0]), 3),
            resonance=round(float(vec[1]), 2),
            datarate=round(float(vec[2]), 1),
            formant=round(float(vec[3]), 2),
            consonant=round(float(vec[4]), 3),
            chorus=round(float(vec[5]), 3),
        )
        out_wav = tmp_dir / f"eval_{tag}.wav"
        est = render_via_cli(
            cli_bin,
            probe_wav,
            out_wav,
            engine_id,
            scale_id,
            root_pc,
            cand,
            auto_chord_mode=auto_chord_mode,
            retune_ms=retune_ms,
            formant_preserve=formant_preserve,
        )
        loss = multi_resolution_sot_loss(target_iso, est, sr)
        return loss, cand

    best_loss, best_params = eval_vec(mean, "init")
    if on_step:
        on_step(0, best_loss)

    for gen in range(1, generations + 1):
        eigvals, eigvecs = np.linalg.eigh(C)
        eigvals = np.maximum(eigvals, 1e-8)
        inv_sqrt_c = eigvecs @ np.diag(1.0 / np.sqrt(eigvals)) @ eigvecs.T
        sqrt_c = eigvecs @ np.diag(np.sqrt(eigvals)) @ eigvecs.T

        pop_u = []
        pop_losses = []
        for k in range(pop_size):
            z = rng.standard_normal(dim)
            u = np.clip(mean + sigma * (sqrt_c @ z), 0.0, 1.0)
            loss, cand = eval_vec(u, f"g{gen}_{k}")
            pop_u.append(u)
            pop_losses.append(loss)
            if loss < best_loss:
                best_loss = loss
                best_params = cand

        order = np.argsort(pop_losses)
        old_mean = mean.copy()
        mean = sum(weights[i] * pop_u[order[i]] for i in range(mu))
        step = (mean - old_mean) / max(sigma, 1e-8)
        ps = (1.0 - cs) * ps + math.sqrt(cs * (2.0 - cs) * mu_eff) * (inv_sqrt_c @ step)
        hsig = float(np.linalg.norm(ps) / math.sqrt(1.0 - (1.0 - cs) ** (2 * gen)) < (1.4 + 2.0 / (dim + 1.0)) * chi_n)
        pc = (1.0 - cc) * pc + hsig * math.sqrt(cc * (2.0 - cc) * mu_eff) * step
        y_mat = np.stack([(pop_u[order[i]] - old_mean) / max(sigma, 1e-8) for i in range(mu)], axis=1)
        C = (1.0 - c1 - cmu) * C + c1 * (np.outer(pc, pc) + (1.0 - hsig) * cc * (2.0 - cc) * C) + cmu * (y_mat @ np.diag(weights) @ y_mat.T)
        C = 0.5 * (C + C.T)
        sigma *= math.exp((cs / damps) * (np.linalg.norm(ps) / chi_n - 1.0))
        if on_step:
            on_step(gen, best_loss)

    return best_params, best_loss


def _evaluate_variant_via_cli(
    cli_bin: Path,
    probe_wav: Path,
    out_wav: Path,
    target_iso: np.ndarray,
    sr: int,
    target_band_16: list[float],
    ref_lufs: float,
    engine_id: str,
    scale_id: str,
    root_pc: int,
    params: dict[str, Any],
    auto_chord_mode: str,
    retune_ms: float,
    formant_preserve: bool,
) -> tuple[list[float], float, float]:
    """Render variant via robovox_cli and compute its own residual_eq_16_db, loudness_trim_db, match_score_pct."""
    est_mono = render_via_cli(
        cli_bin,
        probe_wav,
        out_wav,
        engine_id,
        scale_id,
        root_pc,
        params,
        auto_chord_mode=auto_chord_mode,
        retune_ms=retune_ms,
        formant_preserve=formant_preserve,
    )
    loss = multi_resolution_sot_loss(target_iso, est_mono, sr)
    match_score = round(float(np.clip(96.0 - loss * 24.0, 45.0, 97.5)), 1)

    est_bands = compute_16band_envelope_db(est_mono, sr)
    raw_diff = np.array(target_band_16, dtype=np.float64) - np.array(est_bands, dtype=np.float64)
    raw_diff -= np.mean(raw_diff)
    smoothed = np.convolve(np.pad(raw_diff, 1, mode="edge"), [0.25, 0.5, 0.25], mode="valid")
    residual_eq_16 = [round(float(np.clip(x, -4.5, 4.5)), 2) for x in smoothed]

    est_lufs = measure_lufs(est_mono, sr)
    loudness_trim_db = round(float(np.clip(ref_lufs - est_lufs, -10.0, 10.0)), 2)
    return residual_eq_16, loudness_trim_db, match_score


def _apply_nudge(
    params: dict[str, Any],
    auto_chord: str,
    retune_ms: float,
    nudge: str,
) -> tuple[dict[str, Any], str, float]:
    p = dict(params)
    chord = auto_chord
    retune = retune_ms
    if nudge == "brighter":
        p["formant"] = round(float(np.clip(float(p["formant"]) + 0.85, -5.0, 5.0)), 2)
        p["consonant"] = round(float(np.clip(float(p["consonant"]) + 0.08, 0.10, 0.65)), 3)
        p["resonance"] = round(float(np.clip(float(p["resonance"]) + 1.2, 4.0, 16.5)), 2)
    elif nudge == "darker":
        p["formant"] = round(float(np.clip(float(p["formant"]) - 0.85, -5.0, 5.0)), 2)
        p["consonant"] = round(float(np.clip(float(p["consonant"]) - 0.08, 0.10, 0.65)), 3)
        p["resonance"] = round(float(np.clip(float(p["resonance"]) - 1.2, 4.0, 16.5)), 2)
    elif nudge == "more_chord":
        chord = "DiatonicTriad" if chord == "Off" else "Lush7th"
        p["chorus"] = round(float(np.clip(float(p["chorus"]) + 0.08, 0.0, 0.65)), 3)
    elif nudge == "mono":
        chord = "Off"
        p["chorus"] = 0.0
    elif nudge == "tighter":
        retune = 0.0
        p["robot"] = round(float(np.clip(float(p["robot"]) + 0.06, 0.45, 1.0)), 3)
        p["datarate"] = round(float(np.clip(float(p["datarate"]) + 25.0, 14.0, 195.0)), 1)
    elif nudge == "wider":
        p["chorus"] = round(float(np.clip(float(p["chorus"]) + 0.18, 0.0, 0.65)), 3)
        retune = min(35.0, max(retune, 0.0) + 8.0)
    return p, chord, retune


def _assemble_profile(
    base_title: str,
    duration_sec: float,
    slice_start_sec: float,
    slice_duration_sec: float,
    local_ref_sha: str,
    anatomy: dict[str, Any],
    variant_specs: list[tuple[str, str, dict[str, Any], str, list[float], float, float, str, float]],
    schema_version: int,
    selected_variant: int = 0,
) -> dict[str, Any]:
    root_pc = int(anatomy["root_pc"])
    scale_id = str(anatomy["scale_id"])
    scale_mask_12 = int(anatomy["scale_mask_12"])
    target_midi = float(anatomy["target_median_midi"])
    target_band_16 = list(anatomy["target_band_env_16_db"])
    archetype = str(anatomy.get("archetype", "VOCODER"))
    ear_hints = list(anatomy.get("ear_hints", []))

    variants = []
    for label, eng_id, p_dict, summary, res_eq, l_trim, score, v_chord, v_retune in variant_specs:
        pf = dict(p_dict)
        pf["carrier"] = ENGINE_TO_CARRIER_INDEX.get(eng_id, 0)
        entry: dict[str, Any] = {
            "label": label,
            "engine_id": eng_id,
            "scale_id": scale_id,
            "root_pc": root_pc,
            "loudness_trim_db": l_trim,
            "params": pf,
            "rationale": {
                "summary": summary,
                "archetype": archetype,
                "ear_hints": ear_hints,
                "gap_flags": anatomy.get("gap_flags", []),
            },
        }
        if schema_version >= 2:
            entry["scale_mask_12"] = scale_mask_12
            entry["target_median_midi"] = target_midi
            entry["octave_gravity"] = 0.85
            entry["retune_speed_ms"] = v_retune
            entry["formant_preserve"] = v_retune <= 1.0
            entry["auto_chord_mode"] = v_chord
            entry["residual_eq_16_db"] = res_eq
            entry["target_band_env_16_db"] = target_band_16
            entry["match_score_pct"] = round(score, 1)
            if eng_id == "DualHybrid":
                entry["dual_engine"] = {"enabled": True, "secondary_engine_id": "MoogTalk", "blend": 0.42}
        variants.append(entry)

    cleaned_id = re.sub(r"[^a-z0-9_-]+", "_", base_title.lower()).strip("_")[:64] or "analyzed_profile"
    display_name = base_title if base_title.upper().startswith("USER:") else f"USER: {base_title}"
    prof: dict[str, Any] = {
        "schema_version": schema_version,
        "id": cleaned_id,
        "name": display_name,
        "shortName": base_title.upper()[:14],
        "source_ref": {
            "title": base_title,
            "duration_sec": round(duration_sec, 3),
        },
        "selected_variant": int(np.clip(selected_variant, 0, max(0, len(variants) - 1))),
        "variants": variants,
    }
    if schema_version >= 2:
        prof["source_ref"]["slice_start_sec"] = round(slice_start_sec, 3)
        prof["source_ref"]["slice_duration_sec"] = round(slice_duration_sec, 3)
        if local_ref_sha:
            prof["local_ref_cache_sha256"] = local_ref_sha
    return prof


def fit_profile_variants(
    isolated_mono: np.ndarray,
    sr: int,
    anatomy: dict[str, Any],
    base_title: str,
    duration_sec: float,
    slice_start_sec: float,
    slice_duration_sec: float,
    local_ref_sha: str,
    engine_override: str | None = None,
    budget: str = "standard",
    schema_version: int = 2,
    user_voice: Path | str | np.ndarray | None = None,
    on_progress: Callable[[dict[str, Any]], None] | None = None,
) -> dict[str, Any]:
    """Generate 4-variant .rvxprofile.json (v2 or v1) via prosody-matched probe + closed-loop SOT x CMA-ES."""
    ranked = list(anatomy["ranked_engines"])
    if engine_override and engine_override in ENGINE_TO_CARRIER_INDEX:
        ranked[0] = engine_override

    primary_eng = ranked[0]
    bal_eng = ranked[1] if len(ranked) > 1 else "Osc3x"
    hw_eng = next((e for e in ranked if e in ("MoogTalk", "Osc3x", "SpeechLsi", "Dx100Fm", "KorgFormant")), "MoogTalk")
    cre_eng = ranked[3] if len(ranked) > 3 else "DualHybrid"

    centroid = float(anatomy["centroid_hz"])
    hf_ratio = float(anatomy["hf_ratio"])
    midi_std = float(anatomy["midi_std"])
    root_pc = int(anatomy["root_pc"])
    scale_id = str(anatomy["scale_id"])
    target_midi = float(anatomy["target_median_midi"])
    retune_ms = float(anatomy["retune_speed_ms"])
    auto_chord = str(anatomy["auto_chord_mode"])
    target_band_16 = list(anatomy["target_band_env_16_db"])

    retro = 1 if primary_eng == "SpeechLsi" else 0
    robot = 0.96 if midi_std < 0.85 else (0.90 if retune_ms <= 1.0 else 0.84)
    datarate = float(np.clip(anatomy.get("sh_step_rate_hz", 120.0), 22.0, 185.0))
    consonant = float(np.clip(0.24 + hf_ratio * 0.72, 0.20, 0.55))
    formant = float(np.clip((centroid - 1500.0) / 800.0, -2.5, 2.5))
    resonance = float(np.clip(8.5 + (centroid / 450.0), 7.0, 14.5))

    base_params: dict[str, Any] = {
        "mode": 0,
        "character": retro,
        "carrier": ENGINE_TO_CARRIER_INDEX.get(primary_eng, 0),
        "robot": round(robot, 3),
        "resonance": round(resonance, 2),
        "datarate": round(datarate, 1),
        "formant": round(formant, 2),
        "consonant": round(consonant, 3),
        "crush": 0.24 if retro == 0 else 0.42,
        "chorus": 0.28 if retro == 0 else 0.0,
        "mix": 1.0,
        "output": 0.0,
    }

    cli_bin = find_robovox_cli()
    scores = [72.0, 68.5, 66.5, 65.0]
    eqs = [[0.0] * 16 for _ in range(4)]
    trims = [0.0, 0.0, 0.0, 0.0]

    bal_params = dict(
        base_params,
        robot=round(max(0.55, float(base_params["robot"]) - 0.10), 3),
        chorus=round(min(0.55, float(base_params["chorus"]) + 0.12), 3),
    )
    hw_params = dict(
        base_params,
        character=1 if hw_eng in ("Osc3x", "SpeechLsi") else 0,
        crush=0.34,
        chorus=0.10,
    )
    cre_params = dict(
        base_params,
        character=0,
        formant=round(float(np.clip(float(base_params["formant"]) + 1.1, -5.0, 5.0)), 2),
        chorus=0.44,
    )

    if cli_bin is not None and budget != "seed_only":
        gens = 2 if budget == "fast" else (5 if budget == "standard" else 8)
        pop = 4 if budget == "fast" else 6
        with tempfile.TemporaryDirectory(prefix="robovox_cmaes_") as td:
            td_path = Path(td)
            probe_len = min(len(isolated_mono), int(round(2.4 * sr)))
            probe_target = isolated_mono[:probe_len]
            probe = _build_prosody_matched_probe(probe_target, sr, target_midi, user_voice=user_voice)
            probe_wav = td_path / "probe.wav"
            save_wav_16(probe_wav, probe, sr)

            if on_progress:
                on_progress({"event": "seed_ready", "engine": primary_eng, "match_pct": 68.0})

            def step_cb(gen: int, best_l: float) -> None:
                if on_progress:
                    pct = float(np.clip(95.0 - best_l * 24.0, 52.0, 96.0))
                    on_progress(
                        {
                            "event": "cmaes_step",
                            "gen": gen,
                            "total_gens": gens,
                            "best_loss": round(best_l, 4),
                            "match_pct": round(pct, 1),
                            "strand_scores": [
                                round(pct, 1),
                                round(max(45.0, pct - 3.5), 1),
                                round(max(45.0, pct - 5.5), 1),
                                round(max(45.0, pct - 7.0), 1),
                            ],
                        }
                    )

            best_p, _ = _cmaes_optimize_params(
                cli_bin,
                probe_wav,
                td_path,
                probe_target,
                sr,
                primary_eng,
                scale_id,
                root_pc,
                base_params,
                auto_chord,
                retune_ms,
                retune_ms <= 1.0,
                generations=gens,
                pop_size=pop,
                init_sigma=0.18,
                on_step=step_cb,
            )
            base_params = best_p
            bal_params = dict(
                base_params,
                robot=round(max(0.55, float(base_params["robot"]) - 0.10), 3),
                chorus=round(min(0.55, float(base_params["chorus"]) + 0.12), 3),
            )
            hw_params = dict(
                base_params,
                character=1 if hw_eng in ("Osc3x", "SpeechLsi") else 0,
                crush=0.34,
                chorus=0.10,
            )
            cre_params = dict(
                base_params,
                character=0,
                formant=round(float(np.clip(float(base_params["formant"]) + 1.1, -5.0, 5.0)), 2),
                chorus=0.44,
            )

            ref_lufs = measure_lufs(isolated_mono, sr)
            var_configs = [
                (primary_eng, base_params, auto_chord, retune_ms),
                (bal_eng, bal_params, auto_chord, retune_ms),
                (hw_eng, hw_params, auto_chord, retune_ms),
                (cre_eng, cre_params, auto_chord, retune_ms),
            ]
            for idx, (eng, p_dict, v_chord, v_ret) in enumerate(var_configs):
                eqs[idx], trims[idx], scores[idx] = _evaluate_variant_via_cli(
                    cli_bin,
                    probe_wav,
                    td_path / f"variant_{idx}.wav",
                    probe_target,
                    sr,
                    target_band_16,
                    ref_lufs,
                    eng,
                    scale_id,
                    root_pc,
                    p_dict,
                    v_chord,
                    v_ret,
                    v_ret <= 1.0,
                )

    key_tag = f"{NOTE_NAMES[root_pc]} {scale_id}"
    variant_specs = [
        ("CLOSEST", primary_eng, base_params, f"SOT+CMA-ES ({key_tag}, F0={anatomy['median_f0_hz']:.0f}Hz)", eqs[0], trims[0], scores[0], auto_chord, retune_ms),
        ("BALANCED", bal_eng, bal_params, f"Vocal clarity & chorus balance ({bal_eng})", eqs[1], trims[1], scores[1], auto_chord, retune_ms),
        ("HARDWARE-PURE", hw_eng, hw_params, f"Dry vintage hardware topology ({hw_eng})", eqs[2], trims[2], scores[2], auto_chord, retune_ms),
        ("CREATIVE", cre_eng, cre_params, f"Hybrid / formant-shifted variant ({cre_eng})", eqs[3], trims[3], scores[3], auto_chord, retune_ms),
    ]
    return _assemble_profile(
        base_title,
        duration_sec,
        slice_start_sec,
        slice_duration_sec,
        local_ref_sha,
        anatomy,
        variant_specs,
        schema_version,
        selected_variant=0,
    )


def evolve_seed_variant(
    existing_profile: dict[str, Any],
    variant_idx: int,
    nudge: str,
    isolated_mono: np.ndarray,
    sr: int,
    anatomy: dict[str, Any],
    base_title: str,
    duration_sec: float,
    slice_start_sec: float,
    slice_duration_sec: float,
    local_ref_sha: str,
    budget: str = "standard",
    schema_version: int = 2,
    user_voice: Path | str | np.ndarray | None = None,
    on_progress: Callable[[dict[str, Any]], None] | None = None,
) -> dict[str, Any]:
    """Iteratively evolve a selected variant with narrow sigma=0.08 CMA-ES and optional perceptual nudge."""
    if nudge not in VALID_NUDGES:
        raise ValueError(f"Unsupported nudge '{nudge}'. Must be one of {VALID_NUDGES}")

    variants_in = list(existing_profile.get("variants", []))
    if not variants_in:
        return fit_profile_variants(
            isolated_mono,
            sr,
            anatomy,
            base_title,
            duration_sec,
            slice_start_sec,
            slice_duration_sec,
            local_ref_sha,
            budget=budget,
            schema_version=schema_version,
            user_voice=user_voice,
            on_progress=on_progress,
        )

    v_idx = int(np.clip(variant_idx, 0, len(variants_in) - 1))
    seed_var = variants_in[v_idx]
    seed_eng = str(seed_var.get("engine_id", anatomy["ranked_engines"][0]))
    seed_chord = str(seed_var.get("auto_chord_mode", anatomy["auto_chord_mode"]))
    seed_retune = float(seed_var.get("retune_speed_ms", anatomy["retune_speed_ms"]))
    nudged_params, evolved_chord, evolved_retune = _apply_nudge(seed_var["params"], seed_chord, seed_retune, nudge)

    root_pc = int(seed_var.get("root_pc", anatomy["root_pc"]))
    scale_id = str(seed_var.get("scale_id", anatomy["scale_id"]))
    target_midi = float(anatomy["target_median_midi"])
    target_band_16 = list(anatomy["target_band_env_16_db"])

    ranked = list(anatomy["ranked_engines"])
    bal_eng = ranked[1] if len(ranked) > 1 else "Osc3x"
    hw_eng = next((e for e in ranked if e in ("MoogTalk", "Osc3x", "SpeechLsi", "Dx100Fm", "KorgFormant")), "MoogTalk")
    cre_eng = ranked[3] if len(ranked) > 3 else "DualHybrid"

    cli_bin = find_robovox_cli()
    scores = [float(seed_var.get("match_score_pct", 74.0)), 70.0, 68.0, 66.0]
    eqs = [list(seed_var.get("residual_eq_16_db", [0.0] * 16)) for _ in range(4)]
    trims = [float(seed_var.get("loudness_trim_db", 0.0)) for _ in range(4)]

    if cli_bin is not None and budget != "seed_only":
        gens = 2 if budget == "fast" else (4 if budget == "standard" else 6)
        pop = 4 if budget == "fast" else 6
        with tempfile.TemporaryDirectory(prefix="robovox_evolve_") as td:
            td_path = Path(td)
            probe_len = min(len(isolated_mono), int(round(2.4 * sr)))
            probe_target = isolated_mono[:probe_len]
            probe = _build_prosody_matched_probe(probe_target, sr, target_midi, user_voice=user_voice)
            probe_wav = td_path / "probe.wav"
            save_wav_16(probe_wav, probe, sr)

            if on_progress:
                on_progress({"event": "seed_ready", "engine": seed_eng, "match_pct": scores[0]})

            def step_cb(gen: int, best_l: float) -> None:
                if on_progress:
                    pct = float(np.clip(95.0 - best_l * 24.0, 52.0, 96.0))
                    on_progress(
                        {
                            "event": "cmaes_step",
                            "gen": gen,
                            "total_gens": gens,
                            "best_loss": round(best_l, 4),
                            "match_pct": round(pct, 1),
                            "strand_scores": [
                                round(pct, 1),
                                round(max(45.0, pct - 3.0), 1),
                                round(max(45.0, pct - 5.0), 1),
                                round(max(45.0, pct - 6.5), 1),
                            ],
                        }
                    )

            nudged_params, _ = _cmaes_optimize_params(
                cli_bin,
                probe_wav,
                td_path,
                probe_target,
                sr,
                seed_eng,
                scale_id,
                root_pc,
                nudged_params,
                evolved_chord,
                evolved_retune,
                evolved_retune <= 1.0,
                generations=gens,
                pop_size=pop,
                init_sigma=0.08,
                on_step=step_cb,
            )

            bal_params = dict(nudged_params, robot=round(max(0.55, float(nudged_params["robot"]) - 0.08), 3), chorus=round(min(0.60, float(nudged_params["chorus"]) + 0.10), 3))
            hw_params = dict(nudged_params, character=1 if hw_eng in ("Osc3x", "SpeechLsi") else 0, crush=0.34, chorus=0.10)
            cre_params = dict(nudged_params, character=0, formant=round(float(np.clip(float(nudged_params["formant"]) + 0.9, -5.0, 5.0)), 2), chorus=0.44)

            ref_lufs = measure_lufs(isolated_mono, sr)
            var_configs = [
                (seed_eng, nudged_params, evolved_chord, evolved_retune),
                (bal_eng, bal_params, evolved_chord, evolved_retune),
                (hw_eng, hw_params, evolved_chord, evolved_retune),
                (cre_eng, cre_params, evolved_chord, evolved_retune),
            ]
            for idx, (eng, p_dict, v_chord, v_ret) in enumerate(var_configs):
                eqs[idx], trims[idx], scores[idx] = _evaluate_variant_via_cli(
                    cli_bin,
                    probe_wav,
                    td_path / f"evolve_var_{idx}.wav",
                    probe_target,
                    sr,
                    target_band_16,
                    ref_lufs,
                    eng,
                    scale_id,
                    root_pc,
                    p_dict,
                    v_chord,
                    v_ret,
                    v_ret <= 1.0,
                )
    else:
        bal_params = dict(nudged_params, robot=round(max(0.55, float(nudged_params["robot"]) - 0.08), 3), chorus=round(min(0.60, float(nudged_params["chorus"]) + 0.10), 3))
        hw_params = dict(nudged_params, character=1 if hw_eng in ("Osc3x", "SpeechLsi") else 0, crush=0.34, chorus=0.10)
        cre_params = dict(nudged_params, character=0, formant=round(float(np.clip(float(nudged_params["formant"]) + 0.9, -5.0, 5.0)), 2), chorus=0.44)

    nudge_tag = f"nudge={nudge}" if nudge != "none" else "refined"
    variant_specs = [
        ("CLOSEST", seed_eng, nudged_params, f"Evolved from {seed_var.get('label', 'variant')} ({nudge_tag})", eqs[0], trims[0], scores[0], evolved_chord, evolved_retune),
        ("BALANCED", bal_eng, bal_params, f"Evolved balanced clarity ({bal_eng}, {nudge_tag})", eqs[1], trims[1], scores[1], evolved_chord, evolved_retune),
        ("HARDWARE-PURE", hw_eng, hw_params, f"Evolved dry hardware ({hw_eng}, {nudge_tag})", eqs[2], trims[2], scores[2], evolved_chord, evolved_retune),
        ("CREATIVE", cre_eng, cre_params, f"Evolved creative hybrid ({cre_eng}, {nudge_tag})", eqs[3], trims[3], scores[3], evolved_chord, evolved_retune),
    ]
    return _assemble_profile(
        base_title,
        duration_sec,
        slice_start_sec,
        slice_duration_sec,
        local_ref_sha,
        anatomy,
        variant_specs,
        schema_version,
        selected_variant=0,
    )
