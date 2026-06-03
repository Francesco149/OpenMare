#!/usr/bin/env python3
"""
tools/analyze/minimap_annotate.py — overlay the decoded in-game minimap
geometry (from the --minimap-trace live capture) on a retail INGAME frame, so
the pixel coordinates can be eyeballed against what retail actually rendered.

Decoded by FUN_0059ceb0 (build) + FUN_0059c590 (draw); see
docs/findings/ingame-minimap.md. All rects are in logical 1280x1024 screen
coords (the grab is 1:1 at that resolution).

    nix develop -c python3 tools/analyze/minimap_annotate.py \
        runs/minimap/blit-trace/frames/anchor_INGAME.bmp -o /tmp/mm_annot.png
"""
from __future__ import annotations

import argparse
from pathlib import Path

from PIL import Image, ImageDraw

# Decoded geometry (live trace, town 0 @ 1280x1024). Each tuple: (x, y, w, h).
COMPOSITE = (1021, 42, 257, 226)     # FUN_0059c590+0xff: minimap surface → panel
VIEWBOX   = (1139, 90, 61, 91)       # FUN_0059c590 viewport box (gray 0x646464)
MARKERS   = [(1160, 89), (1062, 89), (1068, 85)]  # 3x3 town dots (0x59c818)
FRAME = [  # carved karte-border anims 59-62 (FUN_004ad829)
    (1020, 42, 260, 11),   # ObererRandKarte  (top)
    (1020, 53, 9, 204),    # LinkerRandKarte  (left)
    (1270, 53, 10, 204),   # RechterRandKarte (right)
    (1020, 257, 260, 12),  # UntererRandKarte (bottom)
]
CROP = (1008, 36, 1286, 278)         # region to show (x0, y0, x1, y1)
ZOOM = 3


def rect(d: ImageDraw.ImageDraw, ox: int, oy: int, r, color, width=1):
    x, y, w, h = r
    d.rectangle([x - ox, y - oy, x + w - 1 - ox, y + h - 1 - oy],
                outline=color, width=width)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("frame", type=Path)
    ap.add_argument("-o", "--out", type=Path, required=True)
    args = ap.parse_args()

    img = Image.open(args.frame).convert("RGB")
    x0, y0, x1, y1 = CROP
    crop = img.crop(CROP)
    z = crop.resize(((x1 - x0) * ZOOM, (y1 - y0) * ZOOM), Image.NEAREST)
    d = ImageDraw.Draw(z)

    def zr(r, color, width=1):
        x, y, w, h = r
        d.rectangle([(x - x0) * ZOOM, (y - y0) * ZOOM,
                     (x + w - x0) * ZOOM - 1, (y + h - y0) * ZOOM - 1],
                    outline=color, width=width)

    zr(COMPOSITE, (0, 255, 0), 1)          # green: minimap surface composite
    for f in FRAME:
        zr(f, (0, 160, 255), 1)            # blue: carved frame borders
    zr(VIEWBOX, (255, 0, 0), 1)            # red: viewport box
    for mx, my in MARKERS:
        zr((mx, my, 3, 3), (255, 0, 255), 1)  # magenta: town markers

    z.save(args.out)
    print(f"wrote {args.out} ({z.size[0]}x{z.size[1]}, {ZOOM}x)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
