#!/bin/bash
# ==============================================================================
# ROBOVOX-64 Uninstaller for macOS
# ==============================================================================
set -e

echo "--------------------------------------------------"
echo "  ROBOVOX-64 Uninstaller"
echo "--------------------------------------------------"

VST3_FILE="$HOME/Library/Audio/Plug-Ins/VST3/ROBOVOX-64.vst3"
AU_FILE="$HOME/Library/Audio/Plug-Ins/Components/ROBOVOX-64.component"
APP_FILE="/Applications/ROBOVOX-64.app"
AUDIO_PRESETS_DIR="$HOME/Library/Audio/Presets/Jarvis Lab/ROBOVOX-64"
LOGIC_PRESETS_DIR="$HOME/Music/Audio Music Apps/Plug-In Settings/ROBOVOX-64"

if [ -d "$VST3_FILE" ]; then
    rm -rf "$VST3_FILE"
    echo "  -> Removed $VST3_FILE"
fi

if [ -d "$AU_FILE" ]; then
    rm -rf "$AU_FILE"
    echo "  -> Removed $AU_FILE"
fi

if [ -d "$APP_FILE" ]; then
    rm -rf "$APP_FILE"
    echo "  -> Removed $APP_FILE"
fi

if [ -d "$AUDIO_PRESETS_DIR" ]; then
    rm -rf "$AUDIO_PRESETS_DIR"
    echo "  -> Removed $AUDIO_PRESETS_DIR"
fi

if [ -d "$LOGIC_PRESETS_DIR" ]; then
    rm -rf "$LOGIC_PRESETS_DIR"
    echo "  -> Removed $LOGIC_PRESETS_DIR"
fi

killall -9 AudioComponentRegistrar 2>/dev/null || true

echo "--------------------------------------------------"
echo "  ROBOVOX-64 has been completely uninstalled."
echo "--------------------------------------------------"
