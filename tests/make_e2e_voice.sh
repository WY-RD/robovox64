#!/usr/bin/env bash
# Generates the E2E test voice: tests/fixtures/hello_hello.wav (48 kHz, 16-bit, mono, -12 dBFS peak)
# and tests/fixtures/hello_hello.json (energy-detected word / syllable boundaries).
# Voice: Samantha (natural prosody with pitch movement) if installed, else the system default.
set -euo pipefail

TESTS_DIR="$(cd "$(dirname "$0")" && pwd)"
PROJECT="$(cd "$TESTS_DIR/.." && pwd)"
FIXTURES="$TESTS_DIR/fixtures"
PYTHON="${PYTHON:-$PROJECT/.venv/bin/python}"
PHRASE="Hello. Hello."
mkdir -p "$FIXTURES"

VOICE="default"
VOICE_ARGS=()
if say -v '?' | grep -q '^Samantha '; then
    VOICE="Samantha"
    VOICE_ARGS=(-v Samantha)
fi

RAW_AIFF="$FIXTURES/hello_raw.aiff"
RAW_WAV="$FIXTURES/hello_raw.wav"
say ${VOICE_ARGS[@]+"${VOICE_ARGS[@]}"} -o "$RAW_AIFF" "$PHRASE"
afconvert -f WAVE -d LEI16@48000 -c 1 "$RAW_AIFF" "$RAW_WAV"
"$PYTHON" "$TESTS_DIR/e2e_segment.py" "$RAW_WAV" "$FIXTURES/hello_hello.wav" "$FIXTURES/hello_hello.json" \
    --voice "$VOICE" --phrase "$PHRASE"
rm -f "$RAW_AIFF" "$RAW_WAV"
