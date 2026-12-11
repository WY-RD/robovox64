#!/usr/bin/env python3
"""
Test syllable generation and alignment for Karl Bartos "Electronic Ape Man".
"""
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
    # Test phrase
    full = get_speech_wav("Electronic Ape Man.", rate=190)
    print(f"Full phrase length: {len(full)/SR:.3f} s, samples: {len(full)}")

    # Test individual syllables
    syllables = ["Eh", "lek", "troh", "nik", "Ape", "man"]
    for s in syllables:
        w = get_speech_wav(s, rate=200)
        # trim silence
        env = np.abs(w)
        thresh = np.max(env) * 0.05
        idx = np.where(env > thresh)[0]
        if len(idx) > 0:
            trimmed = w[idx[0]:idx[-1]]
            print(f"Syllable '{s}': raw {len(w)/SR:.3f} s -> trimmed {len(trimmed)/SR:.3f} s")

if __name__ == "__main__":
    main()
