#!/usr/bin/env python3
import subprocess
import tempfile
import os
import numpy as np
import scipy.io.wavfile as wavfile
from scipy import signal

SR = 48000

def get_speech_wav(text, voice="Samantha", rate=180):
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
    return data

def main():
    # Generate Samantha saying "Electronic Ape Man"
    audio = get_speech_wav("Electronic Ape Man.", voice="Samantha", rate=185)
    
    # Calculate energy envelope (10ms frames)
    frame_len = int(0.010 * SR)
    n_frames = len(audio) // frame_len
    energy = np.array([np.sum(audio[i*frame_len:(i+1)*frame_len]**2) for i in range(n_frames)])
    energy_db = 10 * np.log10(energy + 1e-12)
    energy_db -= np.max(energy_db)
    
    # Save audio for verification
    os.makedirs("demo_audio/bartos_work", exist_ok=True)
    wavfile.write("demo_audio/bartos_work/raw_samantha_phrase.wav", SR, (audio * 32767).astype(np.int16))
    print(f"Phrase saved: length = {len(audio)/SR:.3f} s")
    
    # Find peaks in energy
    peaks, props = signal.find_peaks(energy_db, height=-25, distance=int(0.08 / 0.010))
    for p in peaks:
        t = p * 0.010
        print(f"Peak at {t:.3f} s, dB = {energy_db[p]:.1f}")

if __name__ == "__main__":
    main()
