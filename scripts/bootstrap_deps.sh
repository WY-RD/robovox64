#!/usr/bin/env bash
# ==============================================================================
# ROBOVOX-64 Dependency Bootstrap Script (Fresh Clone Setup)
#   - Clones JUCE 8.0.10 into external/JUCE (required for VST3/AU/Standalone)
#   - Creates .venv and installs Python profiler/test dependencies
#   - Optionally downloads UVR-MDX-NET-Voc_FT.onnx (--with-onnx)
# ==============================================================================
set -euo pipefail

PROJECT_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
JUCE_TAG="${ROBOVOX_JUCE_TAG:-8.0.10}"
JUCE_DIR="$PROJECT_ROOT/external/JUCE"
VENV_DIR="$PROJECT_ROOT/.venv"
MODEL_DIR="$PROJECT_ROOT/models"
ONNX_FILE="$MODEL_DIR/UVR-MDX-NET-Voc_FT.onnx"
ONNX_URL="https://github.com/TRvlvr/model_repo/releases/download/all_public_uvr_models/UVR-MDX-NET-Voc_FT.onnx"

WITH_ONNX=0
for arg in "$@"; do
    case "$arg" in
        --with-onnx) WITH_ONNX=1 ;;
        -h|--help)
            echo "Usage: $0 [--with-onnx]"
            echo "  --with-onnx  Also download UVR-MDX-NET-Voc_FT.onnx (~64 MB) for [SONG LEARN] stem isolation."
            exit 0
            ;;
        *)
            echo "Unknown option: $arg" >&2
            exit 1
            ;;
    esac
done

echo "[1/3] Checking JUCE ${JUCE_TAG}..."
if [ ! -f "$JUCE_DIR/CMakeLists.txt" ]; then
    mkdir -p "$PROJECT_ROOT/external"
    git clone --branch "$JUCE_TAG" --depth 1 https://github.com/juce-framework/JUCE.git "$JUCE_DIR"
    echo "  -> Cloned JUCE ${JUCE_TAG} into external/JUCE"
else
    echo "  -> external/JUCE already present."
fi

echo "[2/3] Checking Python virtualenv (.venv)..."
if [ ! -x "$VENV_DIR/bin/python" ]; then
    python3 -m venv "$VENV_DIR"
fi
"$VENV_DIR/bin/pip" install --upgrade pip >/dev/null
"$VENV_DIR/bin/pip" install -r "$PROJECT_ROOT/requirements.txt"
echo "  -> Python dependencies installed in .venv"

echo "[3/3] Checking optional ONNX vocal-separation model..."
if [ "$WITH_ONNX" -eq 1 ]; then
    mkdir -p "$MODEL_DIR"
    if [ ! -f "$ONNX_FILE" ]; then
        curl -fL "$ONNX_URL" -o "$ONNX_FILE"
        echo "  -> Downloaded UVR-MDX-NET-Voc_FT.onnx"
    else
        echo "  -> $ONNX_FILE already present."
    fi
else
    echo "  -> Skipped ONNX download (pass --with-onnx to enable)."
    echo "     Note: Without it, [SONG LEARN] falls back cleanly to built-in Mid/Side harmonic vocal isolation."
fi

echo "Done! Next:"
echo "  cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DROBOVOX_BUILD_PLUGIN=OFF && cmake --build build"
echo "  cmake -S . -B build-plugin -G Ninja -DCMAKE_BUILD_TYPE=Release -DROBOVOX_BUILD_PLUGIN=ON && cmake --build build-plugin"
