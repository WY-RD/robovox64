"""ROBOVOX-64 v3.0 Mode 1 Unified Any-Song Profiler & SOT/CMA-ES Inverse Fitting Suite."""

from .audio_io import (
    cache_reference_slice,
    load_audio_any,
    measure_lufs,
    normalize_to_lufs,
    ref_cache_dir,
    save_wav_16,
)
from .forensic_disentangle import analyze_7axis_anatomy
from .hotspot_scanner import scan_song_hotspots
from .inverse_fit import fit_profile_variants
from .onnx_separator import find_bundled_onnx_model, is_onnx_available, separate_vocals_onnx
from .sot_loss import multi_resolution_sot_loss
from .surgical_isolate import isolate_vocal_slice
from .verify_gate import evaluate_4axis_gate
from .voice_calibration import adapt_profile_to_user_voice, analyze_user_voice

__all__ = [
    "adapt_profile_to_user_voice",
    "analyze_7axis_anatomy",
    "analyze_user_voice",
    "cache_reference_slice",
    "evaluate_4axis_gate",
    "find_bundled_onnx_model",
    "fit_profile_variants",
    "is_onnx_available",
    "isolate_vocal_slice",
    "load_audio_any",
    "measure_lufs",
    "multi_resolution_sot_loss",
    "normalize_to_lufs",
    "ref_cache_dir",
    "save_wav_16",
    "scan_song_hotspots",
    "separate_vocals_onnx",
]
