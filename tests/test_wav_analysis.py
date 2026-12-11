"""Offline analysis of rendered ROBOVOX-64 demos (run tests/render_demo.sh first).

Criteria follow PLAN §4 and Debate amendment A10.
"""
import os
from pathlib import Path

import numpy as np
import pytest
from scipy import signal
from scipy.io import wavfile

PROJECT = Path(__file__).resolve().parent.parent
BUILD = PROJECT / "build"
REPORTS = PROJECT / "reports"
FIXTURE = PROJECT / "tests" / "fixtures" / "voice.wav"
os.environ.setdefault("MPLCONFIGDIR", str(BUILD / "mplconfig"))

DEMOS = ["demo_auto", "demo_auto_r05", "demo_auto_r1", "demo_manual_fm", "demo_manual_fm_q4"]
C3_HZ = 440.0 * 2.0 ** ((48 - 69) / 12.0)
FM_WINDOWS = [(165.0, 185.0), (198.0, 218.0), (252.0, 272.0)]


def load_mono(path: Path):
    if not path.exists():
        pytest.fail(f"missing {path}; run tests/make_test_voice.sh and tests/render_demo.sh")
    rate, data = wavfile.read(path)
    x = data.astype(np.float64)
    if np.issubdtype(data.dtype, np.integer):
        x /= float(np.iinfo(data.dtype).max) + 1.0
    if x.ndim == 2:
        x = x.mean(axis=1)
    return rate, x


def load_stereo(path: Path):
    if not path.exists():
        pytest.fail(f"missing {path}; run tests/render_demo.sh")
    rate, data = wavfile.read(path)
    return rate, data.astype(np.float64) / 32768.0


def yin_track(x: np.ndarray, rate: int, fmin=60.0, fmax=600.0, win=640, hop=160):
    """Batch YIN on a 16 kHz low-passed copy. Returns (f0, cmndf_min, frame_rms_db)."""
    sos = signal.butter(6, 1500.0, fs=rate, output="sos")
    y = signal.resample_poly(signal.sosfiltfilt(sos, x), 16000, rate)
    fs = 16000
    tau_min, tau_max = int(fs / fmax), int(np.ceil(fs / fmin))
    span = win + tau_max
    n_frames = max(0, (len(y) - span) // hop)
    idx = np.arange(span)[None, :] + hop * np.arange(n_frames)[:, None]
    frames = y[idx]
    head = frames[:, :win]
    nfft = 1 << int(np.ceil(np.log2(2 * span)))
    acf = np.fft.irfft(np.conj(np.fft.rfft(head, nfft)) * np.fft.rfft(frames, nfft), nfft)[:, : tau_max + 1]
    sq = np.concatenate([np.zeros((n_frames, 1)), np.cumsum(frames**2, axis=1)], axis=1)
    taus = np.arange(tau_max + 1)
    e0 = sq[:, win][:, None]
    e_tau = sq[:, taus + win] - sq[:, taus]
    d = np.maximum(e0 + e_tau - 2.0 * acf, 0.0)
    running = np.cumsum(d[:, 1:], axis=1)
    cmndf = np.ones_like(d)
    cmndf[:, 1:] = np.where(running > 1e-12, d[:, 1:] * taus[1:] / np.maximum(running, 1e-12), 1.0)

    f0 = np.zeros(n_frames)
    best = np.ones(n_frames)
    for i in range(n_frames):
        c = cmndf[i]
        below = np.nonzero(c[tau_min : tau_max + 1] < 0.15)[0]
        t = tau_min + (below[0] if below.size else int(np.argmin(c[tau_min : tau_max + 1])))
        while t + 1 <= tau_max and c[t + 1] < c[t]:
            t += 1
        shift = 0.0
        if tau_min < t < tau_max:
            den = c[t - 1] - 2.0 * c[t] + c[t + 1]
            shift = 0.5 * (c[t - 1] - c[t + 1]) / den if abs(den) > 1e-12 else 0.0
        f0[i] = fs / (t + np.clip(shift, -1.0, 1.0))
        best[i] = c[t]
    rms_db = 10.0 * np.log10(np.mean(head**2, axis=1) + 1e-20)
    return f0, best, rms_db


def stable_voiced(f0, best, rms_db, tol=0.01):
    """Voiced (clear periodicity, loud) frames whose f0 agrees with both neighbours within `tol`."""
    loud = rms_db > rms_db.max() - 25.0
    periodic = best < 0.15
    ratio_prev = np.abs(np.log(f0[1:-1] / f0[:-2]))
    ratio_next = np.abs(np.log(f0[1:-1] / f0[2:]))
    stable = np.zeros_like(loud)
    stable[1:-1] = (ratio_prev < tol) & (ratio_next < tol)
    return f0[loud & periodic & stable]


@pytest.mark.parametrize("name", DEMOS)
def test_demo_levels(name):
    _, x = load_stereo(BUILD / f"{name}.wav")
    assert np.all(np.isfinite(x))
    peak_db = 20 * np.log10(np.max(np.abs(x)) + 1e-12)
    rms_db = 10 * np.log10(np.mean(x**2) + 1e-20)
    assert peak_db > -40.0, f"{name} silent? peak {peak_db:.1f} dBFS"
    assert rms_db > -35.0, f"{name} too quiet: RMS {rms_db:.1f} dBFS"
    assert peak_db <= -0.5, f"{name} clipping: peak {peak_db:.2f} dBFS"


def test_auto_robot1_monotone_c3():
    rate, x = load_mono(BUILD / "demo_auto_r1.wav")
    f0 = stable_voiced(*yin_track(x, rate))
    assert f0.size > 50, f"too few voiced frames: {f0.size}"
    cents = np.abs(1200.0 * np.log2(f0 / C3_HZ))
    p85 = np.percentile(cents, 85)
    assert p85 < 30.0, f"robot=1 not monotone C3: 85th pct deviation {p85:.1f} cents (median f0 {np.median(f0):.1f} Hz)"


def test_auto_robot05_semitone_grid():
    # The voice glides fast, so the quantized carrier is a staircase of short plateaus:
    # analyse with a 25 ms window / 5 ms hop and keep frames on a plateau (±5 cents).
    rate, x = load_mono(BUILD / "demo_auto_r05.wav")
    f0 = stable_voiced(*yin_track(x, rate, win=400, hop=80), tol=0.003)
    assert f0.size > 50, f"too few voiced frames: {f0.size}"
    midi = 69.0 + 12.0 * np.log2(f0 / 440.0)
    cents_dev = 100.0 * np.abs(midi - np.round(midi))
    p85 = np.percentile(cents_dev, 85)
    assert p85 < 25.0, f"robot=0.5 off semitone grid: 85th pct {p85:.1f} cents"
    # Discrimination: an unquantized (robot=0) render measured a median of ~19 cents here.
    assert np.median(cents_dev) < 10.0, f"robot=0.5 median deviation {np.median(cents_dev):.1f} cents"


def test_manual_fm_chord_peaks():
    rate, x = load_mono(BUILD / "demo_manual_fm_q4.wav")
    freqs, psd = signal.welch(x, fs=rate, nperseg=16384)
    psd_db = 10 * np.log10(psd + 1e-30)
    region = (freqs >= 140.0) & (freqs <= 300.0)
    in_windows = np.zeros_like(region)
    for lo, hi in FM_WINDOWS:
        in_windows |= (freqs >= lo) & (freqs <= hi)
    floor_db = np.median(psd_db[region & ~in_windows])
    for lo, hi in FM_WINDOWS:
        sel = (freqs >= lo) & (freqs <= hi)
        peak_db = psd_db[sel].max()
        assert peak_db - floor_db >= 12.0, (
            f"no chord peak in [{lo},{hi}] Hz: {peak_db - floor_db:.1f} dB above floor "
            f"(peak at {freqs[sel][np.argmax(psd_db[sel])]:.1f} Hz)"
        )


def _plot_spectrogram(ax, x, rate, title):
    f, t, sxx = signal.spectrogram(x, fs=rate, nperseg=1024, noverlap=768)
    keep = f <= 8000.0
    ax.pcolormesh(t, f[keep], 10 * np.log10(sxx[keep] + 1e-12), shading="auto", vmin=-120, vmax=-30, cmap="magma")
    ax.set_title(title)
    ax.set_ylabel("Hz")


def test_spectrogram_reports():
    import matplotlib

    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    REPORTS.mkdir(exist_ok=True)
    in_rate, voice = load_mono(FIXTURE)
    voice = voice * (10 ** (-12 / 20) / (np.max(np.abs(voice)) + 1e-12))
    for name in DEMOS:
        rate, out = load_mono(BUILD / f"{name}.wav")
        fig, axes = plt.subplots(2, 1, figsize=(12, 7), sharex=True)
        _plot_spectrogram(axes[0], voice, in_rate, "input: tests/fixtures/voice.wav (-12 dBFS)")
        _plot_spectrogram(axes[1], out, rate, f"output: {name}.wav")
        axes[1].set_xlabel("s")
        fig.tight_layout()
        png = REPORTS / f"spectrogram_{name}.png"
        fig.savefig(png, dpi=90)
        plt.close(fig)
        assert png.exists() and png.stat().st_size > 10_000


def test_all_16_factory_presets_sha256_and_hardware_profiles():
    import hashlib

    presets_dir = PROJECT / "demo_audio" / "presets"
    expected_invariants = {
        "01_studio_default.wav": "c32c63106cf7c71337e4065b86fbb7ef801eee3e096236e628be2f1e5d97bd45",
        "02_electronic_apeman.wav": "3722ff86037a03d6abcf359f00e5170f199f73940c3568331cd51642b6724ed2",
        "03_apeman_open.wav": "480a694226b3396bd3b83cda15c8d1ab1dc287e4b2ef360e62fdb24ba82785cc",
        "04_apeman_tube.wav": "ad88df6e7885d6bba5d1ac6bae0f5646582129a625a53b9a6728fc28d6b261f1",
        "05_apeman_grit.wav": "c3f7ab5dc828a1b2b247bbf3d8f15374ef929d4cebd1dbea7e3c7cba0bb5fabd",
        "06_apeman_ambient.wav": "ece0b096e5c1326c63914c45a6ddd030b8ecd6bd583f65ff030d8de624c34fa6",
        "07_apeman_midi.wav": "0797280ccaa94ed3f76b78a31e415229f59ec3e8c94faa2e296c9f3119d09317",
        "08_electric_cafe.wav": "a11230992ece62c1fd90862e0cd8088521c37cefcc7a1244b678e3676aa4cd42",
        "09_votrax_raw.wav": "15aace06b97802d0aead39f3a7816b36349aeb0dd3be90595698cad91f6f9f3e",
        "10_kling_klang_strings.wav": "4da8aefaaaa69c2fcbfab1cbfa478afbc12b93a6159c8403fd2617bd9b44effd",
        "11_digital_love.wav": "c9426fca6c99de5142053882ba5570e577089035bd3440d47fb8cd34bce10537",
        "12_dance_floor.wav": "03815bba31a92184d6308f79ad44fa58960da4280747ac5b06f7fd5ae0e24d3f",
        "13_computer_love.wav": "337ca58054c826b5323eb755f56b267e80057290938d47c7c305e58f32610cc6",
        "14_rydeen_joa.wav": "02da702703eb7381672496e6c58ea6e35d1d33908361bb26daf73be3c3a02fef",
        "15_harder_better_talker.wav": "79d02d5e7a23ceedf136705acb79aff912659dc707386859451143f8ec984790",
        "16_blue_da_ba_dee.wav": "342a163b0e8137884e1377258275618d1cf303377df6873daf01f8b8730d299e",
    }
    for fname, exp_sha in expected_invariants.items():
        path = presets_dir / fname
        assert path.exists(), f"missing preset wav {path}"
        act_sha = hashlib.sha256(path.read_bytes()).hexdigest()
        assert act_sha == exp_sha, f"Bit-Exact Invariance violated on {fname}: expected {exp_sha}, got {act_sha}"

    dl_path = presets_dir / "11_digital_love.wav"
    rate, st = load_stereo(dl_path)
    assert rate == 48000 and st.shape == (314358, 2)
    peak_db = 20.0 * np.log10(np.max(np.abs(st)) + 1e-12)
    side_rms_db = 10.0 * np.log10(np.mean((st[:, 0] - st[:, 1]) ** 2) + 1e-20)
    assert -10.0 <= peak_db <= -1.0, f"11_digital_love.wav peak {peak_db:.2f} dBFS out of range"
    assert side_rms_db > -30.0, f"11_digital_love.wav stereo chorus too narrow ({side_rms_db:.2f} dBFS)"

    # Preset 12: DANCE FLOOR (Minimoog VCO + EV 1823M + 1.6m vinyl tube talkbox)
    df_path = presets_dir / "12_dance_floor.wav"
    assert df_path.is_file(), "missing 12_dance_floor.wav"
    rate, st = load_stereo(df_path)
    assert rate == 48000 and st.shape == (314358, 2)
    peak_db = 20.0 * np.log10(np.max(np.abs(st)) + 1e-12)
    assert -15.0 <= peak_db <= -0.5, f"12_dance_floor.wav peak {peak_db:.2f} dBFS exceeds -0.5 dBFS limit"
    mono_df = st.mean(axis=1)
    freqs_df, psd_df = signal.welch(mono_df, fs=rate, nperseg=4096)
    throat_energy = np.sum(psd_df[(freqs_df >= 1500) & (freqs_df <= 3500)])
    high_energy = np.sum(psd_df[freqs_df > 5000])
    total_energy_df = np.sum(psd_df)
    assert throat_energy / total_energy_df > 0.002, "missing horn throat spectral bite (1.5k-3.5k) in 12_dance_floor.wav"
    assert high_energy < throat_energy, "high frequency roll-off violated (>5k exceeds throat energy in 12_dance_floor.wav)"

    # Preset 13: COMPUTER LOVE FM (Yamaha DX100 4-Op FM talkbox lead)
    cl_path = presets_dir / "13_computer_love.wav"
    assert cl_path.is_file(), "missing 13_computer_love.wav"
    rate, st = load_stereo(cl_path)
    assert rate == 48000 and st.shape == (314358, 2)
    peak_db = 20.0 * np.log10(np.max(np.abs(st)) + 1e-12)
    assert -15.0 <= peak_db <= -0.5, f"13_computer_love.wav peak {peak_db:.2f} dBFS exceeds -0.5 dBFS limit"
    mono_cl = st.mean(axis=1)
    freqs_cl, psd_cl = signal.welch(mono_cl, fs=rate, nperseg=4096)
    fm_sidebands = np.sum(psd_cl[(freqs_cl >= 1000) & (freqs_cl <= 5000)])
    total_energy_cl = np.sum(psd_cl)
    assert fm_sidebands / total_energy_cl > 0.005, "insufficient FM spectral sideband energy in 1k-5k for 13_computer_love.wav"

    # Preset 14: RYDEEN JOA (KORG PS-3100 KLM-62 3-band parallel vactrol resonator)
    rj_path = presets_dir / "14_rydeen_joa.wav"
    assert rj_path.is_file(), "missing 14_rydeen_joa.wav"
    rate, st = load_stereo(rj_path)
    assert rate == 48000 and st.shape == (314358, 2)
    peak_db = 20.0 * np.log10(np.max(np.abs(st)) + 1e-12)
    side_rms_db = 10.0 * np.log10(np.mean((st[:, 0] - st[:, 1]) ** 2) + 1e-20)
    assert -15.0 <= peak_db <= -0.5, f"14_rydeen_joa.wav peak {peak_db:.2f} dBFS exceeds -0.5 dBFS limit"
    assert side_rms_db > -36.0, f"14_rydeen_joa.wav stereo ensemble/QS-1 swirl too narrow ({side_rms_db:.2f} dBFS)"
    mono_rj = st.mean(axis=1)
    freqs_rj, psd_rj = signal.welch(mono_rj, fs=rate, nperseg=4096)
    korg_formant_energy = np.sum(psd_rj[(freqs_rj >= 350) & (freqs_rj <= 4200)])
    total_energy_rj = np.sum(psd_rj)
    assert korg_formant_energy / total_energy_rj > 0.35, "insufficient KLM-62 3-band formant energy in 14_rydeen_joa.wav"

    # Preset 15: HARDER BETTER TALKER (DigiTech Talker ADSP-2186 LPC-24 NuVo wideband)
    hb_path = presets_dir / "15_harder_better_talker.wav"
    assert hb_path.is_file(), "missing 15_harder_better_talker.wav"
    rate, st = load_stereo(hb_path)
    assert rate == 48000 and st.shape == (314358, 2)
    peak_db = 20.0 * np.log10(np.max(np.abs(st)) + 1e-12)
    assert -15.0 <= peak_db <= -0.5, f"15_harder_better_talker.wav peak {peak_db:.2f} dBFS out of range"
    mono_hb = st.mean(axis=1)
    freqs_hb, psd_hb = signal.welch(mono_hb, fs=rate, nperseg=4096)
    nuvo_hf = np.sum(psd_hb[(freqs_hb >= 2800) & (freqs_hb <= 14500)])
    total_energy_hb = np.sum(psd_hb)
    df_nuvo_hf = np.sum(psd_df[(freqs_df >= 2800) & (freqs_df <= 14500)]) / total_energy_df
    assert nuvo_hf / total_energy_hb > 0.25, "insufficient LPC-24 NuVo >2.8 kHz clarity in 15_harder_better_talker.wav"
    assert (nuvo_hf / total_energy_hb) > df_nuvo_hf * 2.0, "Preset 15 should carry >2x HF share vs talkbox roll-off"

    # Preset 16: BLUE DA BA DEE (Eurodance DigiTech MIDI Vocalist / IVL TD-PSOLA)
    bb_path = presets_dir / "16_blue_da_ba_dee.wav"
    assert bb_path.is_file(), "missing 16_blue_da_ba_dee.wav"
    rate, st = load_stereo(bb_path)
    assert rate == 48000 and st.shape == (314358, 2)
    peak_db = 20.0 * np.log10(np.max(np.abs(st)) + 1e-12)
    side_rms_db = 10.0 * np.log10(np.mean((st[:, 0] - st[:, 1]) ** 2) + 1e-20)
    assert -6.0 <= peak_db <= -0.8, f"16_blue_da_ba_dee.wav peak {peak_db:.2f} dBFS out of range"
    assert side_rms_db > -32.0, f"16_blue_da_ba_dee.wav stereo chorus too narrow ({side_rms_db:.2f} dBFS)"
    mono_bb = st.mean(axis=1)
    freqs_bb, psd_bb = signal.welch(mono_bb, fs=rate, nperseg=4096)
    total_energy_bb = np.sum(psd_bb)
    mag_bb = np.sqrt(np.maximum(psd_bb, 0.0))
    centroid_bb = float(np.sum(freqs_bb * mag_bb) / (np.sum(mag_bb) + 1e-20))
    core_bb = np.sum(psd_bb[(freqs_bb >= 400) & (freqs_bb <= 2800)]) / total_energy_bb
    sub_bb = np.sum(psd_bb[freqs_bb < 200]) / total_energy_bb
    assert 1500.0 <= centroid_bb <= 2300.0, f"16_blue_da_ba_dee.wav centroid {centroid_bb:.1f} Hz out of range"
    assert core_bb >= 0.55, f"16_blue_da_ba_dee.wav 400-2800 Hz ratio {core_bb:.3f} too low"
    assert sub_bb < 0.12, f"16_blue_da_ba_dee.wav sub (<200 Hz) ratio {sub_bb:.3f} too high"

    import json
    import plistlib

    manifest_path = PROJECT / "presets" / "factory_presets.json"
    assert manifest_path.is_file(), "missing presets/factory_presets.json"
    manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
    assert manifest["presetCount"] == 16 and len(manifest["presets"]) == 16
    assert manifest["presets"][10]["id"] == "love_digital"
    assert manifest["presets"][10]["name"] == "11: LOVE DIGITAL"
    assert manifest["presets"][11]["id"] == "funk_floor"
    assert manifest["presets"][11]["name"] == "12: FUNK FLOOR TB"
    assert manifest["presets"][12]["id"] == "mainframe_love"
    assert manifest["presets"][12]["name"] == "13: MAINFRAME LOVE FM"
    assert manifest["presets"][13]["id"] == "thunder_cry"
    assert manifest["presets"][13]["name"] == "14: THUNDER GOD CRY"
    assert manifest["presets"][13]["carrierModel"] == "KorgFormant"
    assert manifest["presets"][13]["params"]["carrier"] == "3-BAND RES"
    assert manifest["presets"][14]["id"] == "faster_stronger"
    assert manifest["presets"][14]["name"] == "15: FASTER STRONGER LPC"
    assert manifest["presets"][14]["carrierModel"] == "DigitechTalker"
    assert manifest["presets"][14]["params"]["carrier"] == "LPC-24 TALK"
    assert manifest["presets"][15]["id"] == "euro_blue"
    assert manifest["presets"][15]["name"] == "16: EURO BLUE 98"
    assert manifest["presets"][15]["carrierModel"] == "EuroVocalist"
    assert manifest["presets"][15]["params"]["carrier"] == "EURO VOCALIST"

    for entry in manifest["presets"]:
        au_path = PROJECT / entry["auPreset"]
        vst_path = PROJECT / entry["vstPreset"]
        wav_path = PROJECT / entry["demoWav"]
        assert au_path.is_file(), f"missing {au_path}"
        assert vst_path.is_file(), f"missing {vst_path}"
        assert wav_path.is_file(), f"missing {wav_path}"
        assert hashlib.sha256(au_path.read_bytes()).hexdigest() == entry["auPresetSha256"]
        assert hashlib.sha256(vst_path.read_bytes()).hexdigest() == entry["vstPresetSha256"]
        assert hashlib.sha256(wav_path.read_bytes()).hexdigest() == entry["demoWavSha256"]
        assert entry["demoWavSha256"] == expected_invariants[wav_path.name]
        assert entry["carrierModel"] in ["Auto", "Osc3x", "SpeechLsi", "MoogTalk", "Dx100Fm", "KorgFormant", "DigitechTalker", "EuroVocalist"]
        plist = plistlib.loads(au_path.read_bytes())
        assert plist["name"] == entry["name"]
        assert plist["type"] == 1635085670 and plist["subtype"] == 1383487028 and plist["manufacturer"] == 1249015411
        assert len(plist["jucePluginState"]) > 64
        vst_bytes = vst_path.read_bytes()
        assert vst_bytes[:4] == b"VST3" and len(vst_bytes) > 128


