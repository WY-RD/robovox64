#!/usr/bin/env python3
"""
Playback helper for ROBOVOX-64 "Electronic Ape Man" & "Rydeen Joa" 15-Preset Showcase.
Usage:
  python3 scripts/play_apeman_showcase.py                      # Play full 15-preset showcase
  python3 scripts/play_apeman_showcase.py --preset 15          # Play preset 15 (Announcement + Vocoder)
  python3 scripts/play_apeman_showcase.py --preset rydeen_joa  # Play by preset name/alias (rydeen, ymo, joa)
  python3 scripts/play_apeman_showcase.py --preset 2 --robot   # Play vocoder robot sound only (skip announcement)
  python3 scripts/play_apeman_showcase.py --joa                # Play dedicated 14: RYDEEN JOA shout (rydeen_joa_shout.wav)
  python3 scripts/play_apeman_showcase.py --raw                # Play raw vocal input
  python3 scripts/play_apeman_showcase.py --list               # List available preset tracks (silent verification)
"""

import os
import subprocess
import sys

PROJECT_DIR = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SHOWCASE_DIR = os.path.join(PROJECT_DIR, "demo_audio", "apeman_showcase")
MASTER_WAV = os.path.join(PROJECT_DIR, "demo_audio", "robovox_apeman_showcase_all_presets.wav")
RAW_WAV = os.path.join(SHOWCASE_DIR, "raw_voice_electronic_apeman.wav")
JOA_SHOUT_WAV = os.path.join(SHOWCASE_DIR, "rydeen_joa_shout.wav")

PRESET_KEYS = [
    "default",
    "apeman",
    "apeman_open",
    "apeman_tube",
    "apeman_grit",
    "apeman_ambient",
    "apeman_midi",
    "electric_cafe",
    "votrax_raw",
    "kling_klang",
    "digital_love",
    "dance_floor",
    "computer_love",
    "rydeen_joa",
    "harder_better",
    "blue_da_ba_dee",
]

ALIASES = {
    "daft_punk": "digital_love",
    "discovery": "digital_love",
    "zapp": "dance_floor",
    "roger": "dance_floor",
    "troutman": "dance_floor",
    "comp_love": "computer_love",
    "fm_talkbox": "computer_love",
    "rydeen": "rydeen_joa",
    "ymo": "rydeen_joa",
    "joa": "rydeen_joa",
    "hbfs": "harder_better",
    "talker": "harder_better",
    "digitech": "harder_better",
    "nuvo": "harder_better",
    "lpc24": "harder_better",
    "blue": "blue_da_ba_dee",
    "blue65": "blue_da_ba_dee",
    "im_blue": "blue_da_ba_dee",
    "eiffel": "blue_da_ba_dee",
    "eiffel65": "blue_da_ba_dee",
    "vocalist": "blue_da_ba_dee",
}


def list_presets():
    print("ROBOVOX-64 'Electronic Ape Man' 15-Preset Showcase Tracks:")
    print("--------------------------------------------------------------------------------")
    for idx, key in enumerate(PRESET_KEYS, 1):
        combo = os.path.join(SHOWCASE_DIR, f"preset_{idx:02d}_{key}.wav")
        voc = os.path.join(SHOWCASE_DIR, f"vocoder_{idx:02d}_{key}.wav")
        combo_status = "OK" if os.path.exists(combo) else "MISSING"
        voc_status = "OK" if os.path.exists(voc) else "MISSING"
        print(f"  [{idx:02d}] {key:18s} | Full: [{combo_status}] | Robot Only: [{voc_status}]")
    print("--------------------------------------------------------------------------------")
    print(f"Master full showcase: {os.path.basename(MASTER_WAV)} ({'OK' if os.path.exists(MASTER_WAV) else 'MISSING'})")
    print(f"Rydeen Joa! shout:    {os.path.basename(JOA_SHOUT_WAV)} ({'OK' if os.path.exists(JOA_SHOUT_WAV) else 'MISSING'})")
    print(f"Raw voice input:      {os.path.basename(RAW_WAV)} ({'OK' if os.path.exists(RAW_WAV) else 'MISSING'})")


def play(path, label=""):
    if not os.path.exists(path):
        print(f"Error: File not found: {path}", file=sys.stderr)
        sys.exit(1)
    tag = f" ({label})" if label else ""
    print(f"Playing: {os.path.basename(path)}{tag} (Press Ctrl+C to stop)...")
    try:
        subprocess.run(["afplay", path], check=True)
    except KeyboardInterrupt:
        print("\nPlayback stopped by user.")
    except Exception as e:
        print(f"Playback error: {e}", file=sys.stderr)


def resolve_preset_file(arg_val: str, robot_only: bool) -> str:
    target_idx = None
    target_key = None
    try:
        idx = int(arg_val)
        if 1 <= idx <= len(PRESET_KEYS):
            target_idx = idx
            target_key = PRESET_KEYS[idx - 1]
    except ValueError:
        pass

    if target_key is None:
        cleaned = arg_val.lower().replace("-", "_")
        cleaned = ALIASES.get(cleaned, cleaned)
        for i, k in enumerate(PRESET_KEYS, 1):
            if cleaned == k or cleaned in k:
                target_idx = i
                target_key = k
                break

    if target_idx is None or target_key is None:
        print(f"Error: Unknown preset '{arg_val}'. Use 1..14 or one of:\n  {', '.join(PRESET_KEYS)}", file=sys.stderr)
        sys.exit(1)

    prefix = "vocoder" if robot_only else "preset"
    return os.path.join(SHOWCASE_DIR, f"{prefix}_{target_idx:02d}_{target_key}.wav")


def main():
    args = sys.argv[1:]
    if "--list" in args or "-l" in args:
        list_presets()
        return

    if "--raw" in args:
        play(RAW_WAV, label="Raw Voice (Samantha)")
        return

    if "--joa" in args:
        play(JOA_SHOUT_WAV, label="14: RYDEEN JOA ('ジョア！ / Joa!')")
        return

    robot_only = "--robot" in args or "--robot-only" in args or "--vocoder-only" in args

    if "--preset" in args or "-p" in args:
        flag = "--preset" if "--preset" in args else "-p"
        try:
            val = args[args.index(flag) + 1]
        except IndexError:
            print("Usage: --preset <1..14|name> [--robot-only]", file=sys.stderr)
            sys.exit(1)
        path = resolve_preset_file(val, robot_only)
        mode_label = "Robot Vocoder Only" if robot_only else "Announcement + Robot Vocoder"
        play(path, label=mode_label)
        return

    if "--master" in args:
        play(MASTER_WAV, label="Master Full 14 Presets Showcase")
        return

    # Default: play all 14 presets sequentially with realtime progress
    print("================================================================================", flush=True)
    print("ROBOVOX-64 14-Preset Continuous Showcase Playback (Total 14 Presets, ~4m 07s)", flush=True)
    print("================================================================================", flush=True)
    for idx, key in enumerate(PRESET_KEYS, 1):
        combo = os.path.join(SHOWCASE_DIR, f"preset_{idx:02d}_{key}.wav")
        if not os.path.exists(combo):
            print(f"Error: Track missing: {combo}", file=sys.stderr, flush=True)
            sys.exit(1)
        print(f"[{idx:02d}/14] Playing Preset {idx:02d}: {key.upper()} ({os.path.basename(combo)})...", flush=True)
        try:
            subprocess.run(["afplay", combo], check=True)
        except KeyboardInterrupt:
            print("\nPlayback stopped by user.", flush=True)
            return
        except Exception as e:
            print(f"Playback error: {e}", file=sys.stderr, flush=True)
            return
    print("================================================================================", flush=True)
    print("[SUCCESS] All 14 presets continuous playback completed successfully!", flush=True)
    print("================================================================================", flush=True)


if __name__ == "__main__":
    main()
