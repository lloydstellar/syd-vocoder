#!/usr/bin/env bash
# Syd Vocoder: render all UI controls with Blender, headless.
#
#   scripts/render-controls.sh [--samples N] [--threads N] [--jobs a,b,...]
#                              [--no-preview]
#
# Writes assets/ui/controls/<name>@3x.png and @2x.png, saves the scene to
# assets/ui/source/controls.blend and the composite preview to
# docs/ui/controls-preview.png. See docs/ui/blender.md.
#
# Needs Blender 5.2 (`blender` on PATH or $BLENDER) and ImageMagick 7.
#
# Copyright (C) 2026 Lloyd Stellar. AGPLv3, see LICENSE.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BLENDER="${BLENDER:-blender}"
SAMPLES=128
THREADS=4
JOBS=all
PREVIEW=1
while [ $# -gt 0 ]; do
    case "$1" in
        --samples) SAMPLES="$2"; shift 2 ;;
        --jobs) JOBS="$2"; shift 2 ;;
        --threads) THREADS="$2"; shift 2 ;;
        --no-preview) PREVIEW=0; shift ;;
        *) echo "unknown option: $1" >&2; exit 2 ;;
    esac
done

RAW="$(mktemp -d "${TMPDIR:-/tmp}/syd-controls.XXXXXX")"
trap 'rm -rf "$RAW"' EXIT

LOG="$RAW/blender.log"
run() {  # run Blender, show our own progress lines, print the log on failure
    if ! "$BLENDER" -b --factory-startup -t "$THREADS" --python-exit-code 1 "$@" 2>&1 \
            | tee -a "$LOG" | grep --line-buffered -E '^\[(controls|post)\]'; then
        tail -40 "$LOG" >&2
        exit 1
    fi
}

run -P "$ROOT/scripts/blender/controls.py" -- \
    --out "$RAW" --jobs "$JOBS" --samples "$SAMPLES" --threads "$THREADS" \
    --save-blend "$ROOT/assets/ui/source/controls.blend"

run -P "$ROOT/scripts/blender/postprocess.py" -- \
    --raw "$RAW" --out "$ROOT/assets/ui/controls"

# Shrink the knob filmstrip: 256-colour palette PNG with alpha, dithered
# (libimagequant). Uses pngquant if installed, else a Python with the
# `imagequant` and `Pillow` packages given in $QUANT_PYTHON. Without either
# the filmstrips stay full-colour PNGs (about 3x larger, same look).
for f in "$ROOT"/assets/ui/controls/knob@*x.png; do
    [ -f "$f" ] || continue
    if command -v pngquant >/dev/null; then
        pngquant --force --skip-if-larger --strip --speed 1 --output "$f" -- "$f" || true
    elif [ -n "${QUANT_PYTHON:-}" ]; then
        "$QUANT_PYTHON" -I "$ROOT/scripts/blender/quantize.py" "$f" "$f"
    else
        echo "note: no pngquant or QUANT_PYTHON, $f stays full-colour" >&2
    fi
done

if [ "$PREVIEW" = 1 ] && [ "$JOBS" = all ]; then
    "$ROOT/scripts/blender/preview.sh"
fi
ls -l "$ROOT/assets/ui/controls"
