#!/usr/bin/env python3
"""distill_building_tiles.py — the in-game building tile-descriptor map (pm64).

Resolves pm63's "Next session #1": build `tile_id -> {aim, key, frames[sub]}`
for the in-game C30C *building* tiles (8bit_rathaus / mauer / kranlinks / docks /
structures) by **leaf<->cell correlation**, with no `+0x98`-table capture.

The buildings are C30C (layer-1) tiles drawn by the object pass FUN_00591440 (see
findings/ingame-sim-objects.md §pm63). Their per-cell tile blit FUN_00552c90
(ret 0x552d54) / FUN_00551c80 (ret 0x551ce2) reads an 8-byte frame record
{src_x,src_y,w,h} indexed by the cell's `sub`, the texture from the tile's sprite,
and draws it bottom-anchored. The high-id tiles (924..1018) are NOT in `iso/let/`,
so the port has no descriptor for them — this tool recovers each one from the
captured leaf blits.

THE CORRELATION (validated 280/280, pm64).  A captured building leaf blit
(`--sim-obj-trace` -> sim_obj_leaf.jsonl) carries {tex_name, key, src rect
(sx,sy,w,h) = the frame, dst rect (dx,dy)}.  Inverse-transform its dst -> a C30C
cell using the SAME iso transform the port's worldrender uses (scroll row 48 /
col 59, the live-measured town-0 framing), with the BUILDING anchor convention:

    base_y = dy + h - 11          # buildings anchor one half-row (HALF_H=11) below
    row    = 48 + (base_y - 42)//11
    par    = row & 1
    base_x = dx          (flip=0)  OR  dx - w   (flip=1, the wide-strip right half)
    col    = 59 + (base_x + 17 - (17 if par else 0))//34     (base_x on the half grid)

The matched C30C cell gives (tile, sub); accumulate tile -> sub -> {aim,key,
src,flip}.  The forward direction (cell -> dst) reproduces every captured blit
EXACTLY (predicted dst == retail dst for all 280 on-grid building blits, 0
mismatch), so a grid-driven render using these descriptors is pixel-identical to
the verified pm62 snapshot — but driven by the real grid + real tile resolution +
real transform.

Emits src/worldsim_objtiles_data.h: OBJTILE[tile_id] (dense, designated init) ->
{aim, key, frame0, nframe}; OBJFRAME[] the per-sub {sx,sy,w,h,flip} records.

Usage:
  distill_building_tiles.py [--leaf runs/m3-snapshot/sim_obj_leaf.jsonl] \\
      [--grid runs/m3-c30c/c30c_grid.bin] [--town tests/fixtures/town/0.town] \\
      [--out src/worldsim_objtiles_data.h] [--report]
"""
import argparse
import json
import struct
import sys
from collections import defaultdict

# Building object-pass leaf call-sites (ret VA) — the C30C tile draws
# (FUN_00552c90 / FUN_00551c80 / the structure draws). NOT the c310 creature
# leaves (0x559516 etc.) and NOT terrain/veg/shadows. See pm62/pm63 census.
BUILDING_SITES = {"0x552d54", "0x551ce2", "0x585636",
                  "0x584f71", "0x58456d", "0x58127d"}

# Port iso transform — the live-measured town-0 framing (worldrender.c).
SCROLL_ROW, SCROLL_COL = 48, 59
GRID_W = 128                       # 0.town width (idx = row*W + col)
HALF_H = 11
TILE_W = 34
HALF_W = 17
VP_Y = 42
OX = VP_Y                          # screen-y origin (== VP_Y)
BUILD_ANCHOR_DY = HALF_H           # buildings sit one half-row below image bottom


def cell_to_anchor(row, col):
    """Port screen anchor (sx, sy) for a cell — mirrors draw_objects."""
    par = row & 1
    sx = -HALF_W + (col - SCROLL_COL) * TILE_W + (HALF_W if par else 0)
    sy = OX + (row - SCROLL_ROW) * HALF_H
    return sx, sy


def blit_to_cell(dx, dy, w, h):
    """Inverse: a building leaf blit's dst -> (row, col, flip) or None.

    Returns (row, col, flip) when the dst lands on the half-tile iso grid with
    the building anchor; None otherwise (off-grid decorations / non-integer)."""
    base_y = dy + h - BUILD_ANCHOR_DY
    ny = base_y - OX
    if ny % HALF_H:
        return None
    row = SCROLL_ROW + ny // HALF_H
    par = row & 1
    for base_x, flip in ((dx, 0), (dx - w, 1)):
        nx = base_x + HALF_W - (HALF_W if par else 0)
        if nx % TILE_W == 0:
            col = SCROLL_COL + nx // TILE_W
            return row, col, flip
    return None


def read_grid(path):
    buf = open(path, "rb").read()
    n = len(buf) // 4
    cells = struct.unpack_from("<%dI" % n, buf, 0)
    return cells


def town_wh(path):
    d = open(path, "rb").read()
    w, h = struct.unpack_from("<ii", d, 2)
    return w, h


def correlate(leaf_path, grid_path, town_path):
    """Returns (descriptors, matches, unmatched).

    descriptors: tile_id -> sub -> (aim, key, sx, sy, w, h, flip)
    matches:     list of (capture_i, tile, sub, idx, blit) for on-grid building blits
    unmatched:   list of leaf rows that did not land on a building cell
    """
    w, h = town_wh(town_path)
    assert w == GRID_W, f"town width {w} != {GRID_W}"
    cells = read_grid(grid_path)
    assert len(cells) == w * h, f"grid {len(cells)} != {w*h}"

    def tile(c):
        return c & 0xFFFF

    def sub(c):
        return (c >> 16) & 0xFF

    rows = [json.loads(l) for l in open(leaf_path)]
    bldg = [r for r in rows
            if (r.get("ret") or "") in BUILDING_SITES and r.get("tex_name")]

    desc = defaultdict(dict)        # tile -> sub -> tuple
    conflicts = []
    matches = []
    unmatched = []
    for r in bldg:
        b = r["blit"]
        rc = blit_to_cell(b["dx"], b["dy"], b["w"], b["h"])
        if rc is None:
            unmatched.append(r)
            continue
        row, col, flip = rc
        if not (0 <= row < h and 0 <= col < w) or tile(cells[row * w + col]) == 0:
            unmatched.append(r)
            continue
        c = cells[row * w + col]
        t, s = tile(c), sub(c)
        key = int(r.get("key") or "0", 16)
        rec = (r["tex_name"], key, b["sx"], b["sy"], b["w"], b["h"], flip)
        if s in desc[t] and desc[t][s] != rec:
            conflicts.append((t, s, desc[t][s], rec))
        desc[t][s] = rec
        matches.append((r["i"], t, s, row * w + col, b))
    return desc, matches, unmatched, conflicts


def emit_header(desc, out_path):
    tiles = sorted(desc)
    max_tile = max(tiles)
    # Flatten frames per tile into a contiguous [0..maxsub] block (gaps zeroed).
    frames = []                     # list of (sx,sy,w,h,flip)
    tile_meta = {}                  # tile -> (aim, key, frame0, nframe)
    for t in tiles:
        subs = desc[t]
        nsub = max(subs) + 1
        # a tile loads one texture with one key; take it from any captured sub
        aim = next(iter(subs.values()))[0]
        key = next(iter(subs.values()))[1]
        frame0 = len(frames)
        for s in range(nsub):
            if s in subs:
                _aim, _key, sx, sy, w, h, flip = subs[s]
                frames.append((sx, sy, w, h, flip))
            else:
                frames.append((0, 0, 0, 0, 0))   # gap (w==0 -> skipped at blit)
        tile_meta[t] = (aim, key, frame0, nsub)

    lines = []
    lines.append("/* GENERATED by tools/distill_building_tiles.py — DO NOT EDIT. */")
    lines.append("/* In-game C30C building tile-descriptor map (pm64): tile_id ->")
    lines.append(" * {aim, colorkey, per-sub frame records {src_x,src_y,w,h,flip}}, "
                 "recovered")
    lines.append(" * by leaf<->cell correlation from a retail --sim-obj-trace capture")
    lines.append(" * (town 0 / Luebeck, INGAME, 1280x1024, rng 0xC0FFEE).  The buildings")
    lines.append(" * are C30C tiles drawn by the object pass FUN_00591440; their per-cell")
    lines.append(" * blit reads frame[sub] = {src_x,src_y,w,h} and draws it bottom-anchored")
    lines.append(" * one half-row (11px) below the image bottom, flipping the right wide-")
    lines.append(" * strip by +w. The high-id tiles (924..1018) are not in iso/let/, so")
    lines.append(" * these descriptors are the port's only source for them. See")
    lines.append(" * findings/ingame-sim-objects.md §pm64. */")
    lines.append("#ifndef OPENMARE_WORLDSIM_OBJTILES_DATA_H")
    lines.append("#define OPENMARE_WORLDSIM_OBJTILES_DATA_H")
    lines.append("")
    lines.append("typedef struct { unsigned short sx, sy, w, h; unsigned char flip; } "
                 "objframe_t;")
    lines.append("typedef struct { const char *aim; unsigned int key; "
                 "unsigned short frame0, nframe; } objtile_t;")
    lines.append("")
    lines.append(f"#define OBJTILE_MAX {max_tile + 1}")
    lines.append(f"#define OBJFRAME_COUNT {len(frames)}")
    lines.append("")
    lines.append(f"static const objframe_t OBJFRAME[OBJFRAME_COUNT] = {{   "
                 f"/* {len(frames)} per-sub frame records */")
    for sx, sy, w, h, flip in frames:
        lines.append(f"    {{ {sx}, {sy}, {w}, {h}, {flip} }},")
    lines.append("};")
    lines.append("")
    lines.append("/* dense by tile_id; nframe==0 => no captured descriptor (off-screen "
                 "at capture). */")
    lines.append("static const objtile_t OBJTILE[OBJTILE_MAX] = {")
    for t in tiles:
        aim, key, frame0, nsub = tile_meta[t]
        esc = aim.replace("\\", "\\\\")
        lines.append(f'    [{t}] = {{ "{esc}", 0x{key:08x}u, {frame0}, {nsub} }},')
    lines.append("};")
    lines.append("")
    lines.append("#endif /* OPENMARE_WORLDSIM_OBJTILES_DATA_H */")
    open(out_path, "w").write("\n".join(lines) + "\n")
    return max_tile, len(frames), tile_meta


def validate(desc, matches):
    """Forward-reconstruct each match's dst from the descriptor; must equal the
    captured dst (the parity guarantee for a grid-driven render)."""
    bad = 0
    for capi, t, s, idx, b in matches:
        row, col = idx // GRID_W, idx % GRID_W
        sx, sy = cell_to_anchor(row, col)
        _aim, _key, fsx, fsy, w, h, flip = desc[t][s]
        pdx = sx + (w if flip else 0)
        pdy = sy - h + BUILD_ANCHOR_DY
        if pdx != b["dx"] or pdy != b["dy"] or w != b["w"] or h != b["h"]:
            bad += 1
    return bad


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--leaf", default="runs/m3-snapshot/sim_obj_leaf.jsonl")
    ap.add_argument("--grid", default="runs/m3-c30c/c30c_grid.bin")
    ap.add_argument("--town", default="tests/fixtures/town/0.town")
    ap.add_argument("--out", default="src/worldsim_objtiles_data.h")
    ap.add_argument("--report", action="store_true")
    args = ap.parse_args()

    desc, matches, unmatched, conflicts = correlate(args.leaf, args.grid, args.town)

    if conflicts:
        print(f"WARNING: {len(conflicts)} (tile,sub) conflicts (correlation "
              f"ambiguity):", file=sys.stderr)
        for t, s, a, b in conflicts[:8]:
            print(f"  tile {t} sub {s}: {a} vs {b}", file=sys.stderr)

    bad = validate(desc, matches)
    npairs = sum(len(v) for v in desc.values())
    hi = sorted(t for t in desc if t > 923)

    print(f"matched building blits: {len(matches)}  unmatched (decorations): "
          f"{len(unmatched)}", file=sys.stderr)
    print(f"distinct tile ids: {len(desc)}  (tile,sub) frames: {npairs}  "
          f"high-id(>923): {len(hi)}", file=sys.stderr)
    print(f"forward-reconstruction mismatches (must be 0): {bad}", file=sys.stderr)
    if bad:
        sys.exit("FATAL: descriptor forward-reconstruction does not match capture")

    if args.report:
        for t in sorted(desc):
            subs = desc[t]
            aim = next(iter(subs.values()))[0].split("/")[-1]
            print(f"  tile {t:4d}  {aim:34s}  subs={sorted(subs)}")

    max_tile, nframes, _ = emit_header(desc, args.out)
    print(f"wrote {args.out}: OBJTILE[{max_tile+1}] / {nframes} frames "
          f"({len(desc)} tiles)", file=sys.stderr)


if __name__ == "__main__":
    main()
