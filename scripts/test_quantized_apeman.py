#!/usr/bin/env python3
"""
Generate quantized syllables and render through robovox_cli.
"""
import subprocess
import tempfile
import os
import numpy as np
import scipy.io.wavfile as wavfile

SR = 48000
BPM = 126.0
BEAT_S = 60.0 / BPM
SIXTEENTH_S = BEAT_S / 4.0
EIGHTH_S = BEAT_S / 2.0

def get_syllable(text, voice="Samantha", rate=220):
    with tempfile.NamedTemporaryFile(suffix=".aiff", delete=False) as f_aiff:
        aiff_path = f_aiff.name
    with tempfile.NamedTemporaryFile(suffix=".wav", delete=False) as f_wav:
        wav_path = f_wav.name

    subprocess.run(["say", "-v", voice, "-r", str(rate), text, "-o", aiff_path], check=True)
    subprocess.run(["afconvert", "-f", "WAVE", "-d", "LEI16@48000", aiff_path, wav_path], check=True)
    os.remove(aiff_path)

    sr, data = wavfile.read(wav_path)
    os.remove(wav_path)
    data = data.astype(np.float32) / 32768.0
    
    # Trim silence
    env = np.abs(data)
    thresh = np.max(env) * 0.05
    idx = np.where(env > thresh)[0]
    if len(idx) > 0:
        data = data[idx[0]:idx[-1]]
    return data

def build_quantized_phrase():
    # 6 syllables
    # 0.000s: "Eh"
    # 0.119s: "lek"
    # 0.238s: "tro"
    # 0.357s: "nik"
    # 0.476s: "Ape"
    # 0.714s: "man"
    
    s1 = get_syllable("Eh", rate=240)
    s2 = get_syllable("lec", rate=240)
    s3 = get_syllable("tro", rate=240)
    s4 = get_syllable("nic", rate=240)
    s5 = get_syllable("Ape", rate=210)
    s6 = get_syllable("man", rate=190)
    
    total_len_s = BEAT_S * 4.0 # 1 bar
    out = np.zeros(int(total_len_s * SR), dtype=np.float32)
    
    events = [
        (0.0 * SIXTEENTH_S, s1, SIXTEENTH_S * 0.95),
        (1.0 * SIXTEENTH_S, s2, SIXTEENTH_S * 0.95),
        (2.0 * SIXTEENTH_S, s3, SIXTEENTH_S * 0.95),
        (3.0 * SIXTEENTH_S, s4, SIXTEENTH_S * 0.95),
        (4.0 * SIXTEENTH_S, s5, EIGHTH_S * 0.95),
        (6.0 * SIXTEENTH_S, s6, BEAT_S * 1.5),
    ]
    
    for start_t, data, max_dur in events:
        start_samp = int(start_t * SR)
        max_samp = int(max_dur * SR)
        clip = data[:max_samp]
        # apply short fade-out to prevent clicks
        fade = int(0.005 * SR)
        if len(clip) > fade:
            clip[-fade:] *= np.linspace(1.0, 0.0, fade)
        end_samp = start_samp + len(clip)
        if end_samp > len(out):
            clip = clip[:len(out) - start_samp]
            end_samp = len(out)
        out[start_samp:end_samp] += clip
        
    # Peak normalize
    peak = np.max(np.abs(out))
    if peak > 0:
        out = out / peak * 0.7
        
    return out

def main():
    os.makedirs("demo_audio/bartos_work", exist_ok=True)
    voice_wav = "demo_audio/bartos_work/quantized_voice.wav"
    vocoder_wav = "demo_audio/bartos_work/quantized_vocoder_apeman.wav"
    
    voice = build_quantized_phrase()
    wavfile.write(voice_wav, SR, (voice * 32767).astype(np.int16))
    print(f"Quantized voice saved: {voice_wav}, length = {len(voice)/SR:.3f} s")
    
    # Note sequence for Bartos D-minor hook:
    # 0.000s: Note 50 (D3) dur 0.119s
    # 0.119s: Note 53 (F3) dur 0.119s
    # 0.238s: Note 55 (G3) dur 0.119s
    # 0.357s: Note 57 (A3) dur 0.119s
    # 0.476s: Note 53 (F3) dur 0.238s
    # 0.714s: Note 50 (D3) dur 0.500s
    t1 = 0.0 * SIXTEENTH_S
    t2 = 1.0 * SIXTEENTH_S
    t3 = 2.0 * SIXTEENTH_S
    t4 = 3.0 * SIXTEENTH_S
    t5 = 4.0 * SIXTEENTH_S
    t6 = 6.0 * SIXTEENTH_S
    d16 = SIXTEENTH_S
    d8 = EIGHTH_S
    d_man = BEAT_S * 1.5
    
    note_seq = f"{t1:.3f}:50:{d16:.3f},{t2:.3f}:53:{d16:.3f},{t3:.3f}:55:{d16:.3f},{t4:.3f}:57:{d16:.3f},{t5:.3f}:53:{d8:.3f},{t6:.3f}:50:{d_man:.3f}"
    print(f"Note sequence: {note_seq}")
    
    cmd = [
        "build/robovox_cli",
        "--in", voice_wav,
        "--out", vocoder_wav,
        "--preset", "apeman",
        "--mode", "manual",
        "--note-seq", note_seq,
        "--normalize-input", "-12"
    ]
    res = subprocess.run(cmd, capture_output=True, text=True)
    if res.returncode != 0:
        print("CLI ERROR:", res.stderr)
        return 1
    print("CLI SUCCESS!")
    print(res.stdout)
    
    # Check stats
    sr, voc = wavfile.read(vocoder_wav)
    voc_float = voc.astype(np.float32) / 32768.0
    rms = np.sqrt(np.mean(voc_float**2))
    peak = np.max(np.abs(voc_float))
    rms_db = 20 * np.log10(rms + 1e-12)
    peak_db = 20 * np.log10(peak + 1e-12)
    print(f"Vocoder Output Stats: Peak = {peak_db:.2f} dBFS, RMS = {rms_db:.2f} dBFS")

if __name__ == "__main__":
    main()
