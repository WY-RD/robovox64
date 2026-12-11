#!/usr/bin/env bash
# End-to-end test of the BUILT plugin binaries with the "Hello. Hello." voice.
#   tests/run_e2e.sh [--midi path/to/melody.mid] [--skip-build]
# Renders into build-plugin/e2e/ through robovox_e2e_host (VST3 bundle; AU when the registered
# component is reachable), plus a robovox_cli render for parity, then runs tests/test_e2e_hello.py.
set -euo pipefail

PROJECT="$(cd "$(dirname "$0")/.." && pwd)"
BUILD="$PROJECT/build-plugin"
OUT="$BUILD/e2e"
PYTHON="${PYTHON:-$PROJECT/.venv/bin/python}"
export PATH="/opt/homebrew/bin:$PATH"

USER_MIDI=""
SKIP_BUILD=0
while [[ $# -gt 0 ]]; do
    case "$1" in
        --midi) USER_MIDI="$(cd "$(dirname "$2")" && pwd)/$(basename "$2")"; shift 2 ;;
        --skip-build) SKIP_BUILD=1; shift ;;
        *) echo "usage: $0 [--midi melody.mid] [--skip-build]" >&2; exit 1 ;;
    esac
done

if [[ $SKIP_BUILD -eq 0 ]]; then
    cmake -S "$PROJECT" -B "$BUILD" -G Ninja -DCMAKE_BUILD_TYPE=Release -DROBOVOX_BUILD_PLUGIN=ON >/dev/null
    cmake --build "$BUILD"
fi

"$PROJECT/tests/make_e2e_voice.sh"
VOICE="$PROJECT/tests/fixtures/hello_hello.wav"
SEGMENTS="$PROJECT/tests/fixtures/hello_hello.json"
HOST="$BUILD/robovox_e2e_host_artefacts/Release/robovox_e2e_host"
VST3="$BUILD/Robovox64_artefacts/Release/VST3/ROBOVOX-64.vst3"
CLI="$BUILD/robovox_cli"
rm -rf "$OUT" && mkdir -p "$OUT"

vst3() { local name="$1"; shift; "$HOST" --format vst3 --plugin "$VST3" --in "$VOICE" --out "$OUT/$name.wav" "$@"; }

# Original test melody in F minor, one note per syllable "Hel-lo Hel-lo": F3 C4 Eb4 C4.
MELODY="$("$PYTHON" - "$SEGMENTS" <<'EOF'
import json, sys
seg = json.load(open(sys.argv[1]))
notes = [53, 60, 63, 60]
print(",".join(f"{a:.3f}:{n}:{b - a:.3f}" for (a, b), n in zip(seg["syllables"], notes)))
EOF
)"

vst3 e2e_auto_default
vst3 e2e_auto_r1 --param robot=1
vst3 e2e_auto_r0 --param robot=0
vst3 e2e_auto_retro --character retro
vst3 e2e_preset_apeman --preset apeman
vst3 e2e_preset_apeman_open --preset apeman_open
vst3 e2e_preset_apeman_tube --preset apeman_tube
vst3 e2e_preset_apeman_grit --preset apeman_grit
vst3 e2e_preset_apeman_ambient --preset apeman_ambient
vst3 e2e_preset_digital_love --preset digital_love
vst3 e2e_vstpreset_digital_love --preset-file "$PROJECT/presets/vst3/11_digital_love.vstpreset"
vst3 e2e_aupreset_digital_love --preset-file "$PROJECT/presets/au/11_digital_love.aupreset"
vst3 e2e_preset_dance_floor --preset dance_floor
vst3 e2e_vstpreset_dance_floor --preset-file "$PROJECT/presets/vst3/12_dance_floor.vstpreset"
vst3 e2e_aupreset_dance_floor --preset-file "$PROJECT/presets/au/12_dance_floor.aupreset"
vst3 e2e_preset_computer_love --preset computer_love
vst3 e2e_vstpreset_computer_love --preset-file "$PROJECT/presets/vst3/13_computer_love.vstpreset"
vst3 e2e_aupreset_computer_love --preset-file "$PROJECT/presets/au/13_computer_love.aupreset"
vst3 e2e_preset_rydeen_joa --preset rydeen_joa
vst3 e2e_vstpreset_rydeen_joa --preset-file "$PROJECT/presets/vst3/14_rydeen_joa.vstpreset"
vst3 e2e_aupreset_rydeen_joa --preset-file "$PROJECT/presets/au/14_rydeen_joa.aupreset"
vst3 e2e_preset_harder_better --preset harder_better
vst3 e2e_vstpreset_harder_better --preset-file "$PROJECT/presets/vst3/15_harder_better_talker.vstpreset"
vst3 e2e_aupreset_harder_better --preset-file "$PROJECT/presets/au/15_harder_better_talker.aupreset"
vst3 e2e_preset_blue_da_ba_dee --preset blue_da_ba_dee
vst3 e2e_vstpreset_blue_da_ba_dee --preset-file "$PROJECT/presets/vst3/16_blue_da_ba_dee.vstpreset"
vst3 e2e_aupreset_blue_da_ba_dee --preset-file "$PROJECT/presets/au/16_blue_da_ba_dee.aupreset"
vst3 e2e_manual_fm --param mode=1 --notes 53,56,60
vst3 e2e_manual_nonotes --param mode=1
vst3 e2e_auto_block1 --block 1
vst3 e2e_manual_melody --param mode=1 --note-seq "$MELODY"
"$CLI" --in "$VOICE" --out "$OUT/e2e_cli_auto_default.wav" --mode auto
"$CLI" --in "$VOICE" --out "$OUT/e2e_cli_auto_retro.wav" --mode auto --character retro
"$CLI" --in "$VOICE" --out "$OUT/e2e_cli_preset_apeman.wav" --preset apeman
"$CLI" --in "$VOICE" --out "$OUT/e2e_cli_preset_apeman_open.wav" --preset apeman_open
"$CLI" --in "$VOICE" --out "$OUT/e2e_cli_preset_apeman_tube.wav" --preset apeman_tube
"$CLI" --in "$VOICE" --out "$OUT/e2e_cli_preset_apeman_grit.wav" --preset apeman_grit
"$CLI" --in "$VOICE" --out "$OUT/e2e_cli_preset_apeman_ambient.wav" --preset apeman_ambient
"$CLI" --in "$VOICE" --out "$OUT/e2e_cli_preset_digital_love.wav" --preset digital_love
"$CLI" --in "$VOICE" --out "$OUT/e2e_cli_preset_dance_floor.wav" --preset dance_floor
"$CLI" --in "$VOICE" --out "$OUT/e2e_cli_preset_computer_love.wav" --preset computer_love
"$CLI" --in "$VOICE" --out "$OUT/e2e_cli_preset_rydeen_joa.wav" --preset rydeen_joa
"$CLI" --in "$VOICE" --out "$OUT/e2e_cli_preset_harder_better.wav" --preset harder_better
"$CLI" --in "$VOICE" --out "$OUT/e2e_cli_preset_blue_da_ba_dee.wav" --preset blue_da_ba_dee
if [[ -n "$USER_MIDI" ]]; then
    vst3 e2e_manual_usermidi --param mode=1 --midi "$USER_MIDI"
fi

# AU: resolved through the system component registry (aumf Rv64 Jrvs), which a sandboxed
# process may not be able to read. Sync the freshly built AU bundle into the user's Components
# folder when writable so AU vs VST3 parity never compares against a stale prior installation.
AU_BUILT="$BUILD/Robovox64_artefacts/Release/AU/ROBOVOX-64.component"
AU_USER_DIR="$HOME/Library/Audio/Plug-Ins/Components"
if [[ -d "$AU_BUILT" && -d "$AU_USER_DIR" && -w "$AU_USER_DIR" ]]; then
    rm -rf "$AU_USER_DIR/ROBOVOX-64.component" 2>/dev/null || true
    cp -R "$AU_BUILT" "$AU_USER_DIR/ROBOVOX-64.component" 2>/dev/null || true
    codesign --force --deep --sign - "$AU_USER_DIR/ROBOVOX-64.component" >/dev/null 2>&1 || true
fi
set +e
AU_LOG="$("$HOST" --format au --in "$VOICE" --out "$OUT/e2e_au_auto_default.wav" 2>&1)"
AU_EXIT=$?
set -e
echo "$AU_LOG"
printf 'exit=%d\n%s\n' "$AU_EXIT" "$AU_LOG" > "$OUT/au_status.txt"
if [[ $AU_EXIT -ne 0 && $AU_EXIT -ne 3 ]]; then
    echo "AU render failed with exit $AU_EXIT" >&2
    exit "$AU_EXIT"
fi

"$PYTHON" -m pytest "$PROJECT/tests/test_e2e_hello.py" -v
