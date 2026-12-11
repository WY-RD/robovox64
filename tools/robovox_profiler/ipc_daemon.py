"""Stage P6: Out-of-process IPC daemon/worker streaming JSONL progress to JUCE 8 SongProfilerClient."""

from __future__ import annotations

import argparse
import json
from pathlib import Path
from typing import Any

import numpy as np

from .audio_io import cache_reference_slice, load_audio_any
from .forensic_disentangle import analyze_7axis_anatomy
from .hotspot_scanner import scan_song_hotspots
from .inverse_fit import VALID_NUDGES, evolve_seed_variant, fit_profile_variants
from .surgical_isolate import isolate_vocal_slice
from .voice_calibration import adapt_profile_to_user_voice, analyze_user_voice


def _emit(progress_path: Path | None, payload: dict[str, Any]) -> None:
    line = json.dumps(payload, ensure_ascii=False)
    print(line, flush=True)
    if progress_path is not None:
        progress_path.parent.mkdir(parents=True, exist_ok=True)
        with progress_path.open("a", encoding="utf-8") as fh:
            fh.write(line + "\n")


def run_scan(input_path: Path, progress_path: Path | None) -> int:
    _emit(progress_path, {"event": "stage", "stage": "P1", "progress": 0.15, "message": "Decoding audio..."})
    mono, _, sr = load_audio_any(input_path, target_sr=48000, max_duration_sec=600.0)
    _emit(progress_path, {"event": "stage", "stage": "P1", "progress": 0.65, "message": "Scanning robot hotspots..."})
    scan = scan_song_hotspots(mono, sr, n_waveform_bins=240)
    _emit(
        progress_path,
        {
            "event": "scan_ready",
            "progress": 1.0,
            "duration_sec": scan["duration_sec"],
            "waveform_peaks": scan["waveform_peaks"],
            "waveform_peaks_960": scan["waveform_peaks_960"],
            "hotspots": scan["hotspots"],
        },
    )
    return 0


def run_slice_preview(
    input_path: Path,
    progress_path: Path | None,
    start_sec: float | None,
    duration_sec: float | None,
    use_onnx: bool = False,
) -> int:
    _, stereo, sr = load_audio_any(input_path, target_sr=48000, max_duration_sec=600.0)
    total_dur = len(stereo) / float(sr)
    s_sec = float(np.clip(0.0 if start_sec is None else start_sec, 0.0, max(0.0, total_dur - 0.5)))
    d_sec = float(np.clip(min(4.0, total_dur) if duration_sec is None else duration_sec, 0.5, max(0.5, total_dur - s_sec)))

    iso_mono, raw_slice, iso_meta = isolate_vocal_slice(stereo, sr, s_sec, d_sec, deep_ml=False, use_onnx=use_onnx)
    _, ref_mix_path = cache_reference_slice(raw_slice, sr, target_lufs=-16.0)
    _, ref_stem_path = cache_reference_slice(iso_mono, sr, target_lufs=-16.0)

    _emit(
        progress_path,
        {
            "event": "slice_ready",
            "progress": 1.0,
            "ref_mix_path": str(ref_mix_path),
            "ref_stem_path": str(ref_stem_path),
            "slice_start_sec": round(s_sec, 3),
            "slice_duration_sec": round(d_sec, 3),
            "isolation_backend": iso_meta.get("backend", "dsp"),
        },
    )
    return 0


def run_profile(
    input_path: Path,
    output_path: Path,
    progress_path: Path | None,
    name: str | None,
    start_sec: float | None,
    duration_sec: float | None,
    budget: str,
    deep_ml: bool,
    engine_override: str | None,
    schema_version: int,
    evolve_profile_path: Path | None = None,
    evolve_variant: int = 0,
    nudge: str = "none",
    user_voice_path: Path | None = None,
    use_onnx: bool = True,
) -> int:
    _emit(progress_path, {"event": "stage", "stage": "P1", "progress": 0.08, "message": "Loading audio..."})
    mono, stereo, sr = load_audio_any(input_path, target_sr=48000, max_duration_sec=600.0)
    total_dur = len(mono) / float(sr)

    if start_sec is None or duration_sec is None:
        scan = scan_song_hotspots(mono, sr)
        if scan["hotspots"]:
            best = scan["hotspots"][0]
            s_sec = float(best["start_sec"]) if start_sec is None else start_sec
            d_sec = float(best["duration_sec"]) if duration_sec is None else duration_sec
        else:
            s_sec = 0.0 if start_sec is None else start_sec
            d_sec = min(4.0, total_dur) if duration_sec is None else duration_sec
    else:
        s_sec = float(start_sec)
        d_sec = float(duration_sec)

    _emit(progress_path, {"event": "stage", "stage": "P2", "progress": 0.25, "message": f"Isolating vocal slice ({s_sec:.1f}s)..."})
    iso_mono, raw_slice, iso_meta = isolate_vocal_slice(stereo, sr, s_sec, d_sec, deep_ml=deep_ml, use_onnx=use_onnx)

    _emit(progress_path, {"event": "stage", "stage": "P3", "progress": 0.42, "message": "7-axis forensic anatomy..."})
    anatomy = analyze_7axis_anatomy(iso_mono, sr)
    archetype = str(anatomy.get("archetype", "VOCODER"))

    ref_sha, ref_mix_path = cache_reference_slice(raw_slice, sr, target_lufs=-16.0)
    _, ref_stem_path = cache_reference_slice(iso_mono, sr, target_lufs=-16.0)
    base_title = name.strip() if name and name.strip() else input_path.stem.replace("_", " ").upper()

    def on_fit_progress(ev: dict[str, Any]) -> None:
        if ev.get("event") == "seed_ready":
            _emit(
                progress_path,
                {
                    "event": "seed_ready",
                    "progress": 0.52,
                    "match_pct": ev["match_pct"],
                    "engine": ev["engine"],
                    "archetype": archetype,
                },
            )
        elif ev.get("event") == "cmaes_step":
            frac = float(ev["gen"]) / max(1.0, float(ev["total_gens"]))
            _emit(
                progress_path,
                {
                    "event": "cmaes_step",
                    "progress": round(0.55 + 0.40 * frac, 3),
                    "gen": ev["gen"],
                    "match_pct": ev["match_pct"],
                    "strand_scores": ev.get("strand_scores", [ev["match_pct"], ev["match_pct"], ev["match_pct"], ev["match_pct"]]),
                    "archetype": archetype,
                    "message": f"CMA-ES SOT gen {ev['gen']}/{ev['total_gens']} ({ev['match_pct']:.0f}%)",
                },
            )

    if evolve_profile_path is not None:
        existing_profile = json.loads(evolve_profile_path.read_text(encoding="utf-8"))
        profile = evolve_seed_variant(
            existing_profile,
            evolve_variant,
            nudge,
            iso_mono,
            sr,
            anatomy,
            base_title,
            total_dur,
            s_sec,
            d_sec,
            ref_sha,
            budget=budget,
            schema_version=schema_version,
            user_voice=user_voice_path,
            on_progress=on_fit_progress,
        )
    else:
        profile = fit_profile_variants(
            iso_mono,
            sr,
            anatomy,
            base_title,
            total_dur,
            s_sec,
            d_sec,
            ref_sha,
            engine_override=engine_override,
            budget=budget,
            schema_version=schema_version,
            user_voice=user_voice_path,
            on_progress=on_fit_progress,
        )

    output_path.parent.mkdir(parents=True, exist_ok=True)
    output_path.write_text(json.dumps(profile, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")

    strand_scores = [round(float(v.get("match_score_pct", 70.0)), 1) for v in profile["variants"]]
    _emit(
        progress_path,
        {
            "event": "complete",
            "progress": 1.0,
            "profile_path": str(output_path),
            "ref_slice_path": str(ref_mix_path),
            "ref_mix_path": str(ref_mix_path),
            "ref_stem_path": str(ref_stem_path),
            "ref_cache_sha256": ref_sha,
            "isolation_backend": iso_meta.get("backend", "dsp"),
            "match_pct": strand_scores[0] if strand_scores else 75.0,
            "strand_scores": strand_scores,
            "archetype": archetype,
            "message": f"Ready: {profile['name']}",
        },
    )
    return 0


def run_calibrate_voice(
    input_path: Path,
    progress_path: Path | None,
    output_path: Path | None = None,
    adapt_profile_path: Path | None = None,
    cal_json_path: Path | None = None,
) -> int:
    _emit(progress_path, {"event": "stage", "stage": "CAL", "progress": 0.25, "message": "Analyzing user voice..."})
    adapted_profile_path: str | None = None
    if adapt_profile_path is not None:
        prof = json.loads(adapt_profile_path.read_text(encoding="utf-8"))
        target_out = output_path if output_path is not None else adapt_profile_path
        _, cal = adapt_profile_to_user_voice(prof, input_path, output_path=target_out)
        adapted_profile_path = str(target_out)
    else:
        cal = analyze_user_voice(input_path, target_sr=48000)

    if cal_json_path is not None:
        cal_json_path.parent.mkdir(parents=True, exist_ok=True)
        cal_json_path.write_text(json.dumps(cal, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")

    summary = (
        f"F0 {cal['user_f0_hz']:.1f} Hz ({cal['user_note']}), "
        f"formant {cal['recommended_formant_offset_st']:+.2f} st, "
        f"consonant {cal['recommended_consonant_offset']:+.3f}, "
        f"quality={'OK' if cal['quality_ok'] else 'LOW'}"
    )
    _emit(
        progress_path,
        {
            "event": "voice_calibrated",
            "progress": 1.0,
            "user_f0_hz": cal["user_f0_hz"],
            "user_midi": cal["user_midi"],
            "user_note": cal["user_note"],
            "formant_offset_st": cal["recommended_formant_offset_st"],
            "quality_ok": cal["quality_ok"],
            "adapted_profile_path": adapted_profile_path,
            "summary": summary,
        },
    )
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description="ROBOVOX-64 Out-of-Process Song Profiler IPC Worker")
    parser.add_argument("--mode", choices=["scan", "slice-preview", "profile", "calibrate-voice"], required=True)
    parser.add_argument("--input", required=True, type=Path)
    parser.add_argument("--output", type=Path, default=None)
    parser.add_argument("--progress-jsonl", type=Path, default=None)
    parser.add_argument("--name", default=None)
    parser.add_argument("--start-sec", type=float, default=None)
    parser.add_argument("--duration-sec", type=float, default=None)
    parser.add_argument("--budget", choices=["seed_only", "fast", "standard", "deep"], default="standard")
    parser.add_argument("--deep-ml", action="store_true")
    parser.add_argument("--onnx", action="store_true")
    parser.add_argument("--no-onnx", action="store_true")
    parser.add_argument("--engine", default=None)
    parser.add_argument("--schema-version", type=int, choices=[1, 2], default=2)
    parser.add_argument("--evolve-profile", type=Path, default=None)
    parser.add_argument("--evolve-variant", type=int, default=0)
    parser.add_argument("--nudge", choices=list(VALID_NUDGES), default="none")
    parser.add_argument("--user-voice", type=Path, default=None)
    parser.add_argument("--adapt-profile", type=Path, default=None)
    parser.add_argument("--cal-json", type=Path, default=None)
    args = parser.parse_args()

    try:
        if args.mode == "scan":
            return run_scan(args.input, args.progress_jsonl)
        if args.mode == "slice-preview":
            return run_slice_preview(
                args.input,
                args.progress_jsonl,
                args.start_sec,
                args.duration_sec,
                use_onnx=bool(args.onnx),
            )
        if args.mode == "calibrate-voice":
            return run_calibrate_voice(
                args.input,
                args.progress_jsonl,
                output_path=args.output,
                adapt_profile_path=args.adapt_profile,
                cal_json_path=args.cal_json,
            )
        if args.output is None:
            raise ValueError("--output is required in --mode profile")
        return run_profile(
            args.input,
            args.output,
            args.progress_jsonl,
            args.name,
            args.start_sec,
            args.duration_sec,
            args.budget,
            args.deep_ml,
            args.engine,
            args.schema_version,
            evolve_profile_path=args.evolve_profile,
            evolve_variant=args.evolve_variant,
            nudge=args.nudge,
            user_voice_path=args.user_voice,
            use_onnx=not bool(args.no_onnx),
        )
    except Exception as exc:
        _emit(args.progress_jsonl, {"event": "error", "message": str(exc)})
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
