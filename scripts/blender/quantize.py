# Syd Vocoder: shrink a PNG to a 256-colour palette with alpha, dithered,
# using libimagequant (the library behind pngquant).
#
#   python3 -I scripts/blender/quantize.py <in.png> <out.png>
#
# Needs the PyPI packages `imagequant` and `Pillow`, for example in a venv:
#   python3 -m venv /tmp/iq && /tmp/iq/bin/pip install imagequant pillow
#
# Copyright (C) 2026 Lloyd Stellar. AGPLv3, see LICENSE.

import os
import sys

import imagequant
from PIL import Image


def main():
    src, dst = sys.argv[1], sys.argv[2]
    im = Image.open(src).convert("RGBA")
    out = imagequant.quantize_pil_image(im, dithering_level=1.0,
                                        max_colors=256, min_quality=0,
                                        max_quality=100)
    tmp = dst + ".tmp.png"
    out.save(tmp, optimize=True)
    if os.path.getsize(tmp) < os.path.getsize(src):
        os.replace(tmp, dst)
    else:
        os.remove(tmp)
        if src != dst:
            im.save(dst, optimize=True)
    print(f"[quantize] {os.path.basename(dst)}: {os.path.getsize(dst)} bytes")


if __name__ == '__main__':
    main()
