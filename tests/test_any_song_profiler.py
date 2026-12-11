"""Pytest verification for ROBOVOX-64 v3.0 Mode 1 Any-Song Profiler (tools/robovox_profiler)."""

from __future__ import annotations

import json
import math
import subprocess
import sys
import time
import wave
from pathlib import Path

import numpy as np
import pytest

from tools.robovox_profiler import (
    adapt_profile_to_user_voice,
    analyze_7axis_anatomy,
    analyze_user_voice,
    cache_reference_slice,
    evaluate_4axis_gate,
    find_bundled_onnx_model,
    fit_profile_variants,
    is_onnx_available,
    isolate_vocal_slice,
    load_audio_any,
    measure_lufs,
    multi_resolution_sot_loss,
    normalize_to_lufs,
    save_wav_16,
    scan_song_hotspots,
    separate_vocals_onnx,
)
from tools.robovox_profiler.forensic_disentangle import _infer_scale_and_chord, _yin_f0_track_frames
from tools.robovox_profiler.hotspot_scanner import ARCHETYPES
from tools.robovox_profiler.inverse_fit import _build_prosody_matched_probe, evolve_seed_variant
from tools.robovox_profiler.ipc_daemon import run_profile, run_scan, run_slice_preview
from tools.robovox_profiler.onnx_separator import mdx_istft, mdx_stft


def _synth_robot_mix(sr: int = 48000, dur_sec: float = 5.0, voc_start: float = 1.0, voc_end: float = 3.5) -> np.ndarray:
    """Create a test mix: stereo synth pad + centered robot voice in [voc_start, voc_end]."""
    n = int(dur_sec * sr)
    t = np.arange(n, dtype=np.float32) / float(sr)
    pad_l = 0.08 * np.sin(2.0 * math.pi * 110.0 * t)
    pad_r = -0.08 * np.sin(2.0 * math.pi * 110.0 * t + 0.4)

    mid_t = 0.5 * (voc_start + voc_end)
    notes = np.where(t < mid_t, 220.0, 277.18)  # A3 -> C#4
    phase = np.cumsum(notes / float(sr))
    voc = 0.28 * (
        np.sin(2.0 * math.pi * phase)
        + 0.55 * np.sin(4.0 * math.pi * phase)
        + 0.35 * np.sin(6.0 * math.pi * phase)
    )
    env = np.where((t >= voc_start) & (t <= voc_end), 0.35 + 0.65 * np.abs(np.sin(math.pi * 4.0 * t)), 0.0)
    voc *= env
    return np.stack([pad_l + voc, pad_r + voc], axis=1).astype(np.float32)


def _write_stereo_wav(path: Path, stereo: np.ndarray, sr: int) -> None:
    pcm = (np.clip(stereo, -1.0, 1.0) * 32767.0).astype(np.int16)
    with wave.open(str(path), "wb") as wf:
        wf.setnchannels(2)
        wf.setsampwidth(2)
        wf.setframerate(sr)
        wf.writeframes(pcm.tobytes())


def test_lufs_normalization_and_ref_cache(tmp_path: Path, monkeypatch: pytest.MonkeyPatch) -> None:
    monkeypatch.setenv("ROBOVOX_REF_CACHE_DIR", str(tmp_path / "RefSlices"))
    sr = 48000
    t = np.arange(sr * 2, dtype=np.float32) / float(sr)
    tone = 0.12 * np.sin(2.0 * math.pi * 440.0 * t)
    norm = normalize_to_lufs(tone, sr, target_lufs=-16.0)
    lufs = measure_lufs(norm, sr)
    assert abs(lufs - (-16.0)) < 0.8

    sha, cached_wav = cache_reference_slice(tone, sr, target_lufs=-16.0)
    assert len(sha) == 24
    assert cached_wav.is_file()


def test_hotspot_scanner_and_surgical_isolation(tmp_path: Path) -> None:
    sr = 48000
    mix = _synth_robot_mix(sr=sr, dur_sec=7.0, voc_start=1.2, voc_end=4.7)
    mono = mix.mean(axis=1)
    scan = scan_song_hotspots(mono, sr, n_waveform_bins=240)
    assert len(scan["waveform_peaks"]) == 240
    assert len(scan["waveform_peaks_960"]) == 960
    assert len(scan["hotspots"]) >= 1
    top = scan["hotspots"][0]
    assert top["start_sec"] >= 0.6 and top["end_sec"] <= 5.4
    assert 1.8 <= top["duration_sec"] <= 6.0
    assert top["duration_sec"] > 2.6  # Adaptive phrase window beyond old fixed 2.5s
    assert top["archetype"] in ARCHETYPES

    iso, raw_slice, meta = isolate_vocal_slice(mix, sr, top["start_sec"], top["duration_sec"], deep_ml=False, use_onnx=False)
    assert len(iso) == len(raw_slice)
    assert meta["backend"] == "deterministic_refusion_dsp"
    anatomy = analyze_7axis_anatomy(iso, sr)
    assert len(anatomy["target_band_env_16_db"]) == 16
    assert 0 <= anatomy["root_pc"] < 12
    assert anatomy["archetype"] in ARCHETYPES
    assert isinstance(anatomy["ear_hints"], list) and len(anatomy["ear_hints"]) >= 1


def test_surgical_isolate_sub115_kick_suppression_and_comodulation() -> None:
    sr = 48000
    dur = 2.5
    n = int(dur * sr)
    t = np.arange(n, dtype=np.float32) / float(sr)

    # 60 Hz sub-bass / kick + 440 Hz speech-comodulated (4 Hz) vocal harmonic
    sub_bass = 0.45 * np.sin(2.0 * math.pi * 60.0 * t)
    env_4hz = 0.25 + 0.75 * np.abs(np.sin(math.pi * 4.0 * t))
    vocal_harm = 0.25 * env_4hz * (
        np.sin(2.0 * math.pi * 440.0 * t)
        + 0.6 * np.sin(2.0 * math.pi * 1320.0 * t)
        + 0.4 * np.sin(2.0 * math.pi * 2200.0 * t)
    )
    mono_in = (sub_bass + vocal_harm).astype(np.float32)
    stereo_in = np.stack([mono_in, mono_in], axis=1)

    iso, _, meta = isolate_vocal_slice(stereo_in, sr, 0.0, dur, deep_ml=False, use_onnx=False)
    assert meta["mean_comodulation"] > 0.1

    freqs = np.fft.rfftfreq(len(iso), d=1.0 / sr)
    mag_in = np.abs(np.fft.rfft(mono_in))
    mag_out = np.abs(np.fft.rfft(iso))
    sub_in = float(np.sum(mag_in[freqs < 115.0] ** 2))
    sub_out = float(np.sum(mag_out[freqs < 115.0] ** 2))
    harm_in = float(np.sum(mag_in[(freqs >= 400.0) & (freqs <= 2500.0)] ** 2))
    harm_out = float(np.sum(mag_out[(freqs >= 400.0) & (freqs <= 2500.0)] ** 2))

    # <115 Hz sub-bass/kick is strongly suppressed relative to comodulated vocal harmonics
    assert sub_out < 0.15 * sub_in
    assert harm_out > 0.45 * harm_in


def test_forensic_polyphony_sawtooth_vs_triad() -> None:
    sr = 48000
    dur = 2.0
    t = np.arange(int(dur * sr), dtype=np.float64) / float(sr)

    # Bright monophonic sawtooth (14 harmonics at k * 220 Hz) -> must be Off
    saw = np.zeros_like(t)
    for k in range(1, 15):
        saw += (1.0 / float(k)) * np.sin(2.0 * math.pi * (220.0 * k) * t)
    saw = (0.3 * saw / np.max(np.abs(saw))).astype(np.float32)

    starts_s, f0s_s, _ = _yin_f0_track_frames(saw, sr)
    info_saw = _infer_scale_and_chord(f0s_s, saw, sr, frame_starts=starts_s)
    assert info_saw["polyphony_ratio"] < 0.15
    assert info_saw["auto_chord_mode"] == "Off"

    # Real A-major triad (220 + 277.18 + 329.63 Hz with harmonics) -> must trigger DiatonicTriad or Lush7th
    triad = np.zeros_like(t)
    for f_note in (220.0, 277.18, 329.63):
        for k in range(1, 5):
            triad += (1.0 / float(k)) * np.sin(2.0 * math.pi * (f_note * k) * t)
    triad = (0.3 * triad / np.max(np.abs(triad))).astype(np.float32)

    starts_t, f0s_t, _ = _yin_f0_track_frames(triad, sr)
    info_triad = _infer_scale_and_chord(f0s_t, triad, sr, frame_starts=starts_t)
    assert info_triad["polyphony_ratio"] > 0.22
    assert info_triad["auto_chord_mode"] in ("DiatonicTriad", "Lush7th")


def test_sot_loss_monotonic_pitch_shift() -> None:
    sr = 16000
    t = np.arange(sr, dtype=np.float64) / float(sr)
    ref = np.sin(2.0 * math.pi * 220.0 * t) + 0.5 * np.sin(2.0 * math.pi * 440.0 * t)
    near = np.sin(2.0 * math.pi * 260.0 * t) + 0.5 * np.sin(2.0 * math.pi * 520.0 * t)
    far = np.sin(2.0 * math.pi * 660.0 * t) + 0.5 * np.sin(2.0 * math.pi * 1320.0 * t)
    l_same = multi_resolution_sot_loss(ref, ref, sr)
    l_near = multi_resolution_sot_loss(ref, near, sr)
    l_far = multi_resolution_sot_loss(ref, far, sr)
    assert l_same < l_near < l_far


def test_prosody_matched_probe_and_user_voice(tmp_path: Path) -> None:
    sr = 48000
    mix = _synth_robot_mix(sr=sr, dur_sec=2.0, voc_start=0.2, voc_end=1.8)
    iso = mix.mean(axis=1)
    probe = _build_prosody_matched_probe(iso, sr, target_midi=57.0)
    assert len(probe) == len(iso)
    assert float(np.max(np.abs(probe))) > 0.05

    # User voice override
    uv_wav = tmp_path / "user_voice.wav"
    t = np.arange(sr, dtype=np.float32) / float(sr)
    uv_stereo = np.stack([0.2 * np.sin(2.0 * math.pi * 196.0 * t)] * 2, axis=1)
    _write_stereo_wav(uv_wav, uv_stereo, sr)
    probe_uv = _build_prosody_matched_probe(iso, sr, target_midi=57.0, user_voice=uv_wav)
    assert len(probe_uv) == len(iso)
    assert float(np.sqrt(np.mean(probe_uv * probe_uv))) > 0.05


def test_ipc_scan_slice_preview_and_evolve_v2(tmp_path: Path, monkeypatch: pytest.MonkeyPatch) -> None:
    monkeypatch.setenv("ROBOVOX_REF_CACHE_DIR", str(tmp_path / "RefSlices"))
    sr = 48000
    mix = _synth_robot_mix(sr=sr, dur_sec=4.0, voc_start=0.8, voc_end=3.2)
    wav_in = tmp_path / "song.wav"
    _write_stereo_wav(wav_in, mix, sr)

    # 1. Scan mode: 240 + 960 peaks + archetype
    scan_jsonl = tmp_path / "scan.jsonl"
    assert run_scan(wav_in, scan_jsonl) == 0
    scan_events = [json.loads(line) for line in scan_jsonl.read_text(encoding="utf-8").splitlines() if line.strip()]
    assert scan_events[-1]["event"] == "scan_ready"
    assert len(scan_events[-1]["waveform_peaks"]) == 240
    assert len(scan_events[-1]["waveform_peaks_960"]) == 960
    assert scan_events[-1]["hotspots"][0]["archetype"] in ARCHETYPES

    # 2. Slice-preview mode (<0.5s, caches both ref_mix_path and ref_stem_path at -16 LUFS)
    preview_jsonl = tmp_path / "preview.jsonl"
    t0 = time.monotonic()
    rc_prev = run_slice_preview(wav_in, preview_jsonl, start_sec=0.8, duration_sec=2.2)
    elapsed = time.monotonic() - t0
    assert rc_prev == 0
    assert elapsed < 2.0  # Well under 0.5s in practice (2.0s generous CI guard)
    prev_ev = json.loads(preview_jsonl.read_text(encoding="utf-8").strip().splitlines()[-1])
    assert prev_ev["event"] == "slice_ready"
    assert Path(prev_ev["ref_mix_path"]).is_file()
    assert Path(prev_ev["ref_stem_path"]).is_file()

    # 3. Profile mode: all 4 variants rendered & evaluated + strand_scores/archetype in events
    prof_out = tmp_path / "song.rvxprofile.json"
    prof_jsonl = tmp_path / "prof.jsonl"
    rc = run_profile(
        input_path=wav_in,
        output_path=prof_out,
        progress_path=prof_jsonl,
        name="TEST SONG",
        start_sec=0.8,
        duration_sec=2.2,
        budget="fast",
        deep_ml=False,
        engine_override=None,
        schema_version=2,
    )
    assert rc == 0
    prof = json.loads(prof_out.read_text(encoding="utf-8"))
    assert prof["schema_version"] == 2
    assert len(prof["variants"]) == 4
    for v in prof["variants"]:
        assert len(v["residual_eq_16_db"]) == 16
        assert all(-4.5 <= x <= 4.5 for x in v["residual_eq_16_db"])
        assert len(v["target_band_env_16_db"]) == 16
        assert v["rationale"]["archetype"] in ARCHETYPES
        assert len(v["rationale"]["ear_hints"]) >= 1

    prof_events = [json.loads(line) for line in prof_jsonl.read_text(encoding="utf-8").splitlines() if line.strip()]
    complete_ev = prof_events[-1]
    assert complete_ev["event"] == "complete"
    assert len(complete_ev["strand_scores"]) == 4
    assert Path(complete_ev["ref_mix_path"]).is_file()
    assert Path(complete_ev["ref_stem_path"]).is_file()
    assert complete_ev["archetype"] in ARCHETYPES
    assert Path(tmp_path / "RefSlices" / f"{prof['local_ref_cache_sha256']}.wav").is_file()

    # 4. Evolve mode (--evolve-profile --evolve-variant 1 --nudge more_chord)
    evolved_out = tmp_path / "song_evolved.rvxprofile.json"
    evolved_jsonl = tmp_path / "evolved.jsonl"
    rc_evo = run_profile(
        input_path=wav_in,
        output_path=evolved_out,
        progress_path=evolved_jsonl,
        name="TEST SONG EVOLVED",
        start_sec=0.8,
        duration_sec=2.2,
        budget="fast",
        deep_ml=False,
        engine_override=None,
        schema_version=2,
        evolve_profile_path=prof_out,
        evolve_variant=1,
        nudge="more_chord",
    )
    assert rc_evo == 0
    evolved = json.loads(evolved_out.read_text(encoding="utf-8"))
    assert len(evolved["variants"]) == 4
    assert evolved["variants"][0]["auto_chord_mode"] in ("DiatonicTriad", "Lush7th")

    # 5. Negative control check: flat white noise must fail 4-axis gate
    rng = np.random.default_rng(0)
    noise = rng.normal(0.0, 0.2, size=sr).astype(np.float32)
    anatomy = analyze_7axis_anatomy(mix.mean(axis=1), sr)
    gate_noise = evaluate_4axis_gate(mix.mean(axis=1)[:sr], noise, sr, anatomy)
    assert not gate_noise["passed"]


def test_mdx_stft_istft_identity_snr() -> None:
    sr = 44100
    n = int(2.5 * sr)
    t = np.arange(n, dtype=np.float32) / float(sr)
    rng = np.random.default_rng(42)
    l_ch = 0.25 * np.sin(2.0 * math.pi * 220.0 * t) + 0.05 * rng.normal(size=n).astype(np.float32)
    r_ch = 0.25 * np.sin(2.0 * math.pi * 330.0 * t) + 0.05 * rng.normal(size=n).astype(np.float32)
    stereo = np.stack([l_ch, r_ch], axis=1)

    spec = mdx_stft(stereo)
    recon = mdx_istft(spec, orig_len=n)
    assert recon.shape == stereo.shape

    sig_pow = float(np.sum(stereo.astype(np.float64) ** 2))
    err_pow = float(np.sum((stereo.astype(np.float64) - recon.astype(np.float64)) ** 2))
    snr_db = 10.0 * math.log10(sig_pow / max(err_pow, 1e-18))
    assert snr_db > 60.0


def test_onnx_voc_ft_real_separation_and_isolation() -> None:
    model_path = find_bundled_onnx_model()
    if model_path is None or not is_onnx_available(model_path):
        pytest.skip("UVR-MDX-NET-Voc_FT.onnx not available")

    sr = 48000
    mix = _synth_robot_mix(sr=sr, dur_sec=3.0, voc_start=0.5, voc_end=2.5)
    vocals, other, meta = separate_vocals_onnx(mix, sr, model_path=model_path)
    assert vocals.shape == mix.shape
    assert other.shape == mix.shape
    assert meta["backend"] == "onnx_mdx_voc_ft"
    assert meta["n_chunks"] == 1
    assert "CPUExecutionProvider" in meta["providers"]

    iso, raw_slice, iso_meta = isolate_vocal_slice(mix, sr, 0.5, 2.0, deep_ml=False, use_onnx=True)
    assert len(iso) == len(raw_slice)
    assert iso_meta["backend"] == "onnx_mdx_voc_ft_refusion"
    assert Path(iso_meta["model"]).is_file()


def test_voice_calibration_analysis_adaptation_and_ipc(tmp_path: Path, monkeypatch: pytest.MonkeyPatch) -> None:
    monkeypatch.setenv("ROBOVOX_REF_CACHE_DIR", str(tmp_path / "RefSlices"))
    sr = 48000

    # Synthetic voiced user recording (A3 = 220 Hz with harmonics + sibilance)
    dur = 1.5
    t = np.arange(int(dur * sr), dtype=np.float32) / float(sr)
    voice = 0.20 * (
        np.sin(2.0 * math.pi * 220.0 * t)
        + 0.5 * np.sin(2.0 * math.pi * 440.0 * t)
        + 0.3 * np.sin(2.0 * math.pi * 880.0 * t)
    )
    voice_wav = tmp_path / "user_voice.wav"
    _write_stereo_wav(voice_wav, np.stack([voice, voice], axis=1), sr)

    cal = analyze_user_voice(voice_wav, target_sr=sr)
    assert cal["quality_ok"] is True
    assert 205.0 <= cal["user_f0_hz"] <= 235.0
    assert 55.0 <= cal["user_midi"] <= 59.0
    assert cal["user_note"].startswith("A")
    assert cal["user_centroid_hz"] > 100.0
    assert 0.0 <= cal["user_hf_ratio"] <= 1.0
    assert len(cal["user_band_env_16_db"]) == 16
    assert -3.0 <= cal["recommended_formant_offset_st"] <= 3.0
    assert -0.12 <= cal["recommended_consonant_offset"] <= 0.15
    assert cal["signal_rms_db"] > -42.0

    # Low-level / too-short voice fails quality_ok
    quiet_wav = tmp_path / "quiet_short.wav"
    _write_stereo_wav(quiet_wav, np.zeros((int(0.3 * sr), 2), dtype=np.float32), sr)
    cal_bad = analyze_user_voice(quiet_wav, target_sr=sr)
    assert cal_bad["quality_ok"] is False

    # Build a base profile and adapt it
    mix = _synth_robot_mix(sr=sr, dur_sec=3.0, voc_start=0.5, voc_end=2.5)
    anatomy = analyze_7axis_anatomy(mix.mean(axis=1), sr)
    prof = fit_profile_variants(
        mix.mean(axis=1),
        sr,
        anatomy,
        "CAL TEST",
        3.0,
        0.5,
        2.0,
        "0" * 24,
        budget="seed_only",
        schema_version=2,
    )
    prof_path = tmp_path / "base.rvxprofile.json"
    prof_path.write_text(json.dumps(prof, indent=2), encoding="utf-8")

    adapted_path = tmp_path / "adapted.rvxprofile.json"
    adapted, cal_ret = adapt_profile_to_user_voice(prof, voice_wav, output_path=adapted_path)
    assert adapted_path.is_file()
    assert cal_ret["quality_ok"] is True
    for v in adapted["variants"]:
        assert -5.0 <= v["params"]["formant"] <= 5.0
        assert 0.10 <= v["params"]["consonant"] <= 0.65
        assert all(-4.5 <= x <= 4.5 for x in v["residual_eq_16_db"])
        assert -10.0 <= v["loudness_trim_db"] <= 10.0
        assert any("Voice-calibrated:" in h for h in v["rationale"]["ear_hints"])

    # IPC CLI --mode calibrate-voice
    ipc_adapted = tmp_path / "ipc_adapted.rvxprofile.json"
    cal_json = tmp_path / "cal_out.json"
    progress_jsonl = tmp_path / "cal_progress.jsonl"
    cmd = [
        sys.executable,
        "-m",
        "tools.robovox_profiler.ipc_daemon",
        "--mode",
        "calibrate-voice",
        "--input",
        str(voice_wav),
        "--adapt-profile",
        str(prof_path),
        "--output",
        str(ipc_adapted),
        "--cal-json",
        str(cal_json),
        "--progress-jsonl",
        str(progress_jsonl),
    ]
    res = subprocess.run(cmd, check=True, capture_output=True, text=True, timeout=60)
    assert res.returncode == 0
    assert ipc_adapted.is_file()
    assert cal_json.is_file()
    events = [json.loads(line) for line in progress_jsonl.read_text(encoding="utf-8").splitlines() if line.strip()]
    ev = events[-1]
    assert ev["event"] == "voice_calibrated"
    assert ev["progress"] == 1.0
    assert ev["quality_ok"] is True
    assert ev["adapted_profile_path"] == str(ipc_adapted)
    assert "F0" in ev["summary"]
