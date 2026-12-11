#!/usr/bin/env python3
"""Export and verify all 16 ROBOVOX-64 factory presets (.aupreset, .vstpreset, factory_presets.json)."""
import hashlib
import json
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

PROJECT_ROOT = Path(__file__).resolve().parent.parent
BUILD_DIR = PROJECT_ROOT / "build"
BUILD_PLUGIN = PROJECT_ROOT / "build-plugin"
PRESETS_DIR = PROJECT_ROOT / "presets"
AU_DIR = PRESETS_DIR / "au"
VST3_DIR = PRESETS_DIR / "vst3"
DEMO_PRESETS_DIR = PROJECT_ROOT / "demo_audio" / "presets"
PRESETS_HEADER = PROJECT_ROOT / "src" / "dsp" / "RobovoxPresets.h"

PRESET_SLUGS = [
    "01_studio_default",
    "02_cyber_primate",
    "03_primate_open",
    "04_primate_tube",
    "05_primate_grit",
    "06_primate_ambient",
    "07_primate_midi",
    "08_techno_bistro",
    "09_phoneme_raw",
    "10_dusseldorf_strings",
    "11_love_digital",
    "12_funk_floor",
    "13_mainframe_love",
    "14_thunder_cry",
    "15_faster_stronger",
    "16_euro_blue",
]

# Keep historical golden WAV filenames unchanged for strict Bit-Exact SHA256 verification.
DEMO_WAV_SLUGS = [
    "01_studio_default",
    "02_electronic_apeman",
    "03_apeman_open",
    "04_apeman_tube",
    "05_apeman_grit",
    "06_apeman_ambient",
    "07_apeman_midi",
    "08_electric_cafe",
    "09_votrax_raw",
    "10_kling_klang_strings",
    "11_digital_love",
    "12_dance_floor",
    "13_computer_love",
    "14_rydeen_joa",
    "15_harder_better_talker",
    "16_blue_da_ba_dee",
]

CARRIER_MODEL_TO_CHOICE = {
    "Auto": "AUTO",
    "Osc3x": "3xOSC",
    "SpeechLsi": "CHIP LSI",
    "MoogTalk": "ANALOG TB",
    "Dx100Fm": "4-OP FM",
    "KorgFormant": "3-BAND RES",
    "DigitechTalker": "LPC-24 TALK",
    "EuroVocalist": "EURO VOCALIST",
}

CLI_CARRIER_TO_MODEL = {
    "auto": "Auto",
    "3xosc": "Osc3x",
    "osc3x": "Osc3x",
    "lsi": "SpeechLsi",
    "speechlsi": "SpeechLsi",
    "moog": "MoogTalk",
    "moogtalk": "MoogTalk",
    "fm": "Dx100Fm",
    "dx100fm": "Dx100Fm",
    "korg": "KorgFormant",
    "korgformant": "KorgFormant",
    "talker": "DigitechTalker",
    "digitechtalker": "DigitechTalker",
    "digitech": "DigitechTalker",
    "lpc24": "DigitechTalker",
    "nuvo": "DigitechTalker",
    "hbfs": "DigitechTalker",
    "vocalist": "EuroVocalist",
    "eurovocalist": "EuroVocalist",
    "blue": "EuroVocalist",
    "eiffel65": "EuroVocalist",
}


def sha256_file(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def parse_header_carrier_models(header_path: Path, expected_count: int) -> list[str]:
    """Extract CarrierModel::<Enum> per preset block in RobovoxPresets.h (defaults to 'Auto' when omitted)."""
    text = header_path.read_text(encoding="utf-8")
    blocks = re.findall(r"RobovoxParams\s*\{([^}]*)\}", text, flags=re.DOTALL)
    if len(blocks) != expected_count:
        raise RuntimeError(
            f"Expected {expected_count} RobovoxParams blocks in {header_path.name}, found {len(blocks)}"
        )
    models: list[str] = []
    for blk in blocks:
        m = re.search(r"CarrierModel::([A-Za-z0-9_]+)", blk)
        models.append(m.group(1) if m else "Auto")
    return models


def load_presets_from_cli() -> list[dict]:
    cli_candidates = [
        BUILD_PLUGIN / "robovox_cli",
        BUILD_DIR / "robovox_cli",
    ]
    cli_bin = next((c for c in cli_candidates if c.is_file()), None)
    if cli_bin is None:
        raise FileNotFoundError("robovox_cli not found in build-plugin/ or build/. Build first.")
    res = subprocess.run([str(cli_bin), "--presets-json"], check=True, capture_output=True, text=True)
    items = json.loads(res.stdout)
    if len(items) != len(PRESET_SLUGS):
        raise RuntimeError(f"Expected {len(PRESET_SLUGS)} presets from --presets-json, got {len(items)}")

    header_models = parse_header_carrier_models(PRESETS_HEADER, len(PRESET_SLUGS))
    presets = []
    for idx, raw in enumerate(items):
        slug = PRESET_SLUGS[idx]
        carrier_model = header_models[idx]
        if "carrierModel" in raw and raw["carrierModel"] in CARRIER_MODEL_TO_CHOICE:
            carrier_model = raw["carrierModel"]
        elif "carrier" in raw:
            mapped = CLI_CARRIER_TO_MODEL.get(str(raw["carrier"]).lower().replace("_", ""))
            if mapped:
                carrier_model = mapped
        if carrier_model not in CARRIER_MODEL_TO_CHOICE:
            raise RuntimeError(f"Unknown CarrierModel '{carrier_model}' at preset {idx}")

        presets.append(
            {
                "index": idx,
                "slug": slug,
                "id": raw["id"],
                "name": raw["name"],
                "shortName": raw["shortName"],
                "carrierModel": carrier_model,
                "params": {
                    "mode": str(raw["mode"]).upper(),
                    "character": str(raw["character"]).upper(),
                    "carrier": CARRIER_MODEL_TO_CHOICE[carrier_model],
                    "robot": round(float(raw["robot"]), 4),
                    "resonance": round(float(raw["resonance"]), 4),
                    "datarate": round(float(raw["datarate"]), 4),
                    "formant": round(float(raw["formant"]), 4),
                    "consonant": round(float(raw["consonant"]), 4),
                    "crush": round(float(raw["crush"]), 4),
                    "chorus": round(float(raw["chorus"]), 4),
                    "mix": round(float(raw["mix"]), 4),
                    "output": round(float(raw["output"]), 4),
                },
            }
        )
    return presets


def main() -> int:
    plugin_tests = BUILD_PLUGIN / "robovox_plugin_tests_artefacts" / "Release" / "robovox_plugin_tests"
    e2e_host = BUILD_PLUGIN / "robovox_e2e_host_artefacts" / "Release" / "robovox_e2e_host"
    vst3_bundle = BUILD_PLUGIN / "Robovox64_artefacts" / "Release" / "VST3" / "ROBOVOX-64.vst3"

    AU_DIR.mkdir(parents=True, exist_ok=True)
    VST3_DIR.mkdir(parents=True, exist_ok=True)

    with tempfile.TemporaryDirectory(prefix="robovox_export_user_") as tmp_user_dir:
        iso_env = {**os.environ, "ROBOVOX_USER_PRESETS_DIR": tmp_user_dir}
        subprocess.run([str(plugin_tests), "--export-au-presets", str(AU_DIR)], check=True, cwd=str(PROJECT_ROOT), env=iso_env)
        subprocess.run(
            [str(e2e_host), "--format", "vst3", "--plugin", str(vst3_bundle), "--export-vstpresets", str(VST3_DIR)],
            check=True,
            cwd=str(PROJECT_ROOT),
            env=iso_env,
        )

    factory_presets = load_presets_from_cli()
    manifest_entries = []
    for idx, entry in enumerate(factory_presets):
        slug = entry["slug"]
        wav_slug = DEMO_WAV_SLUGS[idx]
        au_file = AU_DIR / f"{slug}.aupreset"
        vst3_file = VST3_DIR / f"{slug}.vstpreset"
        wav_file = DEMO_PRESETS_DIR / f"{wav_slug}.wav"
        if not au_file.is_file() or not vst3_file.is_file() or not wav_file.is_file():
            raise RuntimeError(f"Missing preset artifact for {slug} (wav={wav_slug})")
        manifest_entries.append(
            {
                **entry,
                "auPreset": f"presets/au/{slug}.aupreset",
                "auPresetSha256": sha256_file(au_file),
                "vstPreset": f"presets/vst3/{slug}.vstpreset",
                "vstPresetSha256": sha256_file(vst3_file),
                "demoWav": f"demo_audio/presets/{wav_slug}.wav",
                "demoWavSha256": sha256_file(wav_file),
            }
        )

    manifest = {
        "pluginName": "ROBOVOX-64",
        "manufacturer": "Jarvis Lab",
        "bundleId": "com.jarvislab.robovox64",
        "auType": "aumf",
        "auSubtype": "Rv64",
        "auManufacturer": "Jrvs",
        "presetCount": len(manifest_entries),
        "presets": manifest_entries,
    }
    manifest_path = PRESETS_DIR / "factory_presets.json"
    manifest_path.write_text(json.dumps(manifest, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    print(f"Wrote manifest with {len(manifest_entries)} presets to {manifest_path.relative_to(PROJECT_ROOT)}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
