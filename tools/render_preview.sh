#!/usr/bin/env bash
# render_preview.sh — Prepares compact font + X1 F49 cutout and renders 5 real 1200x450 PNG previews.
set -euo pipefail

SELF_DIR="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$SELF_DIR/.." && pwd)"
cd "$ROOT"

mkdir -p build preview

echo "== 1. Prepare official X1 F49 cutout & compact NDF2 font =="
python3 tools/prep_assets.py

echo "== 2. Compile native preview renderer (exact same C engine as head unit) =="
gcc -O0 -std=gnu99 -Wall -Wextra -Isrc \
    tools/preview_host.c src/dp_ui_render.c src/dp_font.c src/dp_png.c src/dp_cds.c \
    -lm -lz -o build/preview_host

echo "== 3. Render all 7 playable UI previews + 2 theme showcases =="
./build/preview_host
echo "[PREVIEW READY] See D:\\bmw\\BMW_DRIVE_PRO_V10_FULL\\preview\\"
