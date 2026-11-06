#!/usr/bin/env bash
# Syd Vocoder: composite the rendered controls onto the background at the
# positions of editor v2, to judge the lighting by eye.
#
#   scripts/blender/preview.sh [controls dir] [output png]
#
# Uses the @2x assets on background@2x.jpg (1800 x 1344) and writes a
# 1350 x 1008 PNG. Label boxes and the text in the displays are drawn here
# only for the preview; in the plugin the editor draws them.
# Needs ImageMagick 7 (`magick`).
#
# Copyright (C) 2026 Lloyd Stellar. AGPLv3, see LICENSE.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
C="${1:-$ROOT/assets/ui/controls}"
OUT="${2:-$ROOT/docs/ui/controls-preview.png}"
BG="$ROOT/assets/ui/background@2x.jpg"
S=2   # scale of the assets used

LABEL_FONT="Liberation-Sans-Bold"
LCD_FONT="Liberation-Mono-Bold"

args=()
# place <file> <cx> <cy>: centre of the image at logical (cx, cy)
place() {
    local w h
    read -r w h < <(magick identify -format "%w %h\n" "$1")
    args+=("$1" -geometry "+$(( $2 * S - w / 2 ))+$(( $3 * S - h / 2 ))" -composite)
}
# knob <name> <frame> <cx> <cy>: one frame of a filmstrip
knob() {
    local strip="$C/$1@${S}x.png" fw
    fw=$(magick identify -format "%w" "$strip")
    local tmp="$TMP/$1-$2.png"
    magick "$strip" -crop "${fw}x${fw}+0+$(( $2 * fw ))" +repage "$tmp"
    place "$C/$1-shadow@${S}x.png" "$3" "$4"
    place "$tmp" "$3" "$4"
}
# label <text> <cx> <cy> <w>: dark label box with white text
label() {
    local x0=$(( ($2 - $4 / 2) * S )) y0=$(( ($3 - 11) * S ))
    local x1=$(( ($2 + $4 / 2) * S )) y1=$(( ($3 + 11) * S ))
    args+=(-fill "rgba(30,18,24,0.82)" -draw "roundrectangle $x0,$y0 $x1,$y1 6,6"
           -font "$LABEL_FONT" -pointsize $(( 11 * S )) -fill "#f0ece6"
           -annotate "+$(( x0 + 6 * S ))+$(( y1 - 6 * S ))" "$1")
}

TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT

# top stripe (positions of editor v1, docs/ui/layout.md)
place "$C/display-preset@${S}x.png" 294 55
place "$C/button-up@${S}x.png" 572 55
place "$C/button-up@${S}x.png" 624 55
place "$C/button-down@${S}x.png" 670 55
place "$C/display-led@${S}x.png" 751 55
args+=(-font "$LCD_FONT" -pointsize $(( 15 * S )) -fill "#26301c"
       -annotate "+$(( 60 * S ))+$(( 51 * S ))" "00  DEEP VOCODER"
       -pointsize $(( 11 * S )) -annotate "+$(( 60 * S ))+$(( 70 * S ))" "by Lloyd Stellar"
       -font "$LCD_FONT" -pointsize $(( 30 * S )) -fill "#ff3a22"
       -annotate "+$(( 733 * S ))+$(( 66 * S ))" "04")

# row 1: seven per-preset knobs plus Morph
names=(LEVEL "EQ FREQ" "EQ GAIN" ATTACK RELEASE DETUNE CHORUS MORPH)
frames=(90 40 64 20 110 75 127 0)
for i in 0 1 2 3 4 5 6 7; do
    x=$(( 96 + 101 * i ))
    label "${names[$i]}" "$x" 401 92
    knob knob "${frames[$i]}" "$x" 458
done

# red band (editor v2): HARDWARE, ABOUT, DIAG on columns 5..7
label HARDWARE 601 127 92
label ABOUT 702 127 92
label DIAG 803 127 92
place "$C/button-up@${S}x.png" 576 164
place "$C/led-green-on@${S}x.png" 607 155
place "$C/led-green-off@${S}x.png" 607 173
place "$C/button-up@${S}x.png" 702 164
place "$C/button-up@${S}x.png" 803 164

# row 2: fixed controls
label INPUT 96 533 92
label CLIP 197 533 92
label OUTPUT 803 533 92
knob knob 80 96 586
knob knob 64 803 586
place "$C/led-red-on@${S}x.png" 197 586

magick "$BG" "${args[@]}" -resize 75% -strip -define png:compression-level=9 "$OUT"
echo "wrote $OUT"
