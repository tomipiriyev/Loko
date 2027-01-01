#!/usr/bin/env bash
# Build the firmware and write one flashable image for other boards:
#   release/loko_ground_v<version>.bin   (flash at offset 0x0)
# The version comes from version.txt, which ESP-IDF also embeds in the app
# (printed at boot as "App version: ..."). Bump version.txt for every change.
#
# Usage: tools/make_release.sh [build-dir]     (default: build)
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BUILD="${1:-$ROOT/build}"
VER="$(tr -d '[:space:]' < "$ROOT/version.txt")"
OUT="$ROOT/release/loko_ground_v${VER}.bin"

if [ -e "$OUT" ]; then
    echo "Error: $OUT already exists -- bump version.txt first." >&2
    exit 1
fi

if ! command -v idf.py >/dev/null 2>&1; then
    . "${IDF_PATH:-$HOME/esp/v5.5/esp-idf}/export.sh" >/dev/null
fi

cd "$ROOT"
idf.py -B "$BUILD" build
mkdir -p "$ROOT/release"
(cd "$BUILD" && python -m esptool --chip esp32 merge_bin -o "$OUT" @flash_args)

echo
echo "Release: $OUT"
shasum -a 256 "$OUT"
