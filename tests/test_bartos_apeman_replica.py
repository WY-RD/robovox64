"""
Verification test for Karl Bartos 'Electronic Apeman' Master Showcase WAV.
Ensures zero-clipping, format compliance, loudness normalization, and musical integrity.
"""

import os
import numpy as np
import scipy.io.wavfile as wavfile
import pytest

MASTER_WAV = "demo_audio/karl_bartos_electronic_apeman_master_showcase.wav"
TARGET_SR = 48000
MAX_PEAK_DB = -1.5
MIN_RMS_DB = -22.0
MAX_RMS_DB = -16.0

def test_file_exists_and_format():
    assert os.path.exists(MASTER_WAV), f"Master WAV not found: {MASTER_WAV}"
    sr, data = wavfile.read(MASTER_WAV)
    assert sr == TARGET_SR, f"Expected {TARGET_SR} Hz, got {sr} Hz"
    assert data.dtype == np.int16, f"Expected int16, got {data.dtype}"
    assert data.ndim == 2, f"Expected stereo, got shape {data.shape}"
    assert data.shape[1] == 2, "Expected 2 audio channels"
    dur = len(data) / sr
    assert 80.0 <= dur <= 100.0, f"Expected ~90s duration, got {dur:.2f}s"

def test_no_clipping_and_proper_loudness():
    sr, data = wavfile.read(MASTER_WAV)
    data_float = data.astype(np.float32) / 32768.0
    
    # Peak verification
    peak = np.max(np.abs(data_float))
    peak_db = 20.0 * np.log10(peak + 1e-12)
    assert peak_db <= MAX_PEAK_DB + 0.05, f"Peak {peak_db:.2f} dBFS exceeds ceiling {MAX_PEAK_DB} dBFS"
    
    # RMS verification
    rms = np.sqrt(np.mean(data_float**2))
    rms_db = 20.0 * np.log10(rms + 1e-12)
    assert MIN_RMS_DB <= rms_db <= MAX_RMS_DB, f"Overall RMS {rms_db:.2f} dBFS out of bounds [{MIN_RMS_DB}, {MAX_RMS_DB}]"

def test_harmonic_energy_presence():
    sr, data = wavfile.read(MASTER_WAV)
    data_float = np.mean(data.astype(np.float32) / 32768.0, axis=1)
    
    # FFT spectrum analysis over active speech & music
    fft = np.abs(np.fft.rfft(data_float))
    freqs = np.fft.rfftfreq(len(data_float), 1.0 / sr)
    
    # Sub-chest and bass energy (80 Hz - 300 Hz)
    bass_idx = np.where((freqs >= 80) & (freqs <= 300))[0]
    bass_energy = np.sum(fft[bass_idx]**2)
    
    # Mid vocoder resonance (300 Hz - 3500 Hz)
    mid_idx = np.where((freqs >= 300) & (freqs <= 3500))[0]
    mid_energy = np.sum(fft[mid_idx]**2)
    
    # High clarity sibilants (3500 Hz - 10000 Hz)
    high_idx = np.where((freqs >= 3500) & (freqs <= 10000))[0]
    high_energy = np.sum(fft[high_idx]**2)
    
    assert bass_energy > 0, "No bass energy detected"
    assert mid_energy > 0, "No mid energy detected"
    assert high_energy > 0, "No high energy detected"
    assert mid_energy > high_energy * 0.5, "Expected strong vocoder formant resonance in mid band"
