# Syd Vocoder: turn the raw Blender renders into the UI assets.
#
# Runs inside Blender's bundled Python (it has numpy and OpenImageIO):
#   blender -b --factory-startup --python-exit-code 1 \
#       -P scripts/blender/postprocess.py -- --raw <raw dir> --out assets/ui/controls
#
# - knob, knob-morph: stack the 128 frames vertically into one filmstrip.
# - shadow layers: drop the faint alpha floor the shadow catcher leaves.
# - LEDs "on": add a soft glow on a transparent background.
# - write <name>@3x.png and a Lanczos-downscaled <name>@2x.png.
#
# Copyright (C) 2026 Lloyd Stellar. AGPLv3, see LICENSE.

import argparse
import glob
import os
import sys

import numpy as np
import OpenImageIO as oiio

SINGLE = ['knob-shadow', 'button-up', 'button-down',
          'led-red-off', 'led-red-on', 'led-green-off', 'led-green-on',
          'display-preset', 'display-led']
STRIPS = ['knob']

# LED halo per LED: colour (display values, 0..1), opacity at the bezel,
# start radius (just inside the bezel), gaussian fall-off and a faint
# exponential tail, all in px at 3x. Red bezel 11 px, green 9 px logical.
GLOW = {
    'led-red-on':   dict(colour=(1.0, 0.30, 0.18), alpha=0.45, r0=15.0,
                         sigma=10.0, tail=9.0),
    'led-green-on': dict(colour=(0.25, 1.0, 0.30), alpha=0.45, r0=12.0,
                         sigma=6.5, tail=5.0),
}
# Contact shadow under a knob (px at 3x): Cycles' shadow catcher shows the
# soft shadow of the softbox, but hardly any occlusion where the cap stands
# on the panel, because the environment light is weak. This adds it: a tight
# dark line at the foot and a wider, faint occlusion halo, both shifted a
# little down and to the left (away from the light).
CONTACT = {
    'knob-shadow': dict(radius=96.0, offset=(-1.0, 1.5),
                        tight=(0.55, 2.5), halo=(0.30, 11.0)),
}
EDGE_FADE_3X = 9.0      # alpha fades to zero over the outer 3 logical px
SHADOW_ALPHA_FLOOR = 3.0 / 255.0


def read(path):
    """Read a PNG as float RGBA with associated (premultiplied) alpha."""
    buf = oiio.ImageBuf(path)
    if buf.has_error:
        raise RuntimeError(buf.geterror())
    a = buf.get_pixels(oiio.FLOAT)
    if a.shape[2] == 3:
        a = np.concatenate([a, np.ones(a.shape[:2] + (1,), np.float32)], 2)
    return a


def write(path, arr):
    spec = oiio.ImageSpec(arr.shape[1], arr.shape[0], 4, oiio.UINT8)
    spec.attribute('png:compressionLevel', 9)
    spec.attribute('oiio:ColorSpace', 'sRGB')
    buf = oiio.ImageBuf(spec)
    buf.set_pixels(oiio.ROI(), np.clip(arr, 0, 1).astype(np.float32))
    if not buf.write(path):
        raise RuntimeError(buf.geterror())


def downscale(arr, factor_num=2, factor_den=3):
    h, w = arr.shape[:2]
    nw, nh = w * factor_num // factor_den, h * factor_num // factor_den
    spec = oiio.ImageSpec(w, h, 4, oiio.FLOAT)
    src = oiio.ImageBuf(spec)
    src.set_pixels(oiio.ROI(), arr.astype(np.float32))
    dst = oiio.ImageBufAlgo.resize(src, filtername='lanczos3',
                                   roi=oiio.ROI(0, nw, 0, nh, 0, 1, 0, 4))
    out = dst.get_pixels(oiio.FLOAT)
    # lanczos rings slightly: keep premultiplied colour within alpha
    out = np.clip(out, 0, 1)
    out[..., :3] = np.minimum(out[..., :3], out[..., 3:4])
    return out


def clean_shadow(arr):
    """Remove the shadow catcher's faint alpha floor and fade the alpha out
    towards the frame edge, so a soft shadow never ends in a hard line."""
    h, w = arr.shape[:2]
    y, x = np.mgrid[0:h, 0:w].astype(np.float32)
    edge = np.minimum(np.minimum(x + 0.5, w - 0.5 - x),
                      np.minimum(y + 0.5, h - 0.5 - y))
    win = np.clip(edge / EDGE_FADE_3X, 0, 1)[..., None]
    a = arr[..., 3:4]
    na = np.clip((a - SHADOW_ALPHA_FLOOR) / (1 - SHADOW_ALPHA_FLOOR), 0, 1)
    # only the soft, mostly transparent parts are faded; solid parts are
    # never near the edge
    na = np.where(a < 0.999, na * win, na)
    scale = np.where(a > 0, na / np.maximum(a, 1e-6), 0)
    return arr * scale


def add_contact(arr, c):
    h, w = arr.shape[:2]
    y, x = np.mgrid[0:h, 0:w].astype(np.float32)
    r = np.sqrt((x - (w - 1) / 2 - c['offset'][0]) ** 2
                + (y - (h - 1) / 2 - c['offset'][1]) ** 2)
    d = np.maximum(r - c['radius'], 0)
    a1, s1 = c['tight']
    a2, s2 = c['halo']
    ca = 1 - (1 - a1 * np.exp(-(d / s1) ** 2)) * (1 - a2 * np.exp(-(d / s2) ** 2))
    ca *= np.clip((min(w, h) / 2 - 1 - r) / EDGE_FADE_3X, 0, 1)
    out = arr.copy()
    # black over black: premultiplied colour stays, alpha combines
    out[..., 3] = 1 - (1 - arr[..., 3]) * (1 - ca)
    out[..., :3] = arr[..., :3] * (1 - ca[..., None])
    return out


def add_glow(arr, g):
    colour = g['colour']
    h, w = arr.shape[:2]
    y, x = np.mgrid[0:h, 0:w].astype(np.float32)
    r = np.sqrt((x - (w - 1) / 2) ** 2 + (y - (h - 1) / 2) ** 2)
    d = np.maximum(r - g['r0'], 0)
    ga = g['alpha'] * (0.8 * np.exp(-(d / g['sigma']) ** 2)
                       + 0.2 * np.exp(-d / g['tail']))
    # fade to zero before the frame edge so the halo is never clipped
    ga *= np.clip((min(w, h) / 2 - 1 - r) / EDGE_FADE_3X, 0, 1)
    ga[ga < 1.0 / 512] = 0
    glow = np.zeros_like(arr)
    glow[..., 0] = colour[0] * ga
    glow[..., 1] = colour[1] * ga
    glow[..., 2] = colour[2] * ga
    glow[..., 3] = ga
    # LED over glow (premultiplied "over")
    return arr + glow * (1 - arr[..., 3:4])


def main():
    argv = sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else []
    ap = argparse.ArgumentParser()
    ap.add_argument('--raw', required=True)
    ap.add_argument('--out', required=True)
    args = ap.parse_args(argv)
    os.makedirs(args.out, exist_ok=True)

    for name in STRIPS:
        frames = sorted(glob.glob(os.path.join(args.raw, name, '*.png')))
        if not frames:
            print(f"[post] skip {name}: no frames")
            continue
        f3 = [read(f) for f in frames]
        f2 = [downscale(f) for f in f3]
        write(os.path.join(args.out, f"{name}@3x.png"), np.concatenate(f3, 0))
        write(os.path.join(args.out, f"{name}@2x.png"), np.concatenate(f2, 0))
        print(f"[post] {name}: {len(frames)} frames, "
              f"{f3[0].shape[1]}x{f3[0].shape[0]} @3x")

    for name in SINGLE:
        p = os.path.join(args.raw, f"{name}.png")
        if not os.path.exists(p):
            print(f"[post] skip {name}: not rendered")
            continue
        a = read(p)
        if name.endswith('-shadow') or name.startswith(('button', 'led', 'display')):
            a = clean_shadow(a)
        if name in CONTACT:
            a = add_contact(a, CONTACT[name])
        if name in GLOW:
            a = add_glow(a, GLOW[name])
        write(os.path.join(args.out, f"{name}@3x.png"), a)
        write(os.path.join(args.out, f"{name}@2x.png"), downscale(a))
        print(f"[post] {name}: {a.shape[1]}x{a.shape[0]} @3x")


if __name__ == '__main__':
    main()
