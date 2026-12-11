"""ROBOVOX-64 end-to-end test: the BUILT plugin binary processing the voice "Hello. Hello.".

Run tests/run_e2e.sh first (builds, generates tests/fixtures/hello_hello.{wav,json}, renders
build-plugin/e2e/*.wav through robovox_e2e_host, which loads the VST3 bundle like a DAW).

Expected-output criteria are written in each test's docstring. Tolerances are derived from the
signal chain documented in SPECIFICATION.md / PLAN (envelope 1.5 ms / 25 ms, S&H 40 Hz,
chorus <= 18 ms, YIN hop/hysteresis, 10 ms glide), not fitted to the renders. Every criterion
is recorded in reports/e2e_hello_summary.md (Japanese) together with the measured value.
"""
import json
import os
from pathlib import Path

import numpy as np
import pytest

import e2e_analysis as ea

PROJECT = Path(__file__).resolve().parent.parent
E2E = PROJECT / "build-plugin" / "e2e"
REPORTS = PROJECT / "reports"
FIXTURE = PROJECT / "tests" / "fixtures" / "hello_hello.wav"
SEGMENTS = PROJECT / "tests" / "fixtures" / "hello_hello.json"
os.environ.setdefault("MPLCONFIGDIR", str(PROJECT / "build-plugin" / "mplconfig"))

RENDERS = ["e2e_auto_default", "e2e_auto_r1", "e2e_auto_r0", "e2e_manual_fm", "e2e_manual_nonotes",
           "e2e_auto_block1", "e2e_manual_melody", "e2e_cli_auto_default", "e2e_auto_retro", "e2e_cli_auto_retro",
           "e2e_preset_apeman", "e2e_cli_preset_apeman",
           "e2e_preset_apeman_open", "e2e_cli_preset_apeman_open",
           "e2e_preset_apeman_tube", "e2e_cli_preset_apeman_tube",
           "e2e_preset_apeman_grit", "e2e_cli_preset_apeman_grit",
           "e2e_preset_apeman_ambient", "e2e_cli_preset_apeman_ambient",
           "e2e_preset_digital_love", "e2e_cli_preset_digital_love",
           "e2e_preset_dance_floor", "e2e_cli_preset_dance_floor",
           "e2e_preset_computer_love", "e2e_cli_preset_computer_love",
           "e2e_preset_rydeen_joa", "e2e_cli_preset_rydeen_joa",
           "e2e_preset_harder_better", "e2e_cli_preset_harder_better",
           "e2e_preset_blue_da_ba_dee", "e2e_cli_preset_blue_da_ba_dee"]
FM_NOTES_HZ = [440.0 * 2.0 ** ((n - 69) / 12.0) for n in (53, 56, 60)]
FM_WINDOWS = [(165.0, 185.0), (198.0, 218.0), (252.0, 272.0)]
MELODY = [53, 60, 63, 60]  # original test melody (F minor), one note per syllable
# Release guard after a word ends before "silence" may be asserted:
#   25 ms envelope release from -22 dBFS to -50 dBFS = 28 dB = 3.2 time constants -> 80 ms
#   + one 40 Hz S&H period (25 ms) + longest chorus delay (18 ms)  => 123 ms -> 125 ms.
RELEASE_GUARD_S = 0.125
SILENCE_DB = -50.0
ACTIVE_DB = -40.0
HF_FLOOR_MIN_DB = -90.0  # floor clamp: a digitally silent reference must not make (h) trivially true
# Settling guard after each word's voicing onset (frame selection unchanged since the first E2E run).
# Derived from the original engine, whose carrier stayed noise until YIN declared "voiced": CMNDF
# centre (912 - 256) / 24 kHz = 27 ms + 3-hop hysteresis 16 ms + noise->oscillator crossfade 5 ms.
# The engine now keeps a tonal carrier at onsets and reports this analysis delay as plugin latency
# (compensated by the host), so the guard is conservative; it is kept so results stay comparable.
ENGINE_VOICING_LAG_S = 0.027 + 0.016 + 0.005
# After a MIDI note change the old voice is still audible: 30 ms linear release + 18 ms chorus delay.
NOTE_CHANGE_LAG_S = 0.030 + 0.018
YIN_HALF_WINDOW_S = 0.020       # test YIN window 640 samples @ 16 kHz = 40 ms
FINE_HALF_WINDOW_S = 0.0125     # fine track (melody): 400 samples @ 16 kHz = 25 ms, hop 5 ms

ROWS = []


def record(cid, name, expected, measured, ok):
    ROWS.append((cid, name, expected, measured, "PASS" if ok else "FAIL"))
    return ok


class Context:
    def __init__(self):
        missing = [p for p in [FIXTURE, SEGMENTS] + [E2E / f"{r}.wav" for r in RENDERS] if not p.exists()]
        if missing:
            pytest.fail(f"missing {missing[0]}; run tests/run_e2e.sh")
        self.seg = json.loads(SEGMENTS.read_text())
        self.inp = ea.load(FIXTURE)
        self.rate = self.inp.rate
        x = self.inp.mono
        self.n = len(x) // int(round(ea.HOP_S * self.rate))
        self.in_db = ea.db(ea.frame_power(x, self.rate))[: self.n]
        self.in_f0, best = ea.pitch_track(x, self.rate, self.n)
        # Engine voicing thresholds (PLAN A5): CMNDF < 0.20 and level > -50 dBFS.
        self.in_voiced = (best < 0.20) & (self.in_db > -50.0)
        self.voicing_span = [self._voicing_span(i) for i in (0, 1)]
        # "Settled" voiced frames: >= engine voicing lag + analysis half-window after the word's voicing
        # onset and >= one analysis half-window before its voicing end.
        t = (np.arange(self.n) + 0.5) * ea.HOP_S
        span_ok = np.zeros(self.n, bool)
        for on, off in self.voicing_span:
            span_ok |= (t >= on + ENGINE_VOICING_LAG_S + YIN_HALF_WINDOW_S) & (t <= off - YIN_HALF_WINDOW_S)
        self.settled = self.in_voiced & span_ok
        self.in_bands = ea.band_energies(x, self.rate, self.n)
        self.out = {name: ea.load(E2E / f"{name}.wav") for name in RENDERS}
        self._cache = {}

    def _voicing_span(self, i):
        k = self.word_frames(i)
        v = k[self.in_voiced[k]]
        return (v[0] + 0.5) * ea.HOP_S, (v[-1] + 0.5) * ea.HOP_S

    def mono(self, name, full=False):
        y = self.out[name].mono
        return y if full else y[: len(self.inp.mono)]

    def out_db(self, name):
        return ea.db(ea.frame_power(self.mono(name), self.rate))[: self.n]

    def out_f0(self, name):
        if name not in self._cache:
            self._cache[name] = ea.pitch_track(self.mono(name), self.rate, self.n)
        return self._cache[name]

    def word_frames(self, i, t0_off=0.0, t1_off=0.0, length=None):
        w = self.seg["words"][i]
        t1 = w["start"] + length if length else w["end"] + t1_off
        return ea.frames_in(w["start"] + t0_off, t1, self.n)


@pytest.fixture(scope="module")
def ctx():
    c = Context()
    yield c
    write_reports(c)


# ---------------------------------------------------------------- (a) sanity
@pytest.mark.parametrize("name", RENDERS)
def test_a_sanity(ctx, name):
    """(a) Every render: no NaN/Inf, peak <= -0.5 dBFS. AUTO default additionally peak > -30 dBFS
    (input peaks at -12 dBFS; A3 normalization targets about -6 dBFS wet). Non-silence for the
    other cases is covered by their own criteria (MANUAL without notes must be near-silent)."""
    y = ctx.out[name].stereo
    finite = bool(np.all(np.isfinite(y)))
    peak = 20 * np.log10(np.max(np.abs(y)) + 1e-12)
    ok = finite and peak <= -0.5 and (name != "e2e_auto_default" or peak > -30.0)
    exp = "有限値・peak ≤ -0.5 dBFS" + ("・peak > -30 dBFS" if name == "e2e_auto_default" else "")
    record("a", f"健全性 {name}", exp, f"finite={finite}, peak {peak:.2f} dBFS", ok)
    assert ok, f"{name}: finite={finite} peak={peak:.2f} dBFS"


# ---------------------------------------------------------------- (b) timing / articulation
def test_b_envelope_correlation(ctx):
    """(b1) AUTO default: Pearson correlation of the 10 ms RMS envelopes (dB, both clipped at -60 dBFS,
    10 dB under the silence threshold so noise-floor differences in silence do not dominate)
    over the whole input duration >= 0.7."""
    a = np.maximum(ctx.in_db, -60.0)
    b = np.maximum(ctx.out_db("e2e_auto_default"), -60.0)
    r = ea.pearson(a, b)
    ok = record("b", "包絡線相関 (AUTO default)", "Pearson ≥ 0.70", f"{r:.3f}", r >= 0.7)
    assert ok, f"envelope correlation {r:.3f}"


def silence_regions(ctx):
    w1, w2 = ctx.seg["words"]
    total = len(ctx.mono("e2e_auto_default", full=True)) / ctx.rate
    return {
        "leading": (0.0, w1["start"] - 0.01),
        "gap": (w1["end"] + RELEASE_GUARD_S, w2["start"] - 0.01),
        "trailing": (w2["end"] + RELEASE_GUARD_S, total),
    }


@pytest.mark.parametrize("region", ["leading", "gap", "trailing"])
def test_b_silence(ctx, region):
    """(b2) AUTO default: in leading silence, in the inter-word gap and in trailing silence (each
    word end + 125 ms release guard, see RELEASE_GUARD_S) every 10 ms output frame < -50 dBFS."""
    t0, t1 = silence_regions(ctx)[region]
    y = ctx.mono("e2e_auto_default", full=True)
    p = ea.db(ea.frame_power(y, ctx.rate))
    k = ea.frames_in(t0, t1, len(p))
    worst = float(p[k].max())
    ok = record("b", f"無音区間 {region} ({t0:.2f}–{t1:.2f} s)", "全フレーム < -50 dBFS", f"max {worst:.1f} dBFS",
                k.size > 0 and worst < SILENCE_DB)
    assert ok, f"{region}: max frame {worst:.1f} dBFS over {k.size} frames"


def test_b_active_when_voiced(ctx):
    """(b3) AUTO default: output frame > -40 dBFS in >= 80 % of input-voiced frames."""
    o = ctx.out_db("e2e_auto_default")
    frac = float(np.mean(o[ctx.in_voiced] > ACTIVE_DB))
    ok = record("b", "有声区間での出力アクティブ率", "≥ 80 % (> -40 dBFS)", f"{100 * frac:.1f} % ({ctx.in_voiced.sum()} frames)",
                frac >= 0.8)
    assert ok, f"active fraction {frac:.3f}"


# ---------------------------------------------------------------- (c) repeatability
def test_c_repeatability(ctx):
    """(c) AUTO default: correlation of the 16-band dB trajectories of word 1 vs word 2 (each time-
    normalized to 50 steps, bands clipped at 60 dB below the word's maximum band level) for the
    output >= the input's own word1-vs-word2 correlation - 0.1."""
    def word_corr(bands):
        mats = []
        for i in (0, 1):
            m = bands[ctx.word_frames(i)]
            mats.append(ea.time_normalise(np.maximum(m, m.max() - 60.0)))
        return ea.pearson(mats[0].ravel(), mats[1].ravel())

    out_bands = ea.band_energies(ctx.mono("e2e_auto_default"), ctx.rate, ctx.n)
    r_in, r_out = word_corr(ctx.in_bands), word_corr(out_bands)
    ok = record("c", "再現性 (Hello1 vs Hello2 帯域軌跡)", f"≥ 入力 {r_in:.3f} − 0.1", f"{r_out:.3f}", r_out >= r_in - 0.1)
    assert ok, f"output {r_out:.3f} vs input {r_in:.3f}"


# ---------------------------------------------------------------- (d) formant transfer
def test_d_formant_transfer(ctx):
    """(d) AUTO default: per-frame correlation between the input and output 16-band dB profiles
    (engine band centres 120-6500 Hz), averaged over input-voiced frames, >= 0.5."""
    out_bands = ea.band_energies(ctx.mono("e2e_auto_default"), ctx.rate, ctx.n)
    k = np.flatnonzero(ctx.in_voiced)
    rs = [ea.pearson(ctx.in_bands[i], out_bands[i]) for i in k]
    m = float(np.mean(rs))
    ok = record("d", "フォルマント転写 (帯域プロファイル相関)", "平均 ≥ 0.50", f"{m:.3f} ({k.size} frames)", m >= 0.5)
    assert ok, f"mean band-profile correlation {m:.3f}"


# ---------------------------------------------------------------- (e) robot = 1
def test_e_robot1_monotone(ctx):
    """(e) AUTO robot=1 (C3 monotone, PLAN 2.3): output YIN f0 within +-50 cents of C3 (130.81 Hz)
    in >= 80 % of settled input-voiced frames (frames where output YIN fails count as misses).
    "Settled" excludes a 48 ms settling guard (ENGINE_VOICING_LAG_S) + 20 ms analysis half-window
    after each word's voicing onset, where the carrier may still hold the previous pitch.
    No octave folding for the fraction: YIN measures waveform periodicity, which stays at the
    carrier period even when the fundamental is attenuated by the 120 Hz lowest band.
    Spread: std(input f0, cents) > 3 x std(output f0, cents); the output deviation is octave-folded
    for the spread only, because the robot=1 target is constant (MIDI 48), so an isolated octave
    jump is a YIN artefact, not a carrier change (the unfolded std is reported too)."""
    f0, best = ctx.out_f0("e2e_auto_r1")
    k = ctx.settled
    dev = ea.cents(f0[k], ea.C3_HZ)
    frac = float(np.mean(np.abs(dev) <= 50.0))
    frac_fold = float(np.mean(np.abs(ea.fold_cents(dev)) <= 50.0))
    sd_in = float(np.std(ea.cents(ctx.in_f0[k], ea.C3_HZ)))
    sd_out = float(np.std(ea.fold_cents(dev)))
    sd_raw = float(np.std(dev))
    ok1 = record("e", "robot=1: C3 ±50 cent 率", "≥ 80 %", f"{100 * frac:.1f} % (octave-fold 参考 {100 * frac_fold:.1f} %, "
                 f"median {np.median(f0[k]):.1f} Hz, {k.sum()} frames)", frac >= 0.8)
    ok2 = record("e", "robot=1: f0 ばらつき 入力/出力", "std_in > 3 × std_out", f"{sd_in:.0f} / {sd_out:.0f} cents (fold なし {sd_raw:.0f})", sd_in > 3 * sd_out)
    assert ok1 and ok2, f"C3 fraction {frac:.3f}, std in {sd_in:.0f} out {sd_out:.0f}"


# ---------------------------------------------------------------- (f) robot = 0.8 / 0
def plateau_frames(f0, mask, tol=0.006):
    """Frames whose f0 agrees with both neighbours within `tol` (log ratio, ~10 cents)."""
    stable = np.zeros_like(mask)
    stable[1:-1] = (np.abs(np.log(f0[1:-1] / f0[:-2])) < tol) & (np.abs(np.log(f0[1:-1] / f0[2:])) < tol)
    return mask & stable


def semitone_dev(f0):
    midi = 69.0 + 12.0 * np.log2(f0 / 440.0)
    return 100.0 * np.abs(midi - np.round(midi))


def test_f_default_semitone_grid(ctx):
    """(f1) AUTO default (robot=0.8 -> alpha=0.6, p = round(48 + 0.4 (p_q - 48)), PLAN A6): on stable
    output frames (f0 agrees with both neighbours within ~10 cents, inside settled voiced frames) the
    median deviation from the nearest equal-tempered semitone < 15 cents (uniformly random pitch
    would give 25 cents). The robot=0 render under the same selection is reported for contrast."""
    f0, _ = ctx.out_f0("e2e_auto_default")
    sel = plateau_frames(f0, ctx.settled)
    med = float(np.median(semitone_dev(f0[sel]))) if sel.any() else 99.0
    f0_r0, _ = ctx.out_f0("e2e_auto_r0")
    sel0 = plateau_frames(f0_r0, ctx.settled)
    med0 = float(np.median(semitone_dev(f0_r0[sel0]))) if sel0.any() else float("nan")
    ok = record("f", "robot=0.8: 半音グリッド偏差 中央値", "< 15 cents (≥ 10 frames)",
                f"{med:.1f} cents ({sel.sum()} frames; 参考 robot=0: {med0:.1f})", sel.sum() >= 10 and med < 15.0)
    assert ok, f"median semitone deviation {med:.1f} cents over {sel.sum()} frames"


def test_f_robot0_follows(ctx):
    """(f2) AUTO robot=0 (continuous follow): median |output f0 - input f0| over settled voiced
    frames < 100 cents after octave folding (folding is justified here because the claim is pitch-
    class following; the unfolded value is reported too). Derivation: PLAN Risks accepts ~20 ms
    pitch lag; on this voice (glides at 1-4 cents/ms) 20 ms costs <= 80 cents, so 100 cents leaves
    margin for analysis error. For diagnosis, the time shift (0-100 ms) that minimizes the median
    error is reported: a small residual at a large shift means "correct pitch, but late"."""
    f0, _ = ctx.out_f0("e2e_auto_r0")
    k = np.flatnonzero(ctx.settled)
    diff = ea.cents(f0[k], 1.0) - ea.cents(ctx.in_f0[k], 1.0)
    med = float(np.median(np.abs(ea.fold_cents(diff))))
    med_raw = float(np.median(np.abs(diff)))
    scan = {lag: float(np.median(np.abs(ea.fold_cents(ea.cents(f0[k], ctx.in_f0[k - lag]))))) for lag in range(11)}
    best = min(scan, key=scan.get)
    ok = record("f", "robot=0: 入力ピッチ追従 |差| 中央値", "< 100 cents (octave-fold)",
                f"{med:.1f} cents (fold なし {med_raw:.1f}; 最適遅延 {best * 10} ms で {scan[best]:.1f} cents)", med < 100.0)
    assert ok, f"median |diff| {med:.1f} cents; best lag {best * 10} ms -> {scan[best]:.1f} cents"


# ---------------------------------------------------------------- (g) MANUAL
def test_g_manual_fm_peaks(ctx):
    """(g1) MANUAL + held F3/Ab3/C4 (53, 56, 60): Welch PSD local maxima in [165,185], [198,218],
    [252,272] Hz each >= 10 dB above the median PSD of 140-300 Hz outside those windows."""
    freqs, psd = ea.welch_db(ctx.mono("e2e_manual_fm"), ctx.rate)
    region = (freqs >= 140.0) & (freqs <= 300.0)
    in_win = np.zeros_like(region)
    for lo, hi in FM_WINDOWS:
        in_win |= (freqs >= lo) & (freqs <= hi)
    floor = np.median(psd[region & ~in_win])
    rises = [float(psd[(freqs >= lo) & (freqs <= hi)].max() - floor) for lo, hi in FM_WINDOWS]
    ok = record("g", "MANUAL Fm: 和音ピーク (F3/Ab3/C4)", "各 ≥ 10 dB", " / ".join(f"{r:.1f}" for r in rises) + " dB",
                min(rises) >= 10.0)
    assert ok, f"peak rises {rises}"


def test_g_manual_fm_ignores_voice_pitch(ctx):
    """(g2) MANUAL Fm: the strongest 150-280 Hz spectral peak of the output (85 ms frames) sits within
    +-50 cents of a held note in >= 80 % of settled voiced frames, does not positively follow the input
    f0 (r < 0.5), and its signed cents deviation from the nearest held chord note is uncorrelated with
    input f0 (|r_dev| < 0.5) even as vowel formants shift dominance among held chord tones."""
    k = ctx.settled
    peak = ea.peak_frequency(ctx.mono("e2e_manual_fm"), ctx.rate, ctx.n, 150.0, 280.0)[k]
    diffs = ea.cents(peak[:, None], np.array(FM_NOTES_HZ)[None, :])
    idx = np.argmin(np.abs(diffs), axis=1)
    signed_dev = diffs[np.arange(len(peak)), idx]
    nearest = np.abs(signed_dev)
    frac = float(np.mean(nearest <= 50.0))
    in_cents = ea.cents(ctx.in_f0[k], 1.0)
    r = ea.pearson(in_cents, ea.cents(peak, 1.0))
    r_dev = ea.pearson(in_cents, signed_dev)
    ok = record(
        "g",
        "MANUAL Fm: 入力ピッチ非追従",
        "和音音高率 ≥ 80 %, r < 0.5, |r_dev| < 0.5",
        f"{100 * frac:.1f} %, r = {r:.3f}, r_dev = {r_dev:.3f}",
        frac >= 0.8 and r < 0.5 and abs(r_dev) < 0.5,
    )
    assert ok, f"on-chord fraction {frac:.3f}, r={r:.3f}, r_dev={r_dev:.3f}"


def test_g_manual_no_notes(ctx):
    """(g3) MANUAL without notes: wet is silent, so whole-file RMS is >= 20 dB below MANUAL Fm, and
    what remains is consonant bleed (HPF 2.5 kHz): energy fraction above 2 kHz >= 0.7."""
    y = ctx.mono("e2e_manual_nonotes")
    rms_nn = ea.db(np.mean(y**2))
    rms_fm = ea.db(np.mean(ctx.mono("e2e_manual_fm") ** 2))
    spec = np.abs(np.fft.rfft(y)) ** 2
    freqs = np.fft.rfftfreq(len(y), 1.0 / ctx.rate)
    hf = float(spec[freqs > 2000.0].sum() / max(spec.sum(), 1e-30))
    ok = record("g", "MANUAL ノートなし: ウェット無音", "RMS ≤ Fm − 20 dB かつ >2 kHz 比 ≥ 0.70",
                f"{rms_nn:.1f} vs {rms_fm:.1f} dBFS, HF 比 {hf:.3f}", rms_nn <= rms_fm - 20.0 and hf >= 0.7)
    assert ok, f"no-notes RMS {rms_nn:.1f} (Fm {rms_fm:.1f}), HF fraction {hf:.3f}"


# ---------------------------------------------------------------- (h) consonant
@pytest.mark.parametrize("word", [0, 1])
def test_h_consonant_onset(ctx, word):
    """(h) AUTO default: output power above 2.5 kHz in the first 60 ms of each word (the /h/) is
    >= 20 dB above the silence floor = HF power in the leading silence, clamped to >= -90 dBFS so a
    digitally silent reference cannot make the criterion trivially true."""
    y = ctx.mono("e2e_auto_default")
    hf = ea.highpass_power(y, ctx.rate, 2500.0)[: ctx.n]
    t0, t1 = silence_regions(ctx)["leading"]
    floor = max(ea.db(np.mean(hf[ea.frames_in(t0, t1, ctx.n)])), HF_FLOOR_MIN_DB)
    level = ea.db(np.mean(hf[ctx.word_frames(word, length=0.060)]))
    ok = record("h", f"子音 /h/ HF (Hello{word + 1})", "≥ 床 + 20 dB", f"{level:.1f} dBFS (床 {floor:.1f})", level >= floor + 20.0)
    assert ok, f"word {word + 1}: HF {level:.1f} dBFS vs floor {floor:.1f}"


# ---------------------------------------------------------------- (i) robustness / parity
def test_i_block1_invariance(ctx):
    """(i1) Block size 1 vs 512 through the plugin binary: max |diff| < 1e-4 (ctest already
    requires < 1e-5 on the engine; 1e-4 allows the float WAV path)."""
    a = ctx.out["e2e_auto_block1"].stereo
    b = ctx.out["e2e_auto_default"].stereo
    d = float(np.max(np.abs(a - b)))
    ok = record("i", "ブロック長 1 vs 512", "max|diff| < 1e-4", f"{d:.2e}", d < 1e-4)
    assert ok, f"max diff {d:.3e}"


def test_i_cli_parity(ctx):
    """(i2) VST3 binary vs robovox_cli (same engine, same defaults; CLI writes 16-bit): RMS of the
    difference < -40 dB relative to the VST3 render RMS (16-bit quantization alone is ~ -75 dB here)."""
    a = ctx.out["e2e_auto_default"].stereo
    b = ctx.out["e2e_cli_auto_default"].stereo
    n = min(len(a), len(b))
    rel = ea.db(np.mean((a[:n] - b[:n]) ** 2)) - ea.db(np.mean(a[:n] ** 2))
    ok = record("i", "VST3 vs robovox_cli パリティ", "差分 RMS < -40 dB (相対)", f"{rel:.1f} dB", rel < -40.0)
    assert ok, f"relative diff {rel:.1f} dB"


def test_i_cli_retro_parity(ctx):
    """(i2-retro) VST3 binary vs robovox_cli in RETRO mode: relative difference RMS < -40 dB."""
    a = ctx.out["e2e_auto_retro"].stereo
    b = ctx.out["e2e_cli_auto_retro"].stereo
    n = min(len(a), len(b))
    rel = ea.db(np.mean((a[:n] - b[:n]) ** 2)) - ea.db(np.mean(a[:n] ** 2))
    ok = record("i", "VST3 vs robovox_cli (RETRO) パリティ", "差分 RMS < -40 dB (相対)", f"{rel:.1f} dB", rel < -40.0)
    assert ok, f"relative diff {rel:.1f} dB"


def test_i_au_parity(ctx):
    """(i3) AU binary (registered aumf/Rv64/Jrvs) vs VST3: relative difference RMS < -40 dB.
    Skipped when the AU could not be loaded (e.g. sandboxed process without component access)."""
    status = (E2E / "au_status.txt").read_text() if (E2E / "au_status.txt").exists() else "exit=missing"
    if not status.startswith("exit=0"):
        reason = status.splitlines()[-1] if status.strip() else "no AU status"
        ROWS.append(("i", "AU vs VST3 パリティ", "差分 RMS < -40 dB (相対)", f"SKIP: {reason}", "SKIP"))
        pytest.skip(f"AU not loadable: {reason}")
    a = ea.load(E2E / "e2e_au_auto_default.wav").stereo
    b = ctx.out["e2e_auto_default"].stereo
    n = min(len(a), len(b))
    rel = ea.db(np.mean((a[:n] - b[:n]) ** 2)) - ea.db(np.mean(b[:n] ** 2))
    ok = record("i", "AU vs VST3 パリティ", "差分 RMS < -40 dB (相対)", f"{rel:.1f} dB", rel < -40.0)
    assert ok, f"AU relative diff {rel:.1f} dB"


# ---------------------------------------------------------------- (k) MIDI melody
FINE_HOP_S = 0.005


def melody_region(ctx, i):
    """Stable region of syllable i: after the note change at the syllable start (old voice release +
    chorus) and after the engine has declared the word voiced, each plus the fine-track half-window;
    ends one half-window before the next note change."""
    a, b = ctx.seg["syllables"][i]
    onset = ctx.voicing_span[i // 2][0]
    t0 = max(a + NOTE_CHANGE_LAG_S, onset + ENGINE_VOICING_LAG_S) + FINE_HALF_WINDOW_S
    return t0, b - FINE_HALF_WINDOW_S


def fine_tracks(ctx):
    if "fine" not in ctx._cache:
        n = int(len(ctx.inp.mono) / ctx.rate / FINE_HOP_S)
        f_in, _ = ea.pitch_track(ctx.inp.mono, ctx.rate, n, win=400, hop=80)
        f_out, _ = ea.pitch_track(ctx.mono("e2e_manual_melody"), ctx.rate, n, win=400, hop=80)
        ctx._cache["fine"] = ((np.arange(n) + 0.5) * FINE_HOP_S, f_in, f_out)
    return ctx._cache["fine"]


def melody_frames(ctx, i):
    t, _, _ = fine_tracks(ctx)
    t0, t1 = melody_region(ctx, i)
    return np.flatnonzero((t >= t0) & (t <= t1))


@pytest.mark.parametrize("syllable", [0, 1, 2, 3])
def test_k_melody_pitch(ctx, syllable):
    """(k1) MANUAL + note sequence F3 C4 Eb4 C4 on "Hel-lo Hel-lo" (syllable boundaries from
    hello_hello.json; each note spans its syllable). In each syllable's stable region (see
    melody_region: excludes 48 ms note-change lag, 48 ms engine voicing lag and the 12.5 ms half-
    window of a 25 ms / 5 ms-hop YIN track) output f0 within +-50 cents of the scheduled note in
    >= 80 % of frames, with >= 5 frames (25 ms) required. No octave folding. The region lies inside
    the word's voiced span, so all its frames count as voiced."""
    _, _, f0 = fine_tracks(ctx)
    k = melody_frames(ctx, syllable)
    note_hz = 440.0 * 2.0 ** ((MELODY[syllable] - 69) / 12.0)
    dev = ea.cents(f0[k], note_hz)
    frac = float(np.mean(np.abs(dev) <= 50.0)) if k.size else 0.0
    ok = record("k", f"メロディ 音節{syllable + 1} (MIDI {MELODY[syllable]})", "±50 cent 率 ≥ 80 %",
                f"{100 * frac:.1f} % ({k.size} frames, median {np.median(dev) if k.size else float('nan'):+.0f} cents)",
                k.size >= 5 and frac >= 0.8)
    assert ok, f"syllable {syllable + 1}: {frac:.3f} of {k.size} frames"


def test_k_melody_independent_of_voice(ctx):
    """(k2) The output f0 must not follow the input f0: over all stable-region frames (fine track),
    Pearson(input f0, output f0) < 0.3 (no positive following) and |Pearson(input f0, output f0 -
    scheduled note)| < 0.5 (the residual is not driven by the voice)."""
    _, f_in, f0 = fine_tracks(ctx)
    ks, notes = [], []
    for i in range(4):
        k = melody_frames(ctx, i)
        ks.append(k)
        notes.append(np.full(k.size, 440.0 * 2.0 ** ((MELODY[i] - 69) / 12.0)))
    k, note = np.concatenate(ks), np.concatenate(notes)
    c_in, c_out = ea.cents(f_in[k], 1.0), ea.cents(f0[k], 1.0)
    r = ea.pearson(c_in, c_out)
    r_res = ea.pearson(c_in, c_out - ea.cents(note, 1.0))
    ok = record("k", "メロディ: 入力ピッチ非相関", "r < 0.3 かつ |r_残差| < 0.5", f"r = {r:.3f}, r_残差 = {r_res:.3f}",
                r < 0.3 and abs(r_res) < 0.5)
    assert ok, f"r={r:.3f}, residual r={r_res:.3f}"


def test_l_retro_character_divergence(ctx):
    """(l) RETRO mode must diverge audibly from MODERN default, retain finite bounded output."""
    retro = ctx.mono("e2e_auto_retro")
    modern = ctx.mono("e2e_auto_default")
    assert np.all(np.isfinite(retro)), "retro output contains non-finite samples"
    peak_db = 20.0 * np.log10(np.max(np.abs(retro)) + 1e-12)
    assert -25.0 < peak_db < 0.0, f"retro peak out of reasonable range: {peak_db:.2f} dBFS"
    diff_rms = np.sqrt(np.mean((modern - retro) ** 2))
    ok = record("l", "RETRO音響差異", "MODERNと有意な差分(diff RMS > 0.01)かつ適正音量(-25..0 dBFS)",
                f"diff RMS {diff_rms:.4f}, peak {peak_db:.2f} dBFS",
                diff_rms > 0.01 and -25.0 < peak_db < 0.0)
    assert ok


def test_m_electronic_apeman_preset(ctx):
    """(m) Electronic Apeman preset (program 1, Deep-Bass & Cool Mechanical Speech Chip)
    must match between VST3 and CLI, be 100% bone-dry mono (L == R, zero BBD chorus reflection),
    stay completely unclipped (peak <= -2.0 dBFS, crest factor >= 12.0 dB), eliminate 600-1800 Hz
    plastic-tube resonance, and substantially boost deep bass resonance (55-300 Hz) and cold
    cybernetic upper-formant articulation (2.2-6.5 kHz) compared to 03: APEMAN OPEN (CLASSIC)."""
    vst_stereo = ctx.out["e2e_preset_apeman"].stereo
    vst = ctx.mono("e2e_preset_apeman")
    cli = ctx.mono("e2e_cli_preset_apeman")
    open_cls = ctx.mono("e2e_preset_apeman_open")
    tube = ctx.mono("e2e_preset_apeman_tube")
    max_diff_db = 20.0 * np.log10(np.max(np.abs(vst - cli)) + 1e-12)
    lr_diff_db = 20.0 * np.log10(np.max(np.abs(vst_stereo[:, 0] - vst_stereo[:, 1])) + 1e-12)
    peak_db = 20.0 * np.log10(np.max(np.abs(vst)) + 1e-12)
    rms_db = 10.0 * np.log10(np.mean(vst ** 2) + 1e-20)
    crest_db = peak_db - rms_db
    spec = np.abs(np.fft.rfft(vst)) ** 2
    spec_open = np.abs(np.fft.rfft(open_cls)) ** 2
    spec_tube = np.abs(np.fft.rfft(tube)) ** 2
    freqs = np.fft.rfftfreq(vst.size, 1.0 / ctx.rate)
    total_pwr = np.sum(spec[(freqs >= 55.0) & (freqs <= 8000.0)]) + 1e-18
    total_open = np.sum(spec_open[(freqs >= 55.0) & (freqs <= 8000.0)]) + 1e-18
    total_tube = np.sum(spec_tube[(freqs >= 55.0) & (freqs <= 8000.0)]) + 1e-18
    chip_band_pwr = np.sum(spec[(freqs >= 300.0) & (freqs <= 4200.0)])
    share_pct = 100.0 * chip_band_pwr / total_pwr
    tube_share_ape = 100.0 * np.sum(spec[(freqs >= 600.0) & (freqs <= 1800.0)]) / total_pwr
    tube_share_open = 100.0 * np.sum(spec_open[(freqs >= 600.0) & (freqs <= 1800.0)]) / total_open
    tube_share_saved = 100.0 * np.sum(spec_tube[(freqs >= 600.0) & (freqs <= 1800.0)]) / total_tube
    low_share_ape = 100.0 * np.sum(spec[(freqs >= 55.0) & (freqs < 300.0)]) / total_pwr
    low_share_open = 100.0 * np.sum(spec_open[(freqs >= 55.0) & (freqs < 300.0)]) / total_open
    cool_share_ape = 100.0 * np.sum(spec[(freqs >= 2200.0) & (freqs <= 6500.0)]) / total_pwr
    cool_share_open = 100.0 * np.sum(spec_open[(freqs >= 2200.0) & (freqs <= 6500.0)]) / total_open
    ok = record("m", "プリセット: 02 Electronic Apeman (重低音チェスト共鳴＋冷徹機械パルス・Bone-Dry)",
                "VST3-CLI差 ≤ -40 dBFS・L-R差 ≤ -90 dBFS・Peak ≤ -2.0 dBFS・Crest ≥ 12 dB・低域響き(55-300Hz) ≥ 1.35×Open版・クール高域(2.2-6.5kHz) ≥ 1.8×Open版・Open<筒共鳴≤Tube-50%",
                f"diff {max_diff_db:.1f} dBFS, L-R {lr_diff_db:.1f} dBFS, Peak {peak_db:.2f} dBFS, Crest {crest_db:.1f} dB, 低域比 {low_share_ape:.1f}% (Open版 {low_share_open:.1f}%), クール高域比 {cool_share_ape:.1f}% (Open版 {cool_share_open:.1f}%), 筒共鳴比 {tube_share_ape:.1f}% (Open版 {tube_share_open:.1f}%, Tube版 {tube_share_saved:.1f}%)",
                max_diff_db <= -40.0 and lr_diff_db <= -90.0 and peak_db <= -2.0 and crest_db >= 12.0 and share_pct >= 50.0 and tube_share_ape > tube_share_open and tube_share_ape <= tube_share_saved - 50.0 and low_share_ape >= 1.35 * low_share_open and cool_share_ape >= 1.8 * cool_share_open)
    assert ok


def test_m0_preserved_apeman_open_preset(ctx):
    """(m0) Permanently Preserved 03: APEMAN OPEN (CLASSIC) preset (program 2) must match between
    VST3 and CLI, be 100% bone-dry mono (L == R), stay completely unclipped (peak <= -2.0 dBFS,
    crest >= 12.0 dB), and eliminate 600-1800 Hz plastic-tube resonance compared to 04: APEMAN TUBE."""
    vst_stereo = ctx.out["e2e_preset_apeman_open"].stereo
    vst = ctx.mono("e2e_preset_apeman_open")
    cli = ctx.mono("e2e_cli_preset_apeman_open")
    tube = ctx.mono("e2e_preset_apeman_tube")
    max_diff_db = 20.0 * np.log10(np.max(np.abs(vst - cli)) + 1e-12)
    lr_diff_db = 20.0 * np.log10(np.max(np.abs(vst_stereo[:, 0] - vst_stereo[:, 1])) + 1e-12)
    peak_db = 20.0 * np.log10(np.max(np.abs(vst)) + 1e-12)
    rms_db = 10.0 * np.log10(np.mean(vst ** 2) + 1e-20)
    crest_db = peak_db - rms_db
    spec = np.abs(np.fft.rfft(vst)) ** 2
    spec_tube = np.abs(np.fft.rfft(tube)) ** 2
    freqs = np.fft.rfftfreq(vst.size, 1.0 / ctx.rate)
    total_pwr = np.sum(spec[(freqs >= 80.0) & (freqs <= 8000.0)]) + 1e-18
    total_tube = np.sum(spec_tube[(freqs >= 80.0) & (freqs <= 8000.0)]) + 1e-18
    chip_band_pwr = np.sum(spec[(freqs >= 300.0) & (freqs <= 4200.0)])
    share_pct = 100.0 * chip_band_pwr / total_pwr
    tube_share_open = 100.0 * np.sum(spec[(freqs >= 600.0) & (freqs <= 1800.0)]) / total_pwr
    tube_share_saved = 100.0 * np.sum(spec_tube[(freqs >= 600.0) & (freqs <= 1800.0)]) / total_tube
    low_share_open = 100.0 * np.sum(spec[(freqs >= 80.0) & (freqs < 300.0)]) / total_pwr
    ok = record("m", "プリセット: 03 Apeman Open (永久保存版 Open Direct Bone-Dry)",
                "VST3-CLI差 ≤ -40 dBFS・L-R差 ≤ -90 dBFS・Peak ≤ -2.0 dBFS・Crest ≥ 12 dB・筒共鳴比 ≤ Tube版 - 35pt・低域比 ≥ 10%",
                f"diff {max_diff_db:.1f} dBFS, L-R {lr_diff_db:.1f} dBFS, Peak {peak_db:.2f} dBFS, Crest {crest_db:.1f} dB, 筒共鳴比 {tube_share_open:.1f}% (Tube版 {tube_share_saved:.1f}%), 低域比 {low_share_open:.1f}%",
                max_diff_db <= -40.0 and lr_diff_db <= -90.0 and peak_db <= -2.0 and crest_db >= 12.0 and share_pct >= 50.0 and tube_share_open <= tube_share_saved - 35.0 and low_share_open >= 10.0)
    assert ok


def test_m1_preserved_apeman_tube_preset(ctx):
    """(m1) Preserved 04: APEMAN TUBE (CLEAN CHIP) preset (program 3) must match between VST3 and CLI,
    be 100% bone-dry mono (L == R), stay completely unclipped (peak <= -2.0 dBFS, crest >= 12.0 dB),
    and concentrate energy in the 300-4200 Hz speech chip band (>= 50% of total power)."""
    vst_stereo = ctx.out["e2e_preset_apeman_tube"].stereo
    vst = ctx.mono("e2e_preset_apeman_tube")
    cli = ctx.mono("e2e_cli_preset_apeman_tube")
    max_diff_db = 20.0 * np.log10(np.max(np.abs(vst - cli)) + 1e-12)
    lr_diff_db = 20.0 * np.log10(np.max(np.abs(vst_stereo[:, 0] - vst_stereo[:, 1])) + 1e-12)
    peak_db = 20.0 * np.log10(np.max(np.abs(vst)) + 1e-12)
    rms_db = 10.0 * np.log10(np.mean(vst ** 2) + 1e-20)
    crest_db = peak_db - rms_db
    spec = np.abs(np.fft.rfft(vst)) ** 2
    freqs = np.fft.rfftfreq(vst.size, 1.0 / ctx.rate)
    total_pwr = np.sum(spec[(freqs >= 80.0) & (freqs <= 8000.0)]) + 1e-18
    chip_band_pwr = np.sum(spec[(freqs >= 300.0) & (freqs <= 4200.0)])
    share_pct = 100.0 * chip_band_pwr / total_pwr
    ok = record("m", "プリセット: 04 Apeman Tube (保存済み Clean Chip チューブ共鳴版)",
                "VST3-CLI差 ≤ -40 dBFS・L-R差 ≤ -90 dBFS・Peak ≤ -2.0 dBFS・Crest ≥ 12 dB・0.3–4.2 kHz比率 ≥ 50%",
                f"diff {max_diff_db:.1f} dBFS, L-R {lr_diff_db:.1f} dBFS, Peak {peak_db:.2f} dBFS, Crest {crest_db:.1f} dB, 0.3–4.2kHz比率 {share_pct:.1f}%",
                max_diff_db <= -40.0 and lr_diff_db <= -90.0 and peak_db <= -2.0 and crest_db >= 12.0 and share_pct >= 50.0)
    assert ok


def test_m2_preserved_apeman_grit_preset(ctx):
    """(m2) Preserved 05: APEMAN GRIT (CHIP) preset (program 4) must match between VST3 and CLI,
    remain 100% bone-dry mono (L == R), and retain its driven 8/10-bit chip character."""
    vst_stereo = ctx.out["e2e_preset_apeman_grit"].stereo
    vst = ctx.mono("e2e_preset_apeman_grit")
    cli = ctx.mono("e2e_cli_preset_apeman_grit")
    max_diff_db = 20.0 * np.log10(np.max(np.abs(vst - cli)) + 1e-12)
    lr_diff_db = 20.0 * np.log10(np.max(np.abs(vst_stereo[:, 0] - vst_stereo[:, 1])) + 1e-12)
    spec = np.abs(np.fft.rfft(vst)) ** 2
    freqs = np.fft.rfftfreq(vst.size, 1.0 / ctx.rate)
    total_pwr = np.sum(spec[(freqs >= 80.0) & (freqs <= 8000.0)]) + 1e-18
    chip_band_pwr = np.sum(spec[(freqs >= 300.0) & (freqs <= 4200.0)])
    share_pct = 100.0 * chip_band_pwr / total_pwr
    ok = record("m", "プリセット: 05 Apeman Grit (保存済み Bone-Dry Grit Chip 版)",
                "VST3-CLI差 ≤ -40 dBFS・L-R差 ≤ -90 dBFS (反響ゼロ)・0.3–4.2 kHz比率 ≥ 50%",
                f"diff {max_diff_db:.1f} dBFS, L-R {lr_diff_db:.1f} dBFS, 0.3–4.2kHz比率 {share_pct:.1f}%",
                max_diff_db <= -40.0 and lr_diff_db <= -90.0 and share_pct >= 50.0)
    assert ok


def test_n_preserved_apeman_ambient_preset(ctx):
    """(n) Preserved 06: APEMAN AMBIENT (3xOSC) preset (program 5) must match between VST3 and CLI,
    preserve the stereo BBD chorus width (L-R RMS > -35 dBFS), and project strong F1-F3 formants."""
    vst_stereo = ctx.out["e2e_preset_apeman_ambient"].stereo
    vst = ctx.mono("e2e_preset_apeman_ambient")
    cli = ctx.mono("e2e_cli_preset_apeman_ambient")
    max_diff_db = 20.0 * np.log10(np.max(np.abs(vst - cli)) + 1e-12)
    side_rms_db = 10.0 * np.log10(np.mean((vst_stereo[:, 0] - vst_stereo[:, 1]) ** 2) + 1e-20)
    spec = np.abs(np.fft.rfft(vst)) ** 2
    freqs = np.fft.rfftfreq(vst.size, 1.0 / ctx.rate)
    total_pwr = np.sum(spec[(freqs >= 80.0) & (freqs <= 8000.0)]) + 1e-18
    formant_pwr = np.sum(spec[(freqs >= 500.0) & (freqs <= 5000.0)])
    share_pct = 100.0 * formant_pwr / total_pwr
    ok = record("n", "プリセット: 06 Apeman Ambient (保存済み 3xOsc + BBD コーラス版)",
                "VST3-CLI差 ≤ -40 dBFS・ステレオ差分RMS > -35 dBFS・0.5–5.0 kHz比率 ≥ 35%",
                f"diff {max_diff_db:.1f} dBFS, side RMS {side_rms_db:.1f} dBFS, 0.5–5.0kHz比率 {share_pct:.1f}%",
                max_diff_db <= -40.0 and side_rms_db > -35.0 and share_pct >= 35.0)
    assert ok


def test_o_digital_love_preset(ctx):
    """(o) 11: DIGITAL LOVE preset (program 10, Daft Punk 'Discovery' 2001 Singing Talk-Vocoder)
    must match between VST3, CLI, .vstpreset, and .aupreset, produce wide stereo BBD ensemble width
    (L-R RMS > -30 dBFS), remain cleanly unclipped (peak <= -1.0 dBFS), and project glossy F1-F3 formants (0.5-5.5 kHz >= 60%)."""
    vst_stereo = ctx.out["e2e_preset_digital_love"].stereo
    vst = ctx.mono("e2e_preset_digital_love")
    cli = ctx.mono("e2e_cli_preset_digital_love")
    max_diff_db = 20.0 * np.log10(np.max(np.abs(vst - cli)) + 1e-12)
    side_rms_db = 10.0 * np.log10(np.mean((vst_stereo[:, 0] - vst_stereo[:, 1]) ** 2) + 1e-20)
    peak_db = 20.0 * np.log10(np.max(np.abs(vst_stereo)) + 1e-12)
    spec = np.abs(np.fft.rfft(vst)) ** 2
    freqs = np.fft.rfftfreq(vst.size, 1.0 / ctx.rate)
    total_pwr = np.sum(spec[(freqs >= 80.0) & (freqs <= 8000.0)]) + 1e-18
    formant_pwr = np.sum(spec[(freqs >= 500.0) & (freqs <= 5500.0)])
    share_pct = 100.0 * formant_pwr / total_pwr

    vstpreset_path = E2E / "e2e_vstpreset_digital_love.wav"
    aupreset_path = E2E / "e2e_aupreset_digital_love.wav"
    preset_files_ok = vstpreset_path.exists() and aupreset_path.exists()
    if preset_files_ok:
        vp = ea.load(vstpreset_path).stereo
        ap = ea.load(aupreset_path).stereo
        preset_files_ok = float(np.max(np.abs(vp - vst_stereo))) <= 1e-6 and float(np.max(np.abs(ap - vst_stereo))) <= 1e-6

    ok = record("o", "プリセット: 11 Digital Love (Daft Punk Discovery トークボックス・ボコーダー + .vstpreset/.aupreset 完全一致)",
                "VST3-CLI差 ≤ -40 dBFS・ステレオ差分RMS > -30 dBFS・Peak ≤ -1.0 dBFS・0.5–5.5 kHz比率 ≥ 60%・プリセットファイル一致",
                f"diff {max_diff_db:.1f} dBFS, side RMS {side_rms_db:.1f} dBFS, Peak {peak_db:.2f} dBFS, 0.5–5.5kHz比率 {share_pct:.1f}%, presetFiles={preset_files_ok}",
                max_diff_db <= -40.0 and side_rms_db > -30.0 and peak_db <= -1.0 and share_pct >= 60.0 and preset_files_ok)
    assert ok


def test_p_rydeen_joa_preset(ctx):
    """(p) 14: RYDEEN JOA preset (program 13, KORG PS-3100 KLM-62 3-band vactrol resonator)
    must match between VST3, CLI, .vstpreset, and .aupreset, produce wide stereo BBD/QS-1 spatialization
    (L-R RMS > -35 dBFS), remain cleanly unclipped (peak <= -0.5 dBFS), and project strong KORG PS-3100
    3-band resonator formants (0.3-4.5 kHz >= 45%)."""
    vst_stereo = ctx.out["e2e_preset_rydeen_joa"].stereo
    vst = ctx.mono("e2e_preset_rydeen_joa")
    cli = ctx.mono("e2e_cli_preset_rydeen_joa")
    max_diff_db = 20.0 * np.log10(np.max(np.abs(vst - cli)) + 1e-12)
    side_rms_db = 10.0 * np.log10(np.mean((vst_stereo[:, 0] - vst_stereo[:, 1]) ** 2) + 1e-20)
    peak_db = 20.0 * np.log10(np.max(np.abs(vst_stereo)) + 1e-12)
    spec = np.abs(np.fft.rfft(vst)) ** 2
    freqs = np.fft.rfftfreq(vst.size, 1.0 / ctx.rate)
    total_pwr = np.sum(spec[(freqs >= 80.0) & (freqs <= 8000.0)]) + 1e-18
    formant_pwr = np.sum(spec[(freqs >= 300.0) & (freqs <= 4500.0)])
    share_pct = 100.0 * formant_pwr / total_pwr

    vstpreset_path = E2E / "e2e_vstpreset_rydeen_joa.wav"
    aupreset_path = E2E / "e2e_aupreset_rydeen_joa.wav"
    preset_files_ok = vstpreset_path.exists() and aupreset_path.exists()
    if preset_files_ok:
        vp = ea.load(vstpreset_path).stereo
        ap = ea.load(aupreset_path).stereo
        preset_files_ok = float(np.max(np.abs(vp - vst_stereo))) <= 1e-6 and float(np.max(np.abs(ap - vst_stereo))) <= 1e-6

    ok = record("p", "プリセット: 14 Rydeen Joa (KORG PS-3100 3バンド共鳴器 + .vstpreset/.aupreset 完全一致)",
                "VST3-CLI差 ≤ -40 dBFS・ステレオ差分RMS > -35 dBFS・Peak ≤ -0.5 dBFS・0.3–4.5 kHz比率 ≥ 45%・プリセットファイル一致",
                f"diff {max_diff_db:.1f} dBFS, side RMS {side_rms_db:.1f} dBFS, Peak {peak_db:.2f} dBFS, 0.3–4.5kHz比率 {share_pct:.1f}%, presetFiles={preset_files_ok}",
                max_diff_db <= -40.0 and side_rms_db > -35.0 and peak_db <= -0.5 and share_pct >= 45.0 and preset_files_ok)
    assert ok


def test_q_dance_floor_preset(ctx):
    """(q) 12: DANCE FLOOR preset (Zapp Moog VCO + 430 Hz HPF + EV1823M + 1.6m 2L/c tube talkbox)
    must match between VST3, CLI, .vstpreset, and .aupreset, stay bone-dry mono (L-R RMS <= -70 dBFS),
    preserve 1.5-3.5 kHz horn throat bite above >5 kHz rolloff, and stay cleanly unclipped."""
    vst_stereo = ctx.out["e2e_preset_dance_floor"].stereo
    vst = ctx.mono("e2e_preset_dance_floor")
    cli = ctx.mono("e2e_cli_preset_dance_floor")
    max_diff_db = 20.0 * np.log10(np.max(np.abs(vst - cli)) + 1e-12)
    side_rms_db = 10.0 * np.log10(np.mean((vst_stereo[:, 0] - vst_stereo[:, 1]) ** 2) + 1e-20)
    peak_db = 20.0 * np.log10(np.max(np.abs(vst_stereo)) + 1e-12)
    spec = np.abs(np.fft.rfft(vst)) ** 2
    freqs = np.fft.rfftfreq(vst.size, 1.0 / ctx.rate)
    total_pwr = np.sum(spec[(freqs >= 80.0) & (freqs <= 16000.0)]) + 1e-18
    throat_pwr = np.sum(spec[(freqs >= 1500.0) & (freqs <= 3500.0)])
    high_pwr = np.sum(spec[(freqs > 5000.0) & (freqs <= 16000.0)])
    throat_pct = 100.0 * throat_pwr / total_pwr

    vstpreset_path = E2E / "e2e_vstpreset_dance_floor.wav"
    aupreset_path = E2E / "e2e_aupreset_dance_floor.wav"
    preset_files_ok = vstpreset_path.exists() and aupreset_path.exists()
    if preset_files_ok:
        vp = ea.load(vstpreset_path).stereo
        ap = ea.load(aupreset_path).stereo
        preset_files_ok = float(np.max(np.abs(vp - vst_stereo))) <= 1e-6 and float(np.max(np.abs(ap - vst_stereo))) <= 1e-6

    ok = record("q", "プリセット: 12 Dance Floor (Moog VCO + 430Hz保護HPF + 2L/c 管共鳴 + モノラル + .vstpreset/.aupreset一致)",
                "VST3-CLI差 ≤ -40 dBFS・モノラル L-R ≤ -70 dBFS・Peak ≤ -0.5 dBFS・喉元1.5–3.5kHz > 5kHz上・プリセットファイル一致",
                f"diff {max_diff_db:.1f} dBFS, side RMS {side_rms_db:.1f} dBFS, Peak {peak_db:.2f} dBFS, throat {throat_pct:.1f}%, presetFiles={preset_files_ok}",
                max_diff_db <= -40.0 and side_rms_db <= -70.0 and peak_db <= -0.5 and throat_pct >= 10.0 and throat_pwr > high_pwr and preset_files_ok)
    assert ok


def test_r_computer_love_preset(ctx):
    """(r) 13: COMPUTER LOVE FM preset (Yamaha DX100 Alg.2 + YM3014B DAC + 1.6m tube talkbox)
    must match between VST3, CLI, .vstpreset, and .aupreset, project clear 1-5 kHz FM sidebands (>= 35%),
    and remain cleanly unclipped."""
    vst_stereo = ctx.out["e2e_preset_computer_love"].stereo
    vst = ctx.mono("e2e_preset_computer_love")
    cli = ctx.mono("e2e_cli_preset_computer_love")
    max_diff_db = 20.0 * np.log10(np.max(np.abs(vst - cli)) + 1e-12)
    peak_db = 20.0 * np.log10(np.max(np.abs(vst_stereo)) + 1e-12)
    spec = np.abs(np.fft.rfft(vst)) ** 2
    freqs = np.fft.rfftfreq(vst.size, 1.0 / ctx.rate)
    total_pwr = np.sum(spec[(freqs >= 80.0) & (freqs <= 16000.0)]) + 1e-18
    fm_pwr = np.sum(spec[(freqs >= 1000.0) & (freqs <= 5000.0)])
    fm_pct = 100.0 * fm_pwr / total_pwr

    vstpreset_path = E2E / "e2e_vstpreset_computer_love.wav"
    aupreset_path = E2E / "e2e_aupreset_computer_love.wav"
    preset_files_ok = vstpreset_path.exists() and aupreset_path.exists()
    if preset_files_ok:
        vp = ea.load(vstpreset_path).stereo
        ap = ea.load(aupreset_path).stereo
        preset_files_ok = float(np.max(np.abs(vp - vst_stereo))) <= 1e-6 and float(np.max(np.abs(ap - vst_stereo))) <= 1e-6

    ok = record("r", "プリセット: 13 Computer Love FM (DX100 Alg.2 + YM3014B + 管共鳴 + .vstpreset/.aupreset一致)",
                "VST3-CLI差 ≤ -40 dBFS・Peak ≤ -0.5 dBFS・FM側帯域 1–5 kHz比率 ≥ 35%・プリセットファイル一致",
                f"diff {max_diff_db:.1f} dBFS, Peak {peak_db:.2f} dBFS, FM 1–5kHz比率 {fm_pct:.1f}%, presetFiles={preset_files_ok}",
                max_diff_db <= -40.0 and peak_db <= -0.5 and fm_pct >= 35.0 and preset_files_ok)
    assert ok


def test_s_harder_better_talker_preset(ctx):
    """(s) 15: HARDER BETTER TALKER preset (DigiTech Talker ADSP-2186 LPC-24 NuVo wideband)
    must match between VST3, CLI, .vstpreset, and .aupreset, preserve wideband >2.8 kHz and
    4.5-14.5 kHz NuVo harmonic/consonant extension over Studio Default and Dance Floor Talkbox,
    and stay in a clean audible unclipped level range (-25..-0.5 dBFS)."""
    vst_stereo = ctx.out["e2e_preset_harder_better"].stereo
    vst = ctx.mono("e2e_preset_harder_better")
    cli = ctx.mono("e2e_cli_preset_harder_better")
    df_mono = ctx.mono("e2e_auto_default")
    talkbox_mono = ctx.mono("e2e_preset_dance_floor")
    max_diff_db = 20.0 * np.log10(np.max(np.abs(vst - cli)) + 1e-12)
    peak_db = 20.0 * np.log10(np.max(np.abs(vst_stereo)) + 1e-12)

    def band_pct(sig: np.ndarray, lo: float, hi: float) -> float:
        spec = np.abs(np.fft.rfft(sig)) ** 2
        freqs = np.fft.rfftfreq(sig.size, 1.0 / ctx.rate)
        total = np.sum(spec[(freqs >= 80.0) & (freqs <= 16000.0)]) + 1e-18
        return float(100.0 * np.sum(spec[(freqs >= lo) & (freqs <= hi)]) / total)

    hf_pct = band_pct(vst, 2800.0, 14500.0)
    default_hf_pct = band_pct(df_mono, 2800.0, 14500.0)
    hf45_pct = band_pct(vst, 4500.0, 14500.0)
    talkbox_hf45_pct = band_pct(talkbox_mono, 4500.0, 14500.0)

    vstpreset_path = E2E / "e2e_vstpreset_harder_better.wav"
    aupreset_path = E2E / "e2e_aupreset_harder_better.wav"
    preset_files_ok = vstpreset_path.exists() and aupreset_path.exists()
    if preset_files_ok:
        vp = ea.load(vstpreset_path).stereo
        ap = ea.load(aupreset_path).stereo
        preset_files_ok = float(np.max(np.abs(vp - vst_stereo))) <= 1e-6 and float(np.max(np.abs(ap - vst_stereo))) <= 1e-6

    ok = record("s", "プリセット: 15 Harder Better Talker (DigiTech Talker LPC-24 NuVo + .vstpreset/.aupreset一致)",
                "VST3-CLI差 ≤ -40 dBFS・-25 ≤ Peak ≤ -0.5 dBFS・2.8–14.5 kHz ≥ 1.5% かつ Default比 > 2.0x・4.5–14.5 kHz Talkbox比 > 2.0x・プリセットファイル一致",
                f"diff {max_diff_db:.1f} dBFS, Peak {peak_db:.2f} dBFS, 2.8–14.5k={hf_pct:.2f}% (Def {default_hf_pct:.2f}%), 4.5–14.5k={hf45_pct:.2f}% (TB {talkbox_hf45_pct:.2f}%), presetFiles={preset_files_ok}",
                max_diff_db <= -40.0 and (-25.0 <= peak_db <= -0.5)
                and hf_pct >= 1.5 and hf_pct > 2.0 * default_hf_pct
                and hf45_pct > 2.0 * talkbox_hf45_pct and preset_files_ok)
    assert ok


def test_t_blue_da_ba_dee_preset(ctx):
    """(t) 16: BLUE DA BA DEE preset (Eiffel 65 EuroVocalist TD-PSOLA + G-minor auto pitch)
    must match between VST3, CLI, .vstpreset, and .aupreset, project stereo chorus doubling
    (L-R RMS > -36 dBFS), concentrate vocal formants in 0.4-2.8 kHz (>= 50%) while rolling off
    < 200 Hz chest boominess (<= 15%), and stay cleanly unclipped."""
    vst_stereo = ctx.out["e2e_preset_blue_da_ba_dee"].stereo
    vst = ctx.mono("e2e_preset_blue_da_ba_dee")
    cli = ctx.mono("e2e_cli_preset_blue_da_ba_dee")
    max_diff_db = 20.0 * np.log10(np.max(np.abs(vst - cli)) + 1e-12)
    side_rms_db = 10.0 * np.log10(np.mean((vst_stereo[:, 0] - vst_stereo[:, 1]) ** 2) + 1e-20)
    peak_db = 20.0 * np.log10(np.max(np.abs(vst_stereo)) + 1e-12)

    spec = np.abs(np.fft.rfft(vst)) ** 2
    freqs = np.fft.rfftfreq(vst.size, 1.0 / ctx.rate)
    total = np.sum(spec[(freqs >= 60.0) & (freqs <= 16000.0)]) + 1e-18
    core_pct = 100.0 * np.sum(spec[(freqs >= 400.0) & (freqs <= 2800.0)]) / total
    sub_pct = 100.0 * np.sum(spec[(freqs >= 60.0) & (freqs < 200.0)]) / total

    vstpreset_path = E2E / "e2e_vstpreset_blue_da_ba_dee.wav"
    aupreset_path = E2E / "e2e_aupreset_blue_da_ba_dee.wav"
    preset_files_ok = vstpreset_path.exists() and aupreset_path.exists()
    if preset_files_ok:
        vp = ea.load(vstpreset_path).stereo
        ap = ea.load(aupreset_path).stereo
        preset_files_ok = float(np.max(np.abs(vp - vst_stereo))) <= 1e-6 and float(np.max(np.abs(ap - vst_stereo))) <= 1e-6

    ok = record("t", "プリセット: 16 Blue Da Ba Dee (EuroVocalist TD-PSOLA + .vstpreset/.aupreset一致)",
                "VST3-CLI差 ≤ -40 dBFS・-25 ≤ Peak ≤ -0.5 dBFS・ステレオ差分 > -36 dBFS・0.4–2.8 kHz ≥ 50%・<200 Hz ≤ 15%・プリセットファイル一致",
                f"diff {max_diff_db:.1f} dBFS, Peak {peak_db:.2f} dBFS, side RMS {side_rms_db:.1f} dBFS, 0.4–2.8k={core_pct:.1f}%, <200={sub_pct:.1f}%, presetFiles={preset_files_ok}",
                max_diff_db <= -40.0 and (-25.0 <= peak_db <= -0.5) and side_rms_db > -36.0
                and core_pct >= 50.0 and sub_pct <= 15.0 and preset_files_ok)
    assert ok


def test_user_midi_sanity():
    """Optional (run_e2e.sh --midi file.mid): user melody render passes sanity (a) only."""
    path = E2E / "e2e_manual_usermidi.wav"
    if not path.exists():
        pytest.skip("no user MIDI render (run tests/run_e2e.sh --midi melody.mid)")
    y = ea.load(path).stereo
    peak = 20 * np.log10(np.max(np.abs(y)) + 1e-12)
    ok = record("a", "健全性 e2e_manual_usermidi", "有限値・peak ≤ -0.5 dBFS", f"peak {peak:.2f} dBFS",
                bool(np.all(np.isfinite(y))) and peak <= -0.5)
    assert ok


# ---------------------------------------------------------------- (j) reports
def plot_case(c, name, path):
    import matplotlib

    matplotlib.use("Agg")
    import matplotlib.pyplot as plt
    from scipy import signal

    fig, axes = plt.subplots(2, 1, figsize=(10, 6), sharex=True)
    for ax, x, title in [(axes[0], c.inp.mono, "input: hello_hello.wav (Samantha, -12 dBFS)"),
                         (axes[1], path_mono(path), f"output: {name}.wav")]:
        f, t, sxx = signal.spectrogram(x, fs=c.rate, nperseg=2048, noverlap=1792)
        keep = f <= 8000.0
        ax.pcolormesh(t, f[keep], 10 * np.log10(sxx[keep] + 1e-14), shading="auto", vmin=-130, vmax=-40, cmap="magma")
        ax.set_title(title)
        ax.set_ylabel("Hz")
        for w in c.seg["words"]:
            ax.axvline(w["start"], color="cyan", lw=0.6)
            ax.axvline(w["end"], color="cyan", lw=0.6, ls="--")
    axes[1].set_xlabel("s")
    fig.tight_layout()
    out = REPORTS / f"e2e_hello_{name.removeprefix('e2e_')}.png"
    fig.savefig(out, dpi=90)
    plt.close(fig)


def path_mono(path):
    return ea.load(path).mono


def write_reports(c):
    REPORTS.mkdir(exist_ok=True)
    extra = [E2E / "e2e_manual_usermidi.wav", E2E / "e2e_au_auto_default.wav"]
    for path in [E2E / f"{r}.wav" for r in RENDERS] + [p for p in extra if p.exists()]:
        plot_case(c, path.stem, path)
    seg = c.seg
    w1, w2 = seg["words"]
    passed = sum(r[4] == "PASS" for r in ROWS)
    failed = sum(r[4] == "FAIL" for r in ROWS)
    skipped = sum(r[4] == "SKIP" for r in ROWS)
    lines = [
        "# ROBOVOX-64 E2E テスト結果: 「Hello. Hello.」",
        "",
        f"- 入力: `tests/fixtures/hello_hello.wav`（macOS `say` 音声 **{seg['voice']}**、48 kHz / 16-bit / mono、ピーク -12 dBFS、"
        f"{seg['duration']:.2f} 秒）",
        f"- 区間（エネルギー検出）: Hello1 {w1['start']:.2f}–{w1['end']:.2f} s（音節境界 {w1['syllable_split']:.2f} s）、"
        f"間 {seg['gap']['start']:.2f}–{seg['gap']['end']:.2f} s、Hello2 {w2['start']:.2f}–{w2['end']:.2f} s（音節境界 {w2['syllable_split']:.2f} s）",
        "- 処理系: `robovox_e2e_host` が **ビルド済み VST3 バイナリ**（`build-plugin/.../ROBOVOX-64.vst3`）を "
        "`AudioPluginFormatManager` で読み込み、DAW と同様に 512 サンプルずつ MidiBuffer 付きで処理し、"
        "プラグインが報告するレイテンシ（`getLatencySamples()`、48 kHz で 1696 サンプル = 35.3 ms）を DAW の PDC と同様に補償",
        f"- 集計: PASS {passed} / FAIL {failed} / SKIP {skipped}",
        "",
        "| ID | 基準 | 期待値 | 実測値 | 判定 |",
        "| --- | --- | --- | --- | --- |",
    ]
    cell = lambda v: str(v).replace("|", "\\|")
    lines += [f"| {cid} | {cell(name)} | {cell(exp)} | {cell(meas)} | {res} |"
              for cid, name, exp, meas, res in sorted(ROWS, key=lambda r: r[0])]
    lines += ["", "スペクトログラム（入力 vs 出力）: `reports/e2e_hello_<case>.png`（Git 管理外）", ""]
    (REPORTS / "e2e_hello_summary.md").write_text("\n".join(lines), encoding="utf-8")
