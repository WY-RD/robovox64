#!/usr/bin/env bash
# Builds the DSP CLI and renders AUTO / MANUAL demos from tests/fixtures/voice.wav into build/.
set -euo pipefail

PROJECT="$(cd "$(dirname "$0")/.." && pwd)"
BUILD="$PROJECT/build"
export PATH="/opt/homebrew/bin:$PATH"

cmake -S "$PROJECT" -B "$BUILD" -G Ninja -DCMAKE_BUILD_TYPE=Release -DROBOVOX_BUILD_PLUGIN=OFF >/dev/null
cmake --build "$BUILD"

VOICE="$PROJECT/tests/fixtures/voice.wav"
[[ -f "$VOICE" ]] || "$PROJECT/tests/make_test_voice.sh"

CLI="$BUILD/robovox_cli"
COMMON=(--in "$VOICE" --normalize-input -12)

"$CLI" "${COMMON[@]}" --out "$BUILD/demo_auto.wav" --mode auto
"$CLI" "${COMMON[@]}" --out "$BUILD/demo_auto_r05.wav" --mode auto --robot 0.5
"$CLI" "${COMMON[@]}" --out "$BUILD/demo_auto_r1.wav" --mode auto --robot 1.0
"$CLI" "${COMMON[@]}" --out "$BUILD/demo_manual_fm.wav" --mode manual --chord Fm --random-blocks 42
"$CLI" "${COMMON[@]}" --out "$BUILD/demo_manual_fm_q4.wav" --mode manual --chord Fm --resonance 4
