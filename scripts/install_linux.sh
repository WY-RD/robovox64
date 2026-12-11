#!/usr/bin/env bash
# ==============================================================================
# ROBOVOX-64 Linux Installer
#   Installs VST3, Standalone binary, CLI, presets, and Song Profiler assets
#   relative to the extracted package directory.
# ==============================================================================
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"

VST3_SRC="$SCRIPT_DIR/ROBOVOX-64.vst3"
APP_SRC="$SCRIPT_DIR/ROBOVOX-64"
CLI_SRC="$SCRIPT_DIR/robovox_cli"
VSTPRESET_SRC="$SCRIPT_DIR/presets/vst3"
PROFILE_SRC="$SCRIPT_DIR/presets/profiles"
AUDITION_SRC="$SCRIPT_DIR/presets/audition"
PROFILER_TOOLS_SRC="$SCRIPT_DIR/profiler/tools/robovox_profiler"
PROFILER_REQ_SRC="$SCRIPT_DIR/profiler/requirements.txt"

VST3_DST="${HOME}/.vst3"
BIN_DST="${HOME}/.local/bin"
SHARE_DST="${HOME}/.local/share/ROBOVOX-64"
FACTORY_DST="${SHARE_DST}/Factory"
USER_PROFILES_DST="${SHARE_DST}/User"
SHARE_AUDITION_DST="${SHARE_DST}/audition"
XDG_CFG="${XDG_CONFIG_HOME:-$HOME/.config}"
PROFILER_DST="${XDG_CFG}/Jarvis Lab/ROBOVOX-64/profiler"

echo "--------------------------------------------------"
echo "  ROBOVOX-64 Linux Installer"
echo "  Jarvis Lab - Voice-Input Robot Vocoder"
echo "--------------------------------------------------"

if [ ! -d "$VST3_SRC" ]; then
    echo "Error: Missing VST3 bundle at $VST3_SRC" >&2
    exit 1
fi

echo "[1/4] Installing VST3 plugin to $VST3_DST/ROBOVOX-64.vst3 ..."
mkdir -p "$VST3_DST"
cp -a "$VST3_SRC" "$VST3_DST/"

echo "[2/4] Installing Standalone binary and CLI to $BIN_DST ..."
mkdir -p "$BIN_DST"
if [ -f "$APP_SRC" ]; then
    install -m 755 "$APP_SRC" "$BIN_DST/ROBOVOX-64"
fi
if [ -f "$CLI_SRC" ]; then
    install -m 755 "$CLI_SRC" "$BIN_DST/robovox_cli"
fi

echo "[3/4] Installing Factory VST3 Presets & User Profiles..."
mkdir -p "$FACTORY_DST" "$USER_PROFILES_DST" "$SHARE_AUDITION_DST"
if [ -d "$VSTPRESET_SRC" ]; then
    cp -f "$VSTPRESET_SRC"/*.vstpreset "$FACTORY_DST/" 2>/dev/null || true
fi
if [ -d "$PROFILE_SRC" ]; then
    cp -f "$PROFILE_SRC"/*.rvxprofile.json "$USER_PROFILES_DST/" 2>/dev/null || true
fi
if [ -d "$AUDITION_SRC" ]; then
    cp -f "$AUDITION_SRC"/*.wav "$SHARE_AUDITION_DST/" 2>/dev/null || true
fi

echo "[4/4] Installing Song Profiler worker to $PROFILER_DST ..."
mkdir -p "$PROFILER_DST/tools/robovox_profiler" "$PROFILER_DST/audition"
if [ -d "$PROFILER_TOOLS_SRC" ]; then
    cp -a "$PROFILER_TOOLS_SRC/." "$PROFILER_DST/tools/robovox_profiler/"
fi
if [ -f "$PROFILER_REQ_SRC" ]; then
    cp -f "$PROFILER_REQ_SRC" "$PROFILER_DST/requirements.txt"
fi
if [ -f "$CLI_SRC" ]; then
    install -m 755 "$CLI_SRC" "$PROFILER_DST/robovox_cli"
fi
if [ -d "$AUDITION_SRC" ]; then
    cp -f "$AUDITION_SRC"/*.wav "$PROFILER_DST/audition/" 2>/dev/null || true
fi

echo "--------------------------------------------------"
echo "  SUCCESS: ROBOVOX-64 installed!"
echo "--------------------------------------------------"
echo "  - VST3:          $VST3_DST/ROBOVOX-64.vst3"
echo "  - Standalone:    $BIN_DST/ROBOVOX-64"
echo "  - CLI:           $BIN_DST/robovox_cli"
echo "  - User Profiles: $USER_PROFILES_DST"
echo "  - Profiler Dir:  $PROFILER_DST"
echo "--------------------------------------------------"
