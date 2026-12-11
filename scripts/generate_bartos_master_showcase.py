#!/usr/bin/env python3
"""
Generate Master Showcase WAV for ROBOVOX-64 Preset 02 (Electronic Apeman)
Fully replicating Karl Bartos's pitch modulation and 126 BPM rhythm.

Features:
1. Exact syllable timing: "E-" (16th), "-lec-" (16th), "-tro-" (16th), "-nic" (16th), "Ape" (8th), "man" (sustained).
2. Exact D-minor pitch melody: D3 -> F3 -> G3 -> A3 -> F3 -> D3 (and 4-bar harmonic variations).
3. 3-Part Showcase in ONE single WAV file:
   - Part 1: Explanatory Narration (Kyoko)
   - Part 2: Isolated Dry Robot Vocoder (Preset 02) 4-Bar Phrase
   - Part 3: In-Context Electro Production Mix (126 BPM Minimal Synth Bass + Electro Beats)
4. Studio Loudness Normalization: Target RMS -18.0 dBFS, Peak <= -1.5 dBFS per segment.
Zero speaker playback, zero clipping.
"""

import os
import subprocess
import tempfile
import warnings
import numpy as np
import scipy.io.wavfile as wavfile
from scipy import signal

SR = 48000
BPM = 126.0
BEAT_S = 60.0 / BPM
SIXTEENTH_S = BEAT_S / 4.0
EIGHTH_S = BEAT_S / 2.0
BAR_S = BEAT_S * 4.0

TARGET_RMS_DB = -18.0
MAX_PEAK_DB = -1.5

def db_to_lin(db):
    return 10.0 ** (db / 20.0)

def lin_to_db(lin):
    return 20.0 * np.log10(max(lin, 1e-12))

def normalize_loudness(audio, target_rms_db=TARGET_RMS_DB, max_peak_db=MAX_PEAK_DB):
    rms = np.sqrt(np.mean(audio**2))
    peak = np.max(np.abs(audio))
    if peak <= 0 or rms <= 0:
        return audio

    current_rms_db = lin_to_db(rms)
    gain_db = target_rms_db - current_rms_db
    gained_peak_db = lin_to_db(peak) + gain_db

    if gained_peak_db > max_peak_db:
        gain_db -= (gained_peak_db - max_peak_db)

    gain_lin = db_to_lin(gain_db)
    return audio * gain_lin

def synthesize_speech(text, voice="Kyoko", rate=185):
    with tempfile.NamedTemporaryFile(suffix=".aiff", delete=False) as f_aiff:
        aiff_path = f_aiff.name
    with tempfile.NamedTemporaryFile(suffix=".wav", delete=False) as f_wav:
        wav_path = f_wav.name

    subprocess.run(["say", "-v", voice, "-r", str(rate), text, "-o", aiff_path], check=True)
    subprocess.run(["afconvert", "-f", "WAVE", "-d", "LEI16@48000", aiff_path, wav_path], check=True)
    os.remove(aiff_path)

    with warnings.catch_warnings():
        warnings.simplefilter("ignore")
        _, data = wavfile.read(wav_path)
    os.remove(wav_path)
    audio = data.astype(np.float32) / 32768.0
    if audio.ndim == 1:
        audio = np.column_stack([audio, audio])
    return normalize_loudness(audio, target_rms_db=TARGET_RMS_DB, max_peak_db=MAX_PEAK_DB)

def _select_showcase_voice():
    res = subprocess.run(["say", "-v", "?"], capture_output=True, text=True, check=False)
    for line in res.stdout.splitlines():
        if line.startswith("Daniel "):
            return "Daniel"
    return "Samantha"


def _synth_phrase_48k(text, voice, rate):
    with tempfile.NamedTemporaryFile(suffix=".aiff", delete=False) as f_aiff:
        aiff_path = f_aiff.name
    with tempfile.NamedTemporaryFile(suffix=".wav", delete=False) as f_wav:
        wav_path = f_wav.name

    subprocess.run(["say", "-v", voice, "-r", str(rate), text, "-o", aiff_path], check=True)
    subprocess.run(["afconvert", "-f", "WAVE", "-d", "LEI16@48000", aiff_path, wav_path], check=True)
    os.remove(aiff_path)

    with warnings.catch_warnings():
        warnings.simplefilter("ignore")
        _, data = wavfile.read(wav_path)
    os.remove(wav_path)
    raw = data.astype(np.float32) / 32768.0
    if raw.ndim > 1:
        raw = np.mean(raw, axis=1)

    env = np.abs(raw)
    thresh = np.max(env) * 0.025
    idx = np.where(env > thresh)[0]
    if len(idx) > 0:
        pad = int(0.004 * SR)
        lo = max(0, int(idx[0]) - pad)
        hi = min(len(raw), int(idx[-1]) + pad)
        return raw[lo:hi]
    return raw


def get_syllable(text, voice=None, rate=220):
    chosen_voice = voice if voice is not None else _select_showcase_voice()
    return _synth_phrase_48k(text, chosen_voice, rate)


def _phase_vocoder_stretch(x, target_len, nperseg=512, noverlap=384):
    target_len = max(1, int(target_len))
    if len(x) < nperseg:
        out = np.zeros(target_len, dtype=np.float32)
        copy_n = min(len(x), target_len)
        out[:copy_n] = x[:copy_n]
        return out
    if abs(len(x) - target_len) <= 16:
        out = np.zeros(target_len, dtype=np.float32)
        copy_n = min(len(x), target_len)
        out[:copy_n] = x[:copy_n]
        return out

    hop = nperseg - noverlap
    _, _, Zxx = signal.stft(x, fs=SR, nperseg=nperseg, noverlap=noverlap, window="hann")
    n_freqs, n_frames = Zxx.shape
    if n_frames < 2:
        out = np.zeros(target_len, dtype=np.float32)
        copy_n = min(len(x), target_len)
        out[:copy_n] = x[:copy_n]
        return out

    m_frames = max(2, int(round(target_len / hop)) + 1)
    t_steps = np.linspace(0.0, float(n_frames - 2), m_frames)
    omega = 2.0 * np.pi * np.arange(n_freqs) * hop / float(nperseg)
    phase_acc = np.angle(Zxx[:, 0]).copy()
    Z_out = np.empty((n_freqs, m_frames), dtype=np.complex64)
    Z_out[:, 0] = np.abs(Zxx[:, 0]) * np.exp(1j * phase_acc)

    for k in range(1, m_frames):
        t = t_steps[k]
        i0 = int(np.floor(t))
        frac = t - i0
        i1 = min(i0 + 1, n_frames - 1)
        mag = (1.0 - frac) * np.abs(Zxx[:, i0]) + frac * np.abs(Zxx[:, i1])
        dphi = np.angle(Zxx[:, i1]) - np.angle(Zxx[:, i0]) - omega
        dphi = np.angle(np.exp(1j * dphi))
        phase_acc = phase_acc + omega + dphi
        Z_out[:, k] = mag * np.exp(1j * phase_acc)

    _, y = signal.istft(Z_out, fs=SR, nperseg=nperseg, noverlap=noverlap, window="hann")
    y = np.real(y).astype(np.float32)
    out = np.zeros(target_len, dtype=np.float32)
    copy_n = min(len(y), target_len)
    out[:copy_n] = y[:copy_n]
    return out


def _segment_four_syllables(word_audio):
    hop = int(0.004 * SR)
    win = int(0.016 * SR)
    n_frames = max(4, (len(word_audio) - win) // hop + 1)
    rms = np.zeros(n_frames, dtype=np.float32)
    centroid = np.zeros(n_frames, dtype=np.float32)
    freqs = np.fft.rfftfreq(win, 1.0 / SR)
    hann = np.hanning(win).astype(np.float32)
    for idx_f in range(n_frames):
        s0 = idx_f * hop
        frame = word_audio[s0:s0 + win]
        if len(frame) < win:
            frame = np.pad(frame, (0, win - len(frame)))
        rms[idx_f] = float(np.sqrt(np.mean(frame ** 2) + 1e-12))
        mag = np.abs(np.fft.rfft(frame * hann))
        centroid[idx_f] = float(np.sum(freqs * mag) / (np.sum(mag) + 1e-9))

    # Score boundary valleys: low RMS favored while avoiding pure consonant peaks
    score = rms / (np.max(rms) + 1e-9) + 0.12 * (centroid / (SR * 0.25))
    cuts = [0]
    for lo_frac, hi_frac in ((0.16, 0.30), (0.40, 0.56), (0.64, 0.80)):
        f_lo = max(1, int(lo_frac * n_frames))
        f_hi = max(f_lo + 1, min(n_frames - 1, int(hi_frac * n_frames)))
        best_f = f_lo + int(np.argmin(score[f_lo:f_hi]))
        cuts.append(min(len(word_audio) - 1, best_f * hop))
    cuts.append(len(word_audio))
    return [word_audio[cuts[i]:cuts[i + 1]] for i in range(4)]


def build_quantized_modulator():
    voice = _select_showcase_voice()
    electronic = _synth_phrase_48k("Electronic", voice, rate=185)
    s1, s2, s3, s4 = _segment_four_syllables(electronic)
    s5 = _synth_phrase_48k("Ape", voice, rate=175)
    s6 = _synth_phrase_48k("man", voice, rate=170)

    out = np.zeros(int(BAR_S * SR), dtype=np.float32)
    gate_samples = int(0.008 * SR)  # 8 ms micro-gate raised-cosine fades
    preroll_s = 0.010               # 10 ms consonant pre-roll so vowel nucleus locks to grid

    # Align each co-articulated syllable + consonant pre-roll onto 126 BPM steps
    events = [
        (0.0 * SIXTEENTH_S, s1, SIXTEENTH_S * 0.96, 0.0),
        (1.0 * SIXTEENTH_S, s2, SIXTEENTH_S * 0.96, preroll_s),
        (2.0 * SIXTEENTH_S, s3, SIXTEENTH_S * 0.96, preroll_s),
        (3.0 * SIXTEENTH_S, s4, SIXTEENTH_S * 0.96, preroll_s),
        (4.0 * SIXTEENTH_S, s5, EIGHTH_S * 0.94, 0.006),
        (6.0 * SIXTEENTH_S, s6, BEAT_S * 1.40, preroll_s),
    ]

    for start_t, data, target_dur, pre in events:
        if len(data) < 64:
            continue
        target_samp = int(target_dur * SR)
        stretched = _phase_vocoder_stretch(data, target_samp, nperseg=512, noverlap=384)
        clip = stretched.copy()
        if len(clip) > 2 * gate_samples:
            t_g = np.linspace(0.0, np.pi, gate_samples, dtype=np.float32)
            fade_in = 0.5 * (1.0 - np.cos(t_g))
            fade_out = 0.5 * (1.0 + np.cos(t_g))
            clip[:gate_samples] *= fade_in
            clip[-gate_samples:] *= fade_out

        start_samp = max(0, int((start_t - pre) * SR))
        end_samp = min(len(out), start_samp + len(clip))
        if end_samp > start_samp:
            out[start_samp:end_samp] += clip[:end_samp - start_samp]

    peak = np.max(np.abs(out))
    if peak > 0:
        out = out / peak * 0.78
    return out

def render_vocoder_bar(modulator, note_seq, cli_bin="build/robovox_cli"):
    with tempfile.NamedTemporaryFile(suffix=".wav", delete=False) as f_in:
        in_path = f_in.name
    with tempfile.NamedTemporaryFile(suffix=".wav", delete=False) as f_out:
        out_path = f_out.name

    mod_int16 = np.clip(modulator * 32767.0, -32768.0, 32767.0).astype(np.int16)
    wavfile.write(in_path, SR, mod_int16)

    # Note: --tail 0 is CRITICAL to prevent 250ms per-bar tempo drift!
    cmd = [
        cli_bin,
        "--in", in_path,
        "--out", out_path,
        "--preset", "apeman",
        "--mode", "manual",
        "--note-seq", note_seq,
        "--tail", "0",
        "--normalize-input", "-12"
    ]
    res = subprocess.run(cmd, capture_output=True, text=True)
    os.remove(in_path)
    if res.returncode != 0:
        if os.path.exists(out_path): os.remove(out_path)
        raise RuntimeError(f"CLI error: {res.stderr}\n{res.stdout}")

    with warnings.catch_warnings():
        warnings.simplefilter("ignore")
        _, out_data = wavfile.read(out_path)
    os.remove(out_path)

    out_float = out_data.astype(np.float32) / 32768.0
    if out_float.ndim == 1:
        out_float = np.column_stack([out_float, out_float])

    # Sample-exact bar clamping (exact 126.0 BPM 1-bar length)
    target_samples = int(BAR_S * SR)
    if len(out_float) > target_samples:
        out_float = out_float[:target_samples]
    elif len(out_float) < target_samples:
        pad = np.zeros((target_samples - len(out_float), out_float.shape[1]), dtype=np.float32)
        out_float = np.vstack([out_float, pad])

    return out_float

def build_8bar_vocoder(cli_bin="build/robovox_cli"):
    modulator = build_quantized_modulator()
    t1 = 0.0 * SIXTEENTH_S
    t2 = 1.0 * SIXTEENTH_S
    t3 = 2.0 * SIXTEENTH_S
    t4 = 3.0 * SIXTEENTH_S
    t5 = 4.0 * SIXTEENTH_S
    t6 = 6.0 * SIXTEENTH_S
    d16 = SIXTEENTH_S
    d8 = EIGHTH_S
    d_man = BEAT_S * 1.5

    # 4 Bar Harmonic Progression (Karl Bartos Style)
    # Bar 1 (Dm): D3(50) -> F3(53) -> G3(55) -> A3(57) -> F3(53) -> D3(50)
    seq1 = f"{t1:.3f}:50:{d16:.3f},{t2:.3f}:53:{d16:.3f},{t3:.3f}:55:{d16:.3f},{t4:.3f}:57:{d16:.3f},{t5:.3f}:53:{d8:.3f},{t6:.3f}:50:{d_man:.3f}"
    # Bar 2 (Bb): D3(50) -> F3(53) -> G3(55) -> Bb3(58) -> F3(53) -> D3(50)
    seq2 = f"{t1:.3f}:50:{d16:.3f},{t2:.3f}:53:{d16:.3f},{t3:.3f}:55:{d16:.3f},{t4:.3f}:58:{d16:.3f},{t5:.3f}:53:{d8:.3f},{t6:.3f}:50:{d_man:.3f}"
    # Bar 3 (C):  E3(52) -> G3(55) -> A3(57) -> C4(60) -> A3(57) -> F3(53)
    seq3 = f"{t1:.3f}:52:{d16:.3f},{t2:.3f}:55:{d16:.3f},{t3:.3f}:57:{d16:.3f},{t4:.3f}:60:{d16:.3f},{t5:.3f}:57:{d8:.3f},{t6:.3f}:53:{d_man:.3f}"
    # Bar 4 (Dm Cadence): A2(45) -> D3(50) -> F3(53) -> A3(57) -> G3(55) -> D3(50)
    seq4 = f"{t1:.3f}:45:{d16:.3f},{t2:.3f}:50:{d16:.3f},{t3:.3f}:53:{d16:.3f},{t4:.3f}:57:{d16:.3f},{t5:.3f}:55:{d8:.3f},{t6:.3f}:50:{d_man:.3f}"

    bar1 = render_vocoder_bar(modulator, seq1, cli_bin)
    bar2 = render_vocoder_bar(modulator, seq2, cli_bin)
    bar3 = render_vocoder_bar(modulator, seq3, cli_bin)
    bar4 = render_vocoder_bar(modulator, seq4, cli_bin)

    # Second 4-bar pass (octave / cadence variation)
    # Bar 5 (Dm Octave Lift on peak): D3(50) -> F3(53) -> G3(55) -> A3(57) -> F3(53) -> D3(50)
    seq5 = seq1
    # Bar 6 (Bb): Bb harmonic lift
    seq6 = seq2
    # Bar 7 (C Climax): G3(55) -> A3(57) -> C4(60) -> D4(62) -> C4(60) -> A3(57)
    seq7 = f"{t1:.3f}:55:{d16:.3f},{t2:.3f}:57:{d16:.3f},{t3:.3f}:60:{d16:.3f},{t4:.3f}:62:{d16:.3f},{t5:.3f}:60:{d8:.3f},{t6:.3f}:57:{d_man:.3f}"
    # Bar 8 (Dm Final Resolution): A2(45) -> D3(50) -> F3(53) -> G3(55) -> F3(53) -> D3(50)
    seq8 = f"{t1:.3f}:45:{d16:.3f},{t2:.3f}:50:{d16:.3f},{t3:.3f}:53:{d16:.3f},{t4:.3f}:55:{d16:.3f},{t5:.3f}:53:{d8:.3f},{t6:.3f}:50:{d_man:.3f}"

    bar5 = render_vocoder_bar(modulator, seq5, cli_bin)
    bar6 = render_vocoder_bar(modulator, seq6, cli_bin)
    bar7 = render_vocoder_bar(modulator, seq7, cli_bin)
    bar8 = render_vocoder_bar(modulator, seq8, cli_bin)

    raw_8bar = np.concatenate([bar1, bar2, bar3, bar4, bar5, bar6, bar7, bar8], axis=0)
    return normalize_loudness(raw_8bar, target_rms_db=TARGET_RMS_DB, max_peak_db=MAX_PEAK_DB)

def synthesize_analog_drums(n_bars=4):
    total_samples = int(n_bars * BAR_S * SR)
    drum_mix = np.zeros(total_samples, dtype=np.float32)

    def kick(t_env_len=0.18):
        t = np.linspace(0, t_env_len, int(t_env_len * SR))
        freq = 130.0 * np.exp(-t * 28.0) + 48.0
        phase = 2.0 * np.pi * np.cumsum(freq) / SR
        env = np.exp(-t * 18.0)
        return (np.sin(phase) * env).astype(np.float32) * 0.8

    def snare(t_env_len=0.20):
        t = np.linspace(0, t_env_len, int(t_env_len * SR))
        tone = np.sin(2.0 * np.pi * 185.0 * t) * np.exp(-t * 30.0) * 0.4
        noise = (np.random.uniform(-1, 1, len(t))) * np.exp(-t * 22.0) * 0.6
        return (tone + noise).astype(np.float32) * 0.55

    def hihat(t_env_len=0.04):
        t = np.linspace(0, t_env_len, int(t_env_len * SR))
        noise = np.random.uniform(-1, 1, len(t))
        sos = signal.butter(2, 7000.0, btype="highpass", fs=SR, output="sos")
        filtered = signal.sosfilt(sos, noise)
        env = np.exp(-t * 90.0)
        return (filtered * env).astype(np.float32) * 0.25

    def clap(t_env_len=0.15):
        t = np.linspace(0, t_env_len, int(t_env_len * SR))
        noise = np.random.uniform(-1, 1, len(t))
        sos = signal.butter(2, [1000.0, 3500.0], btype="bandpass", fs=SR, output="sos")
        filtered = signal.sosfilt(sos, noise)
        env = np.zeros_like(t)
        bursts = [0.0, 0.012, 0.024]
        for b in bursts:
            idx = int(b * SR)
            decay = np.exp(-t[:len(t)-idx] * 80.0)
            env[idx:] += decay * 0.6
        env *= np.exp(-t * 16.0)
        return (filtered * env).astype(np.float32) * 0.4

    k_snd = kick()
    s_snd = snare()
    h_snd = hihat()
    c_snd = clap()

    for bar in range(n_bars):
        bar_offset = int(bar * BAR_S * SR)
        for step in range(16):
            step_offset = bar_offset + int(step * SIXTEENTH_S * SR)
            drum_mix[step_offset:step_offset + len(h_snd)] += h_snd
            if step in [0, 6, 8, 14]:
                end = min(step_offset + len(k_snd), total_samples)
                drum_mix[step_offset:end] += k_snd[:end - step_offset]
            if step in [4, 12]:
                end = min(step_offset + len(s_snd), total_samples)
                drum_mix[step_offset:end] += s_snd[:end - step_offset]
                end_c = min(step_offset + len(c_snd), total_samples)
                drum_mix[step_offset:end_c] += c_snd[:end_c - step_offset]

    return np.column_stack([drum_mix, drum_mix])

def synthesize_analog_bass(n_bars=4):
    total_samples = int(n_bars * BAR_S * SR)
    bass_mix = np.zeros(total_samples, dtype=np.float32)

    patterns = [
        # Bar 1: Dm
        [38, 38, 45, 50, 38, 41, 45, 48, 38, 38, 45, 50, 38, 41, 43, 45],
        # Bar 2: Bb
        [34, 34, 46, 50, 34, 41, 46, 48, 34, 34, 46, 50, 34, 41, 45, 46],
        # Bar 3: C
        [36, 36, 48, 52, 36, 43, 48, 50, 36, 36, 48, 52, 36, 43, 47, 48],
        # Bar 4: Dm
        [38, 38, 45, 50, 38, 41, 45, 48, 38, 38, 45, 50, 38, 38, 38, 38],
    ]

    for bar in range(n_bars):
        bar_offset = int(bar * BAR_S * SR)
        pat = patterns[bar % len(patterns)]
        for step, note in enumerate(pat):
            step_offset = bar_offset + int(step * SIXTEENTH_S * SR)
            freq = 440.0 * (2.0 ** ((note - 69.0) / 12.0))
            dur = SIXTEENTH_S * 0.85
            t = np.linspace(0, dur, int(dur * SR))
            saw = 2.0 * (t * freq - np.floor(t * freq + 0.5))
            env = np.exp(-t * 24.0)
            sos = signal.butter(4, min(freq * 3.5, 3000.0), btype="lowpass", fs=SR, output="sos")
            filtered = signal.sosfilt(sos, saw)
            note_snd = (filtered * env).astype(np.float32) * 0.35
            end = min(step_offset + len(note_snd), total_samples)
            bass_mix[step_offset:end] += note_snd[:end - step_offset]

    return np.column_stack([bass_mix, bass_mix])

def main():
    print("=== ROBOVOX-64: Generating Karl Bartos 'Electronic Apeman' Master Showcase ===")
    project_dir = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    cli_bin = os.path.join(project_dir, "build", "robovox_cli")
    out_master_wav = os.path.join(project_dir, "demo_audio", "karl_bartos_electronic_apeman_master_showcase.wav")
    os.makedirs(os.path.dirname(out_master_wav), exist_ok=True)

    segments = []
    
    cue_points = []
    current_sample = 0

    def add_segment(label, audio_data):
        nonlocal current_sample
        start_samp = current_sample
        dur_samp = len(audio_data)
        end_samp = start_samp + dur_samp
        current_sample = end_samp
        segments.append(audio_data)
        cue_points.append({
            "label": label,
            "start_s": start_samp / SR,
            "end_s": end_samp / SR,
            "dur_s": dur_samp / SR,
        })

    # Lead-in silence (0.5s)
    add_segment("Lead-in Silence", np.zeros((int(0.5 * SR), 2), dtype=np.float32))

    # --- Section 1: Introduction Narration (Kyoko) ---
    print("[1/4] Synthesizing Overview Narration (Kyoko)...")
    narration_1 = (
        "ROBOVOX-64、プリセット2、エレクトロニック・エイプマンの完全再現デモンストレーションです。"
        "カール・バルトスの代表曲におけるタイトな16分音符ステップリズムと、"
        "Dマイナーの厳密な音程変化を再現します。"
    )
    n1_stereo = synthesize_speech(narration_1, voice="Kyoko")
    add_segment("Part 1: Overview Narration", n1_stereo)
    add_segment("Pause 1", np.zeros((int(0.8 * SR), 2), dtype=np.float32))

    # --- Section 2: Isolated Dry Robot Vocoder Showcase ---
    print("[2/4] Rendering 8-Bar Dry Isolated Vocoder (Preset 02: ELECTRONIC APEMAN)...")
    narration_2 = (
        "はじめに、伴奏のない単体ロボットボコーダーによる8小節のドライ実演です。"
        "各音節の音程ステップとリズムにご注目ください。"
    )
    n2_stereo = synthesize_speech(narration_2, voice="Kyoko")
    add_segment("Part 2: Intro Narration", n2_stereo)
    add_segment("Pause 2", np.zeros((int(0.8 * SR), 2), dtype=np.float32))

    vocoder_8bar = build_8bar_vocoder(cli_bin)
    add_segment("Part 2: [PERFORMANCE] 8-Bar Dry Vocoder", vocoder_8bar)
    add_segment("Pause 3", np.zeros((int(1.0 * SR), 2), dtype=np.float32))

    # --- Section 3: In-Context Electro Production Mix ---
    print("[3/4] Synthesizing In-Context Electro Production Mix (126 BPM Minimal Synth & Beats, 12 Bars)...")
    narration_3 = (
        "続いて、BPM 126のミニマル・シンセベースとドラムビートに同期させた、"
        "楽曲コンテキストでのプロダクションミックスです。"
    )
    n3_stereo = synthesize_speech(narration_3, voice="Kyoko")
    add_segment("Part 3: Intro Narration", n3_stereo)
    add_segment("Pause 4", np.zeros((int(0.8 * SR), 2), dtype=np.float32))

    # 12-bar arrangement: 2 bars Intro Groove + 8 bars Vocoder + 2 bars Outro Groove
    n_mix_bars = 12
    drums = synthesize_analog_drums(n_bars=n_mix_bars)
    bass = synthesize_analog_bass(n_bars=n_mix_bars)
    backing = (drums * 0.85) + (bass * 0.85)

    vocoder_mix = np.zeros_like(backing)
    voc_start = int(2.0 * BAR_S * SR)  # Start vocoder after 2 bars of groove
    voc_len = min(len(vocoder_8bar), len(vocoder_mix) - voc_start)

    # Boost vocoder for front-and-center presence
    vocoder_mix[voc_start:voc_start + voc_len] = vocoder_8bar[:voc_len] * 1.65

    # Transparent sidechain ducking on backing during vocoder delivery (-1.8 dB)
    backing[voc_start:voc_start + voc_len] *= 0.82

    full_electro_mix = backing + vocoder_mix
    full_electro_norm = normalize_loudness(full_electro_mix, target_rms_db=TARGET_RMS_DB, max_peak_db=MAX_PEAK_DB)

    add_segment("Part 3: [PERFORMANCE] 12-Bar Electro Mix", full_electro_norm)
    add_segment("Pause 5", np.zeros((int(1.0 * SR), 2), dtype=np.float32))

    # --- Section 4: Outro Narration ---
    print("[4/4] Finalizing Outro & Studio Loudness Mastering...")
    narration_4 = (
        "以上、ROBOVOX-64 によるカール・バルトス『Electronic Apeman』の音程・リズム完全再現デモンストレーションでした。"
    )
    n4_stereo = synthesize_speech(narration_4, voice="Kyoko")
    add_segment("Part 4: Outro Narration", n4_stereo)
    add_segment("Tail Silence", np.zeros((int(0.8 * SR), 2), dtype=np.float32))

    # Concatenate all parts into single master
    master = np.concatenate(segments, axis=0)

    # Master final safety peak limit (ensuring no clipping across boundaries)
    master_peak = np.max(np.abs(master))
    if master_peak > db_to_lin(MAX_PEAK_DB):
        master = master * (db_to_lin(MAX_PEAK_DB) / master_peak)

    master_int16 = np.clip(master * 32767.0, -32768.0, 32767.0).astype(np.int16)
    wavfile.write(out_master_wav, SR, master_int16)

    total_dur_s = len(master_int16) / SR
    final_peak = np.max(np.abs(master))
    final_rms = np.sqrt(np.mean(master**2))
    print(f"\n Master Demonstration WAV Successfully Created!")
    print(f"File Path: {out_master_wav}")
    print(f"Total Duration: {total_dur_s:.2f} s ({total_dur_s/60.0:.2f} min)")
    print(f"Peak Level: {lin_to_db(final_peak):.2f} dBFS (Ceiling <= {MAX_PEAK_DB} dBFS)")
    print(f"Overall RMS: {lin_to_db(final_rms):.2f} dBFS (Per-section active RMS ~ {TARGET_RMS_DB} dBFS)")
    print("\n--- EXACT CUE POINTS TIMETABLE ---")
    for cp in cue_points:
        m_s, s_s = divmod(cp["start_s"], 60)
        m_e, s_e = divmod(cp["end_s"], 60)
        print(f"[{m_s:02.0f}:{s_s:05.2f} - {m_e:02.0f}:{s_e:05.2f}] ({cp['dur_s']:5.2f}s) {cp['label']}")

if __name__ == "__main__":
    main()
