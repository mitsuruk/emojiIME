#!/bin/bash
#
# emojiIME build_db.sh
# Generate emoji database (emoji.db) and keyword list (data/keyword.txt).
#
# Usage:
#   ./build_db.sh                    # default (ja en locales)
#   ./build_db.sh --no-pykakasi      # skip pykakasi
#   ./build_db.sh --locales ja en zh  # specify locales
#
# Prerequisites:
#   - Python 3.8+
#   - git, curl
#   - pykakasi installed (optional: pip install pykakasi)
#
# Source data (data/cldr-json, data/emoji-test.txt) will be downloaded
# automatically if not present.
#

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
EMOJI_TEST="$SCRIPT_DIR/data/emoji-test.txt"
CLDR_DIR="$SCRIPT_DIR/data/cldr-json/cldr-json"
OUTPUT="$SCRIPT_DIR/emojiIME/emoji.db"
KEYWORD_FILE="$SCRIPT_DIR/data/keyword.txt"
TOOL="$SCRIPT_DIR/tools/build_emoji_db.py"

echo "=== emojiIME emoji.db build ==="
echo ""

# --- Skip if emoji.db already exists ---
if [ -f "$OUTPUT" ]; then
    echo "emoji.db already exists: $OUTPUT"
    echo "To regenerate, delete $OUTPUT and run again."
    echo ""
    echo "=== Skipped ==="
    exit 0
fi

# --- Check prerequisites ---
if ! command -v python3 &>/dev/null; then
    echo "Error: python3 not found"
    exit 1
fi

if [ ! -f "$TOOL" ]; then
    echo "Error: build tool not found: $TOOL"
    exit 1
fi

# --- Create data directory ---
mkdir -p "$SCRIPT_DIR/data"

if [ ! -f "$EMOJI_TEST" ]; then
    echo "Downloading emoji-test.txt..."
    curl -fSL -o "$EMOJI_TEST" \
        "https://unicode.org/Public/emoji/15.1/emoji-test.txt"
    echo "  Done"
fi

if [ ! -d "$CLDR_DIR" ]; then
    echo "Downloading cldr-json (shallow clone)..."
    git clone --depth 1 \
        https://github.com/unicode-org/cldr-json.git \
        "$SCRIPT_DIR/data/cldr-json"
    echo "  Done"
fi

echo "emoji-test.txt: $EMOJI_TEST"
echo "CLDR dir:       $CLDR_DIR"
echo "Output:         $OUTPUT"
echo "Keywords:       $KEYWORD_FILE"
echo ""

# --- Generate DB ---
python3 "$TOOL" \
    --emoji-test "$EMOJI_TEST" \
    --cldr-dir "$CLDR_DIR" \
    --output "$OUTPUT" \
    --keyword-file "$KEYWORD_FILE" \
    "$@"

echo ""
echo "=== Done ==="
echo "Run ./install.sh to rebuild and install."
