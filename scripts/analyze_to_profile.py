#!/usr/bin/env python3
"""ROBOVOX-64 Mode 1 Analyzer CLI: analyze any reference song/WAV into a 4-variant .rvxprofile.json."""

from __future__ import annotations

import argparse
import sys
from pathlib import Path

PROJECT_ROOT = Path(__file__).resolve().parent.parent
if str(PROJECT_ROOT) not in sys.path:
    sys.path.insert(0, str(PROJECT_ROOT))

from tools.robovox_profiler.ipc_daemon import run_profile  # noqa: E402
from tools.robovox_profiler.inverse_fit import ENGINE_TO_CARRIER_INDEX  # noqa: E402


def main() -> int:
    parser = argparse.ArgumentParser(description="Analyze a reference song or WAV into a 4-variant ROBOVOX-64 .rvxprofile.json")
    parser.add_argument("--input", required=True, type=Path, help="Input audio file (.wav, .mp3, .flac, .m4a, .aiff)")
    parser.add_argument("--output", required=True, type=Path, help="Output .rvxprofile.json path")
    parser.add_argument("--name", default=None, help="Optional user preset display name")
    parser.add_argument("--engine", default=None, choices=list(ENGINE_TO_CARRIER_INDEX.keys()), help="Optional primary engine override")
    parser.add_argument("--start-sec", type=float, default=None, help="Optional slice start time in seconds")
    parser.add_argument("--duration-sec", type=float, default=None, help="Optional slice duration in seconds (2..8s)")
    parser.add_argument("--budget", choices=["seed_only", "fast", "standard", "deep"], default="fast", help="CMA-ES optimization budget")
    parser.add_argument("--deep-ml", action="store_true", help="Enable neural BS-RoFormer isolation when available")
    parser.add_argument("--schema-version", type=int, choices=[1, 2], default=2, help="Output .rvxprofile.json schema version")
    args = parser.parse_args()

    return run_profile(
        input_path=args.input,
        output_path=args.output,
        progress_path=None,
        name=args.name,
        start_sec=args.start_sec,
        duration_sec=args.duration_sec,
        budget=args.budget,
        deep_ml=args.deep_ml,
        engine_override=args.engine,
        schema_version=args.schema_version,
    )


if __name__ == "__main__":
    raise SystemExit(main())
