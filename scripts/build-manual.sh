#!/bin/sh
# Builds the PDF manual from docs/manual.md: scripts/md2html.py writes an HTML page next to
# a copy of the images, headless Chrome or Chromium prints it to PDF (A4).
#
#   scripts/build-manual.sh [OUT.pdf]      (default dist/manual.pdf)
#
# Needs python3 and google-chrome, chromium or chromium-browser on PATH.
set -eu
cd "$(dirname "$0")/.."
OUT=${1:-dist/manual.pdf}
mkdir -p "$(dirname "$OUT")"
OUT=$(cd "$(dirname "$OUT")" && pwd)/$(basename "$OUT")

CHROME=
for c in google-chrome chromium chromium-browser; do
    if command -v "$c" >/dev/null 2>&1; then CHROME=$c; break; fi
done
[ -n "$CHROME" ] || { echo "No Chrome or Chromium on PATH" >&2; exit 1; }

TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
python3 scripts/md2html.py docs/manual.md "$TMP/manual.html"
cp -R docs/manual "$TMP/manual"
"$CHROME" --headless --disable-gpu --no-sandbox --no-pdf-header-footer \
    --user-data-dir="$TMP/profile" --print-to-pdf="$OUT" "file://$TMP/manual.html"
[ -s "$OUT" ] || { echo "No PDF written" >&2; exit 1; }
echo "$OUT"
