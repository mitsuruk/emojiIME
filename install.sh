#!/bin/bash
#
# emojiIME install.sh
# Build, install, and restart the IME process in one step.
#
# Usage:
#   ./install.sh           # Debug build (default)
#   ./install.sh Release   # Release build
#

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
PROJECT_DIR="$SCRIPT_DIR"
PROJECT_NAME="emojiIME"
CONFIGURATION="${1:-Debug}"
INSTALL_DIR="$HOME/Library/Input Methods"
APP_NAME="$PROJECT_NAME.app"

echo "=== $PROJECT_NAME install ==="
echo "Configuration: $CONFIGURATION"
echo ""

# --- Step 1: Build ---
echo "[1/4] Building..."
cd "$PROJECT_DIR"
xcodebuild \
    -project "$PROJECT_NAME.xcodeproj" \
    -scheme "$PROJECT_NAME" \
    -configuration "$CONFIGURATION" \
    build 2>&1 | tail -5

# Get build products path from xcodebuild
BUILD_DIR=$(xcodebuild \
    -project "$PROJECT_NAME.xcodeproj" \
    -scheme "$PROJECT_NAME" \
    -configuration "$CONFIGURATION" \
    -showBuildSettings 2>/dev/null \
    | grep -m1 '^\s*BUILT_PRODUCTS_DIR' \
    | sed 's/.*= //')

if [ -z "$BUILD_DIR" ] || [ ! -d "$BUILD_DIR/$APP_NAME" ]; then
    echo "Error: build product not found"
    exit 1
fi
echo "  Build succeeded: $BUILD_DIR/$APP_NAME"
echo ""

# --- Step 2: Install ---
echo "[2/4] Installing..."

# Remove existing app to ensure Info.plist is properly updated
if [ -d "$INSTALL_DIR/$APP_NAME" ]; then
    rm -rf "$INSTALL_DIR/$APP_NAME"
    echo "  Removed old version"
fi

cp -R "$BUILD_DIR/$APP_NAME" "$INSTALL_DIR/"

# Copy InfoPlist.strings into bundle (for input source display name)
for LPROJ_DIR in "$SCRIPT_DIR/$PROJECT_NAME"/*.lproj; do
    if [ -d "$LPROJ_DIR" ]; then
        LPROJ_NAME="$(basename "$LPROJ_DIR")"
        mkdir -p "$INSTALL_DIR/$APP_NAME/Contents/Resources/$LPROJ_NAME"
        cp "$LPROJ_DIR/InfoPlist.strings" "$INSTALL_DIR/$APP_NAME/Contents/Resources/$LPROJ_NAME/" 2>/dev/null || true
    fi
done

echo "  Copied to: $INSTALL_DIR/$APP_NAME"
echo ""

# --- Step 3: Update cache ---
echo "[3/4] Updating input source cache..."

# Re-register with LaunchServices
LSREGISTER="/System/Library/Frameworks/CoreServices.framework/Frameworks/LaunchServices.framework/Support/lsregister"
if [ -x "$LSREGISTER" ]; then
    "$LSREGISTER" -f "$INSTALL_DIR/$APP_NAME"
    echo "  Registered with LaunchServices"
fi

# Update TIS cache via TISRegisterInputSource
TIS_REGISTER="$SCRIPT_DIR/tools/tis_register"
if [ ! -x "$TIS_REGISTER" ]; then
    echo "  Compiling tis_register..."
    swiftc -o "$TIS_REGISTER" "$SCRIPT_DIR/tools/tis_register.swift" 2>/dev/null || true
fi
if [ -x "$TIS_REGISTER" ]; then
    "$TIS_REGISTER" "$INSTALL_DIR/$APP_NAME" || true
fi

echo ""

# --- Step 4: Restart process ---
echo "[4/4] Restarting process..."

# Kill IME process (macOS will restart it automatically)
if pkill -x "$PROJECT_NAME" 2>/dev/null; then
    echo "  Process terminated (macOS will restart it automatically)"
else
    echo "  No running process found"
fi

echo ""
echo "=== Done ==="
echo "Note: Code changes require logout/login to take full effect."
echo "Note: For first install, after logout/login, add $PROJECT_NAME in"
echo "  System Settings > Keyboard > Input Sources."
