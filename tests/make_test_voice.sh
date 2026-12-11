#!/usr/bin/env bash
# Generates tests/fixtures/voice.wav (48 kHz, 16-bit, mono) with macOS `say` + `afconvert`.
# Uses original phrases / song titles only (Governor amendment A1).
set -euo pipefail

TESTS_DIR="$(cd "$(dirname "$0")" && pwd)"
FIXTURES="$TESTS_DIR/fixtures"
PHRASE="Hello human. System online. Electronic apeman. Communication."
mkdir -p "$FIXTURES"

VOICE_ARGS=()
if say -v '?' | grep -q '^Fred '; then
    VOICE_ARGS=(-v Fred)
fi

TMP_AIFF="$FIXTURES/voice_raw.aiff"
say ${VOICE_ARGS[@]+"${VOICE_ARGS[@]}"} -o "$TMP_AIFF" "$PHRASE"
afconvert -f WAVE -d LEI16@48000 -c 1 "$TMP_AIFF" "$FIXTURES/voice.wav"
rm -f "$TMP_AIFF"
echo "fixture: $FIXTURES/voice.wav (voice: ${VOICE_ARGS[1]:-default})"
