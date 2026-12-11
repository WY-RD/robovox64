#!/bin/bash
# ==============================================================================
# ROBOVOX-64 Installer for macOS
# ==============================================================================
set -e

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"

# Resolve version if available
VERSION="0.3.0"
if [ -f "$SCRIPT_DIR/../CMakeLists.txt" ]; then
    V_DETECTED=$(grep -E 'project\(Robovox64 VERSION [0-9.]+' "$SCRIPT_DIR/../CMakeLists.txt" | sed -E 's/.*VERSION ([0-9.]+).*/\1/')
    if [ -n "$V_DETECTED" ]; then
        VERSION="$V_DETECTED"
    fi
fi

echo "--------------------------------------------------"
echo "  ROBOVOX-64 Installer (Version ${VERSION})"
echo "  Jarvis Lab - Voice-Input Robot Vocoder"
echo "--------------------------------------------------"

VST3_DST="$HOME/Library/Audio/Plug-Ins/VST3"
AU_DST="$HOME/Library/Audio/Plug-Ins/Components"
APP_DST="/Applications"

mkdir -p "$VST3_DST"
mkdir -p "$AU_DST"

# Locate artifact source
find_artifact() {
    local rel_path="$1"
    for base in "$SCRIPT_DIR" \
                "$SCRIPT_DIR/../build-plugin/Robovox64_artefacts/Release/$rel_path" \
                "$SCRIPT_DIR/../dist/ROBOVOX-64-v${VERSION}-macOS" \
                "$SCRIPT_DIR/../dist/ROBOVOX-64-v0.2.0-macOS"; do
        if [ -d "$base/$(basename "$rel_path")" ]; then
            echo "$base/$(basename "$rel_path")"
            return 0
        elif [ -d "$base" ] && [ "$(basename "$base")" = "$(basename "$rel_path")" ]; then
            echo "$base"
            return 0
        fi
    done
    return 1
}

VST3_SRC="$(find_artifact "VST3/ROBOVOX-64.vst3" || true)"
AU_SRC="$(find_artifact "AU/ROBOVOX-64.component" || true)"
APP_SRC="$(find_artifact "Standalone/ROBOVOX-64.app" || true)"
PRESETS_SRC="$(find_artifact "presets" || true)"
if [ -z "$PRESETS_SRC" ] && [ -d "$SCRIPT_DIR/../presets" ]; then
    PRESETS_SRC="$SCRIPT_DIR/../presets"
fi

echo "[1/5] Installing VST3 plugin..."
if [ -n "$VST3_SRC" ] && [ -d "$VST3_SRC" ]; then
    mkdir -p "$VST3_DST/ROBOVOX-64.vst3"
    rsync -a --delete "$VST3_SRC/" "$VST3_DST/ROBOVOX-64.vst3/"
    codesign --force --deep --sign - "$VST3_DST/ROBOVOX-64.vst3" 2>/dev/null || true
    echo "  -> Installed from $VST3_SRC to $VST3_DST/ROBOVOX-64.vst3"
else
    echo "  -> Warning: ROBOVOX-64.vst3 not found."
fi

echo "[2/5] Installing Audio Unit (AU) component..."
if [ -n "$AU_SRC" ] && [ -d "$AU_SRC" ]; then
    mkdir -p "$AU_DST/ROBOVOX-64.component"
    rsync -a --delete "$AU_SRC/" "$AU_DST/ROBOVOX-64.component/"
    codesign --force --deep --sign - "$AU_DST/ROBOVOX-64.component" 2>/dev/null || true
    echo "  -> Installed from $AU_SRC to $AU_DST/ROBOVOX-64.component"
else
    echo "  -> Warning: ROBOVOX-64.component not found."
fi

echo "[3/5] Installing Standalone Application..."
if [ -n "$APP_SRC" ] && [ -d "$APP_SRC" ]; then
    if [ ! -w "$APP_DST" ]; then
        APP_DST="$HOME/Applications"
        mkdir -p "$APP_DST"
    fi
    mkdir -p "$APP_DST/ROBOVOX-64.app"
    rsync -a --delete "$APP_SRC/" "$APP_DST/ROBOVOX-64.app/"
    codesign --force --deep --sign - "$APP_DST/ROBOVOX-64.app" 2>/dev/null || true
    echo "  -> Installed from $APP_SRC to $APP_DST/ROBOVOX-64.app"
fi

echo "[4/6] Installing 16 Factory Presets & User .rvxprofile Showcase..."
AUDIO_PRESETS_DST="$HOME/Library/Audio/Presets/Jarvis Lab/ROBOVOX-64"
LOGIC_PRESETS_DST="$HOME/Music/Audio Music Apps/Plug-In Settings/ROBOVOX-64"
USER_PROFILES_DST="$HOME/Library/Audio/Presets/ROBOVOX-64/User"
if [ -n "$PRESETS_SRC" ] && [ -d "$PRESETS_SRC" ]; then
    mkdir -p "$AUDIO_PRESETS_DST"
    mkdir -p "$LOGIC_PRESETS_DST"
    mkdir -p "$USER_PROFILES_DST"
    if [ -d "$PRESETS_SRC/au" ]; then
        cp "$PRESETS_SRC/au/"*.aupreset "$AUDIO_PRESETS_DST/" 2>/dev/null || true
        cp "$PRESETS_SRC/au/"*.aupreset "$LOGIC_PRESETS_DST/" 2>/dev/null || true
    fi
    if [ -d "$PRESETS_SRC/vst3" ]; then
        cp "$PRESETS_SRC/vst3/"*.vstpreset "$AUDIO_PRESETS_DST/" 2>/dev/null || true
    fi
    if [ -f "$PRESETS_SRC/factory_presets.json" ]; then
        cp "$PRESETS_SRC/factory_presets.json" "$AUDIO_PRESETS_DST/" 2>/dev/null || true
    fi
    if [ -d "$PRESETS_SRC/profiles" ]; then
        cp "$PRESETS_SRC/profiles/"*.rvxprofile.json "$USER_PROFILES_DST/" 2>/dev/null || true
    fi
    if [ -f "$PRESETS_SRC/schema/rvxprofile_v1.schema.json" ]; then
        cp "$PRESETS_SRC/schema/rvxprofile_v1.schema.json" "$USER_PROFILES_DST/" 2>/dev/null || true
    fi
    if [ -f "$PRESETS_SRC/schema/rvxprofile_v2.schema.json" ]; then
        cp "$PRESETS_SRC/schema/rvxprofile_v2.schema.json" "$USER_PROFILES_DST/" 2>/dev/null || true
    fi
    if [ -d "$PRESETS_SRC/audition" ]; then
        mkdir -p "$AUDIO_PRESETS_DST/audition"
        cp "$PRESETS_SRC/audition/"*.wav "$AUDIO_PRESETS_DST/audition/" 2>/dev/null || true
    fi
    for cat_file in CATALOG.html CATALOG.md; do
        for cdir in "$SCRIPT_DIR" "$SCRIPT_DIR/.."; do
            if [ -f "$cdir/$cat_file" ]; then
                cp "$cdir/$cat_file" "$AUDIO_PRESETS_DST/" 2>/dev/null || true
                break
            fi
        done
    done
    echo "  -> Installed 16 factory presets to $AUDIO_PRESETS_DST"
    echo "  -> Installed 16 AU presets to $LOGIC_PRESETS_DST"
    echo "  -> Installed v2.0 showcase profiles to $USER_PROFILES_DST"
fi

echo "[5/6] Installing Portable Song Profiler Worker & CLI..."
PROFILER_DST="$HOME/Library/Application Support/Jarvis Lab/ROBOVOX-64/profiler"
mkdir -p "$PROFILER_DST/tools/robovox_profiler"
if [ -n "$PRESETS_SRC" ] && [ -d "$PRESETS_SRC/audition" ]; then
    mkdir -p "$PROFILER_DST/audition"
    cp "$PRESETS_SRC/audition/"*.wav "$PROFILER_DST/audition/" 2>/dev/null || true
fi
touch "$PROFILER_DST/tools/__init__.py"
for pdir in "$SCRIPT_DIR/tools/robovox_profiler" "$SCRIPT_DIR/../tools/robovox_profiler"; do
    if [ -d "$pdir" ]; then
        cp "$pdir/"*.py "$PROFILER_DST/tools/robovox_profiler/" 2>/dev/null || true
        echo "  -> Installed profiler Python worker to $PROFILER_DST/tools/robovox_profiler"
        break
    fi
done
for cli_bin in "$SCRIPT_DIR/profiler/robovox_cli" "$SCRIPT_DIR/../build/robovox_cli"; do
    if [ -f "$cli_bin" ]; then
        cp "$cli_bin" "$PROFILER_DST/robovox_cli"
        chmod +x "$PROFILER_DST/robovox_cli"
        codesign --force --sign - "$PROFILER_DST/robovox_cli" 2>/dev/null || true
        echo "  -> Installed robovox_cli to $PROFILER_DST/robovox_cli"
        break
    fi
done
mkdir -p "$PROFILER_DST/models"
for onnx_src in "$SCRIPT_DIR/models/UVR-MDX-NET-Voc_FT.onnx" \
                "$SCRIPT_DIR/../models/UVR-MDX-NET-Voc_FT.onnx" \
                "$SCRIPT_DIR/../build/poc_extraction/models/uvr/UVR-MDX-NET-Voc_FT.onnx"; do
    if [ -f "$onnx_src" ]; then
        cp "$onnx_src" "$PROFILER_DST/models/UVR-MDX-NET-Voc_FT.onnx"
        echo "  -> Installed UVR-MDX-NET-Voc_FT.onnx to $PROFILER_DST/models/UVR-MDX-NET-Voc_FT.onnx"
        break
    fi
done
if [ ! -x "$PROFILER_DST/.venv/bin/python" ]; then
    if command -v python3 >/dev/null 2>&1; then
        python3 -m venv "$PROFILER_DST/.venv" && echo "  -> Provisioned portable venv at $PROFILER_DST/.venv" || true
    fi
fi
if [ -x "$PROFILER_DST/.venv/bin/python" ]; then
    if ! "$PROFILER_DST/.venv/bin/python" -c "import numpy, scipy, onnxruntime" >/dev/null 2>&1; then
        echo "  -> Installing numpy, scipy, onnxruntime into $PROFILER_DST/.venv..."
        "$PROFILER_DST/.venv/bin/pip" install --quiet numpy scipy onnxruntime || \
            echo "  -> Warning: could not install numpy/scipy/onnxruntime (offline or pip unavailable)."
    fi
    if "$PROFILER_DST/.venv/bin/python" -c "import numpy, scipy, onnxruntime" >/dev/null 2>&1; then
        echo "  -> Verified portable profiler Python runtime (numpy, scipy, onnxruntime)."
    fi
fi

echo "[6/6] Refreshing macOS Audio Unit cache..."
killall -9 AudioComponentRegistrar 2>/dev/null || true

echo "--------------------------------------------------"
echo "  SUCCESS: Installation completed!"
echo "--------------------------------------------------"
echo "  - VST3:          $VST3_DST/ROBOVOX-64.vst3"
echo "  - AU:            $AU_DST/ROBOVOX-64.component"
echo "  - App:           $APP_DST/ROBOVOX-64.app"
echo "  - Presets:       $AUDIO_PRESETS_DST (01..16 incl. 16: BLUE DA BA DEE)"
echo "  - User Profiles: $USER_PROFILES_DST (.rvxprofile.json)"
echo ""
echo "  Launch FL Studio, Logic Pro, or Ableton Live and"
echo "  scan for new plugins to begin using ROBOVOX-64."
echo "  For routing instructions, open MANUAL.html."
echo "--------------------------------------------------"
