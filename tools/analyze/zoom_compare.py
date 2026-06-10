#!/usr/bin/env python3
"""
zoom_compare.py — nearest-neighbour zoom + side-by-side image comparison.

A standalone visual aid for eyeballing pixel-level differences in captured
frames / grabs that are below the visual threshold at 1:1 (e.g. the gold
main-menu hover overlay fading in over the baked Hauptmenu.jpg label, or a
font-glyph that landed a pixel off).  Modelled on openrecet's
`scenario-test.py` `render_sidebyside_zoom`, factored out as a one-shot CLI
so it works on any pair (or single) of images without the scenario harness.

Two modes:

  * Single image: crop a rect and NEAREST-upscale it.
        zoom_compare.py grab.bmp --crop 0 412 112 68 --factor 8 --out z.png

  * Two images (A vs B): each cropped+upscaled, laid out A│B; add --diff for
    a third red-tinted panel marking every pixel that differs.
        zoom_compare.py ours.bmp retail.bmp --crop 235 185 246 300 \
            --factor 6 --diff --label-a openmare --label-b retail --out z.png

NEAREST is deliberate — every source pixel becomes a `factor`×`factor` block
so pixel boundaries stay crisp (interpolation would smear exactly the
edges you are trying to inspect).  Crop is clipped to the image bounds, so a
too-large rect yields a smaller panel instead of a crash.  Omit --crop to
zoom the whole image.

Run inside `nix develop` (needs PIL; numpy only for --diff).
"""
from __future__ import annotations

import argparse
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont


def _load(src) -> Image.Image:
    """Accept a path (Path/str) OR an already-open PIL image; return RGB."""
    if isinstance(src, Image.Image):
        return src.convert("RGB")
    return Image.open(src).convert("RGB")


def _crop_rect(img: Image.Image, rect: tuple[int, int, int, int] | None):
    if rect is None:
        return img
    x, y, w, h = rect
    x0 = max(0, min(x, img.width))
    y0 = max(0, min(y, img.height))
    x1 = max(x0, min(x + w, img.width))
    y1 = max(y0, min(y + h, img.height))
    return img.crop((x0, y0, x1, y1))


def _upscale(img: Image.Image, factor: int) -> Image.Image:
    return img.resize(
        (max(1, img.width * factor), max(1, img.height * factor)),
        Image.Resampling.NEAREST,
    )


def _label_strip(width: int, text: str, font_px: int) -> Image.Image:
    strip_h = font_px + 10
    strip = Image.new("RGB", (width, strip_h), (24, 24, 28))
    draw = ImageDraw.Draw(strip)
    try:
        font = ImageFont.truetype("DejaVuSansMono.ttf", font_px)
    except Exception:
        font = ImageFont.load_default()
    draw.text((5, 4), text, fill=(220, 220, 120), font=font)
    return strip


def _panel(img: Image.Image, label: str, font_px: int) -> Image.Image:
    strip = _label_strip(img.width, label, font_px)
    out = Image.new("RGB", (img.width, img.height + strip.height), (0, 0, 0))
    out.paste(strip, (0, 0))
    out.paste(img, (0, strip.height))
    return out


def _diff_tint(a: Image.Image, b: Image.Image, threshold: int = 12):
    """Red-tint panel: 50/50 red wherever |b-a| >= threshold (per channel).
    a/b must be the same size (the upscaled crops)."""
    import numpy as np
    aa = np.asarray(a, dtype="int16")
    bb = np.asarray(b, dtype="int16")
    n = min(aa.shape[0], bb.shape[0]), min(aa.shape[1], bb.shape[1])
    aa, bb = aa[:n[0], :n[1]], bb[:n[0], :n[1]]
    mask = (abs(bb - aa).max(axis=2) >= threshold)
    out = bb.copy()
    red = np.array([255, 0, 0], dtype="int16")
    out[mask] = (out[mask] + red) // 2
    return Image.fromarray(out.astype("uint8")), int(mask.sum())


def render_sheet(images, crop=None, factor=8, diff=False,
                 diff_threshold=12, labels=None):
    """Build the NEAREST-zoom comparison sheet (the one renderer; CLI + callers).

    images:  list of 1 or 2 sources (Path/str/PIL.Image). 1 → a single zoom
             panel; 2 → A│B, plus a red-tinted diff panel when `diff`.
    crop:    (x, y, w, h) source rect, or None for the whole image.
    factor:  integer NEAREST upscale (clamped ≥1). Every source pixel becomes a
             factor×factor block, so boundaries stay crisp (the zoom-3to1 rule).
    labels:  optional [label_a, label_b]; default = the source basename.

    Returns (sheet: PIL.Image, meta: dict) where meta carries factor, crop,
    n_panels, ndiff (None unless a diff panel was drawn) and the sheet dims.
    """
    rect = tuple(crop) if crop else None
    factor = max(1, int(factor))
    srcs = list(images)
    crops = [_upscale(_crop_rect(_load(s), rect), factor) for s in srcs]
    font_px = max(12, crops[0].width // 40)

    def _name(i):
        s = srcs[i]
        return getattr(s, "name", None) or f"img{i}"

    ndiff = None
    if len(srcs) == 1:
        lab = (labels[0] if labels else None) or _name(0)
        sheet = _panel(crops[0], lab, font_px)
        n_panels = 1
    else:
        labs = labels or [_name(0), _name(1)]
        panels = [_panel(crops[i], labs[i], font_px) for i in range(2)]
        if diff:
            d, ndiff = _diff_tint(crops[0], crops[1], diff_threshold)
            panels.append(_panel(d, f"diff ({ndiff} px)", font_px))
        gap = 6
        ph = max(p.height for p in panels)
        total_w = sum(p.width for p in panels) + gap * (len(panels) - 1)
        sheet = Image.new("RGB", (total_w, ph), (0, 0, 0))
        x = 0
        for p in panels:
            sheet.paste(p, (x, 0))
            x += p.width + gap
        n_panels = len(panels)

    meta = {"factor": factor, "crop": list(rect) if rect else None,
            "n_panels": n_panels, "ndiff": ndiff,
            "width": sheet.width, "height": sheet.height}
    return sheet, meta


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(
        description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("images", nargs="+", type=Path,
                    help="one image (zoom) or two images (A B comparison)")
    ap.add_argument("--crop", nargs=4, type=int, metavar=("X", "Y", "W", "H"),
                    default=None, help="source rect to zoom (default: whole image)")
    ap.add_argument("--factor", type=int, default=8, help="integer upscale (default 8)")
    ap.add_argument("--diff", action="store_true",
                    help="add a red-tinted diff panel (two-image mode only)")
    ap.add_argument("--diff-threshold", type=int, default=12)
    ap.add_argument("--label-a", default=None)
    ap.add_argument("--label-b", default=None)
    ap.add_argument("--out", type=Path, required=True)
    args = ap.parse_args(argv)

    labels = None
    if args.label_a or args.label_b:
        labels = [args.label_a or args.images[0].name,
                  args.label_b or (args.images[1].name if len(args.images) > 1 else "")]
    sheet, meta = render_sheet(
        args.images, crop=args.crop, factor=args.factor, diff=args.diff,
        diff_threshold=args.diff_threshold, labels=labels)

    args.out.parent.mkdir(parents=True, exist_ok=True)
    sheet.save(args.out)
    rect = meta["crop"]
    suffix = "" if rect is None else f" crop=({rect[0]},{rect[1]}) {rect[2]}x{rect[3]}"
    print(f"wrote {args.out}  ({sheet.width}x{sheet.height}, "
          f"x{meta['factor']}{suffix})")
    return 0


if __name__ == "__main__":
    sys.exit(main())
