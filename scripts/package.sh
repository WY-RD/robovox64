#!/bin/bash
# ==============================================================================
# ROBOVOX-64 Packaging Script (ZIP & DMG)
# ==============================================================================
set -e

PROJECT_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
DIST_DIR="$PROJECT_ROOT/dist"

# Dynamically resolve project version from CMakeLists.txt
VERSION=$(grep -E 'project\(Robovox64 VERSION [0-9.]+' "$PROJECT_ROOT/CMakeLists.txt" | sed -E 's/.*VERSION ([0-9.]+).*/\1/')
if [ -z "$VERSION" ]; then
    VERSION="0.3.0"
fi
PKG_NAME="ROBOVOX-64-v${VERSION}-macOS"
STAGE_DIR="$DIST_DIR/$PKG_NAME"

echo "=================================================="
echo "  Packaging ROBOVOX-64 Plugin Suite (v${VERSION})"
echo "=================================================="

# 1. Clean & create staging directory
rm -rf "$STAGE_DIR"
mkdir -p "$STAGE_DIR"

# 2. Locate built artifacts
BUILD_RELEASE="$PROJECT_ROOT/build-plugin/Robovox64_artefacts/Release"

if [ ! -d "$BUILD_RELEASE" ]; then
    echo "Error: Built artifacts not found at $BUILD_RELEASE"
    exit 1
fi

echo "[1/5] Copying & signing binaries..."
cp -R "$BUILD_RELEASE/VST3/ROBOVOX-64.vst3" "$STAGE_DIR/"
cp -R "$BUILD_RELEASE/AU/ROBOVOX-64.component" "$STAGE_DIR/"
cp -R "$BUILD_RELEASE/Standalone/ROBOVOX-64.app" "$STAGE_DIR/"
codesign --force --deep --sign - "$STAGE_DIR/ROBOVOX-64.vst3"
codesign --force --deep --sign - "$STAGE_DIR/ROBOVOX-64.component"
codesign --force --deep --sign - "$STAGE_DIR/ROBOVOX-64.app"

echo "[2/5] Exporting presets & copying manuals/installer scripts..."
if [ -f "$PROJECT_ROOT/scripts/export_presets.py" ]; then
    python3 "$PROJECT_ROOT/scripts/export_presets.py"
fi
if [ -d "$PROJECT_ROOT/presets" ]; then
    cp -R "$PROJECT_ROOT/presets" "$STAGE_DIR/"
    if [ -d "$PROJECT_ROOT/presets/audition" ]; then
        mkdir -p "$STAGE_DIR/presets/audition"
        cp "$PROJECT_ROOT/presets/audition/"*.wav "$STAGE_DIR/presets/audition/" 2>/dev/null || true
    fi
fi
cp "$PROJECT_ROOT/MANUAL.html" "$STAGE_DIR/"
cp "$PROJECT_ROOT/MANUAL.md" "$STAGE_DIR/"
[ -f "$PROJECT_ROOT/SPECIFICATION.md" ] && cp "$PROJECT_ROOT/SPECIFICATION.md" "$STAGE_DIR/"
[ -f "$PROJECT_ROOT/CATALOG.html" ] && cp "$PROJECT_ROOT/CATALOG.html" "$STAGE_DIR/"
[ -f "$PROJECT_ROOT/CATALOG.md" ] && cp "$PROJECT_ROOT/CATALOG.md" "$STAGE_DIR/"
mkdir -p "$STAGE_DIR/docs"
[ -f "$PROJECT_ROOT/docs/MASTER_SPECIFICATION.md" ] && cp "$PROJECT_ROOT/docs/MASTER_SPECIFICATION.md" "$STAGE_DIR/docs/"
[ -f "$PROJECT_ROOT/docs/README.md" ] && cp "$PROJECT_ROOT/docs/README.md" "$STAGE_DIR/docs/"
if [ -d "$PROJECT_ROOT/docs/images" ]; then
    mkdir -p "$STAGE_DIR/docs/images"
    cp "$PROJECT_ROOT/docs/images/"*.png "$STAGE_DIR/docs/images/"
    if [ -d "$PROJECT_ROOT/docs/images/audition" ]; then
        mkdir -p "$STAGE_DIR/docs/images/audition"
        cp "$PROJECT_ROOT/docs/images/audition/"*.png "$STAGE_DIR/docs/images/audition/" 2>/dev/null || true
    fi
    mkdir -p "$STAGE_DIR/images"
    cp "$PROJECT_ROOT/docs/images/"*.png "$STAGE_DIR/images/"
fi
if [ -d "$PROJECT_ROOT/tools/robovox_profiler" ]; then
    mkdir -p "$STAGE_DIR/tools/robovox_profiler"
    cp "$PROJECT_ROOT/tools/robovox_profiler/"*.py "$STAGE_DIR/tools/robovox_profiler/" 2>/dev/null || true
fi
if [ -f "$PROJECT_ROOT/build/robovox_cli" ]; then
    mkdir -p "$STAGE_DIR/profiler"
    cp "$PROJECT_ROOT/build/robovox_cli" "$STAGE_DIR/profiler/robovox_cli"
    chmod +x "$STAGE_DIR/profiler/robovox_cli"
    codesign --force --sign - "$STAGE_DIR/profiler/robovox_cli" 2>/dev/null || true
fi
for onnx_src in "$PROJECT_ROOT/models/UVR-MDX-NET-Voc_FT.onnx" \
                "$PROJECT_ROOT/build/poc_extraction/models/uvr/UVR-MDX-NET-Voc_FT.onnx"; do
    if [ -f "$onnx_src" ]; then
        mkdir -p "$STAGE_DIR/models"
        cp "$onnx_src" "$STAGE_DIR/models/UVR-MDX-NET-Voc_FT.onnx"
        echo "  -> Bundled UVR-MDX-NET-Voc_FT.onnx from $onnx_src"
        break
    fi
done
if [[ -f "$PROJECT_ROOT/reports/ui_snapshot.png" ]]; then
    cp "$PROJECT_ROOT/reports/ui_snapshot.png" "$STAGE_DIR/"
elif [[ -f "$PROJECT_ROOT/docs/images/ui_snapshot.png" ]]; then
    cp "$PROJECT_ROOT/docs/images/ui_snapshot.png" "$STAGE_DIR/"
fi
cp "$PROJECT_ROOT/scripts/install.sh" "$STAGE_DIR/"
cp "$PROJECT_ROOT/scripts/uninstall.sh" "$STAGE_DIR/"

chmod +x "$STAGE_DIR/install.sh"
chmod +x "$STAGE_DIR/uninstall.sh"

cat <<EOF > "$STAGE_DIR/README.txt"
================================================================================
ROBOVOX-64 (Model RV-64) - Voice-Input Robot Vocoder
Version ${VERSION} (macOS Universal: Apple Silicon & Intel)
Developed by Jarvis Lab
================================================================================

【クイックインストール】
ターミナルを開き、本フォルダ内の install.sh を実行してください：
    ./install.sh

手動でインストールする場合は、以下の場所にコピーしてください：
- VST3: ~/Library/Audio/Plug-Ins/VST3/
- AU:   ~/Library/Audio/Plug-Ins/Components/
- App:  /Applications/

【マニュアル】
詳細な操作方法や FL Studio / Logic Pro 等でのルーティング手順は、
ブラウザで MANUAL.html を開いてご確認ください。

【アンインストール】
アンインストールする場合は uninstall.sh を実行してください。
================================================================================
EOF

echo "[3/5] Creating ZIP archive..."
cd "$DIST_DIR"
rm -f "${PKG_NAME}.zip"
zip -r -q "${PKG_NAME}.zip" "$PKG_NAME"

echo "[4/5] Creating macOS DMG image..."
TMP_DMG="$DIST_DIR/.${PKG_NAME}.tmp.dmg"
rm -f "$TMP_DMG"
if hdiutil create -volname "ROBOVOX-64" -srcfolder "$STAGE_DIR" -ov -format UDZO "$TMP_DMG" 2>/dev/null; then
    rm -f "${PKG_NAME}.dmg"
    mv "$TMP_DMG" "$DIST_DIR/${PKG_NAME}.dmg"
    shasum -a 256 "${PKG_NAME}.dmg" > "${PKG_NAME}.dmg.sha256"
    echo "  -> Created ${PKG_NAME}.dmg"
else
    rm -f "$TMP_DMG"
    echo "  -> Note: DMG creation skipped (requires unsandboxed disk-image privileges)."
fi

echo "[5/5] Generating Checksums..."
shasum -a 256 "${PKG_NAME}.zip" > "${PKG_NAME}.zip.sha256"

echo "=================================================="
echo "  PACKAGING SUCCESSFUL!"
echo "=================================================="
echo "  Output Directory: $DIST_DIR"
ls -lh "$DIST_DIR/${PKG_NAME}".*
echo "=================================================="
