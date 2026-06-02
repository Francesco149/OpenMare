#!/usr/bin/env python3
r"""town_preview.py — offline isometric preview of a `.town` terrain grid.

Renders a `.town` grid the way the engine's scrollmap terrain renderer
`FUN_00590f30` walks it — a staggered isometric projection of layer-0 cells —
but with **placeholder colours keyed by tile category** instead of the real
`.let`/`.aim` sprites (which the SGL DLL decodes at runtime). The point is to
**validate the camera + iso-walk + tile mapping entirely offline**, against a
retail INGAME capture, *before* wiring the live render.

Projection (byte-verified from `FUN_00590f30` @ 0x590f30, geometry from
`scripts/iso.ini` `[LIGHTNINGVIEW0]`: `TileSize=34 21`, `DownVector=17 11`):

    screen_x = col * tile_w + (row & 1) * half_w      # tile_w=34, half_w=17
    screen_y = row * half_h                            # half_h=11
    # a cell is drawn as a tile_w x tile_h (34x21) iso diamond placeholder

Cell format (4 bytes, layer 0): `{u16 tile_id, u8 sub_id, u8 tall_count}`.
`sub_id == 0xff` is an empty cell and is skipped (the `cell[1] != -1` guard).

Tile categories come from the `.let` filename via `tile_table.build_map`
(keyword heuristic in `classify`). This is a *structural* preview — water vs
land vs city vs wall vs road — so the town's shape can be eyeballed against
retail's frame and minimap. Pixel-fidelity needs the live per-map geometry and
the real sprites; that is the render integration's job (M2 #1).

See docs/findings/save-load.md ("terrain renderer FUN_00590f30") + engine-quirk
#41/#42, and tools/analyze/tile_table.py.
"""
from __future__ import annotations

import argparse
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import tile_table  # noqa: E402  (sibling tool: tile_id -> (.let name, param))

# iso.ini [LIGHTNINGVIEW0] base geometry.
TILE_W, TILE_H = 34, 21
HALF_W, HALF_H = 17, 11

# Category -> RGB. Chosen to make the land/water/city structure pop.
CAT_COLOR = {
    "void":     (0, 0, 0),
    "water":    (54, 98, 140),
    "grass":    (104, 138, 66),
    "road":     (170, 162, 138),
    "cliff":    (150, 128, 96),
    "tree":     (44, 86, 44),
    "wall":     (120, 120, 120),
    "building": (168, 84, 60),
    "ship":     (96, 70, 48),
    "other":    (200, 40, 200),   # magenta = unclassified (should be rare)
}

# Keyword -> category. First match wins (order matters: specific before generic).
# Matched against the `.aim` basename (the real descriptor), NOT the `.let`
# filename — numeric `.let` names (2_9, 1_1) are meaningless; their `.aim`
# (e.g. wasser_neu) is not.
KEYWORDS = [
    ("schwarz", "void"),
    ("wasser", "water"), ("meer", "water"), ("welle", "water"), ("fluss", "water"),
    ("teich", "water"),
    ("kaimauer", "wall"), ("steg", "road"),
    ("strasse", "road"), ("weg", "road"), ("platz", "road"), ("pflaster", "road"),
    ("bruecke", "road"), ("treppe", "road"), ("marktplatz", "road"),
    ("klippen", "cliff"), ("fels", "cliff"), ("stein", "cliff"), ("sand", "cliff"),
    ("strand", "cliff"),
    ("baum", "tree"), ("wald", "tree"), ("busch", "tree"), ("baeume", "tree"),
    ("tanne", "tree"), ("eiche", "tree"), ("birke", "tree"),
    ("mauer", "wall"), ("turm", "wall"), ("_tor", "wall"), ("palisade", "wall"),
    ("zaun", "wall"),
    ("schiff", "ship"), ("boot", "ship"), ("kogge", "ship"), ("galeere", "ship"),
    ("rasen", "grass"), ("wiese", "grass"), ("gras", "grass"), ("feld", "grass"),
    ("acker", "grass"), ("blumen", "grass"), ("busch", "grass"),
]
# everything else that has a .aim but no keyword = a building.


def classify(name: str | None) -> str:
    if not name:
        return "void"
    n = name.lower()
    for kw, cat in KEYWORDS:
        if kw in n:
            return cat
    return "building"


def load_town(path: Path):
    d = path.read_bytes()
    w = struct.unpack_from("<i", d, 2)[0]
    h = struct.unpack_from("<i", d, 6)[0]
    cells = w * h
    layer0 = d[10:10 + cells * 4]
    return w, h, layer0


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("town", type=Path, help=".town grid file")
    ap.add_argument("cpr", type=Path, help="CPR archive with iso/let/ (for tile names)")
    ap.add_argument("-o", "--out", type=Path, default=Path("/tmp/town_preview.png"))
    ap.add_argument("--scale", type=float, default=1.0,
                    help="downscale factor for the saved image (e.g. 0.25)")
    ap.add_argument("--diamonds", action="store_true",
                    help="draw iso diamonds instead of filled rects (slower, truer)")
    args = ap.parse_args(argv)

    from PIL import Image, ImageDraw

    id2aim = tile_table.build_aim_map(args.cpr)
    id2cat = {t: classify(aim) for t, aim in id2aim.items()}

    w, h, layer0 = load_town(args.town)
    print(f"town grid: {w} x {h}  ({w*h} cells)")

    cw = w * TILE_W + HALF_W + TILE_W
    ch = h * HALF_H + TILE_H
    print(f"canvas: {cw} x {ch}")
    img = Image.new("RGB", (cw, ch), (20, 20, 28))
    dr = ImageDraw.Draw(img)

    cat_counts = {}
    drawn = 0
    for row in range(h):
        oy = row * HALF_H
        ox0 = (row & 1) * HALF_W
        base = row * w
        for col in range(w):
            cell = struct.unpack_from("<I", layer0, (base + col) * 4)[0]
            sub = (cell >> 16) & 0xff
            if sub == 0xff:
                continue
            tid = cell & 0xffff
            if tid == 0:
                continue
            cat = id2cat.get(tid, "other")
            cat_counts[cat] = cat_counts.get(cat, 0) + 1
            color = CAT_COLOR[cat]
            x = col * TILE_W + ox0
            y = oy
            if args.diamonds:
                cx, cy = x + TILE_W // 2, y + TILE_H // 2
                dr.polygon([(cx, y), (x + TILE_W, cy), (cx, y + TILE_H), (x, cy)],
                           fill=color)
            else:
                dr.rectangle([x, y, x + TILE_W - 1, y + TILE_H - 1], fill=color)
            drawn += 1

    print(f"drawn cells: {drawn}")
    print("category histogram:")
    for cat, n in sorted(cat_counts.items(), key=lambda kv: -kv[1]):
        print(f"  {cat:10s} {n:7d}")

    if args.scale != 1.0:
        img = img.resize((max(1, int(cw * args.scale)), max(1, int(ch * args.scale))),
                         Image.NEAREST)
    img.save(args.out)
    print(f"wrote {args.out}  ({img.size[0]}x{img.size[1]})")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
