#!/usr/bin/env python3
"""distill_simobj_snapshot.py — bake the in-game object-pass snapshot as an
ORDERED, heterogeneous entry list (pm64): buildings as grid CELL refs, creatures
as raw blits, in retail's exact painter order.

The in-game scrollmap renders terrain (FUN_00590f30) then an object pass
(FUN_00591440) that draws — depth-interleaved — the buildings (C30C tiles) and
the creatures (NPCs/animals/ships/birds, the c310 system).  The port draws the
terrain (layer 0) and the .town vegetation (layer 1 = trees/bushes); it has no
renderer for the runtime buildings + creatures.

pm62 baked every object-pass leaf blit as an absolute {tex,src,dst} (the first
M3 pixels).  pm64 makes the BUILDINGS grid-driven: each on-grid building blit is
re-emitted as a CELL ref {tile, sub, idx} resolved at render time through the
recovered tile descriptors (worldsim_objtiles_data.h) + the iso transform
(worldsim_obj.h) — pixel-identical (280/280 predicted dst == retail dst) but
driven by the real grid + real tile resolution + real transform.  The creatures
and the animated structure decorations stay raw blits.

Retail's painter order (the object pass's grid-walk + depth-flush) is NOT
reproducible by a building/creature split — 34/97 creatures are occluded by a
later building — so the entries are kept in ONE capture-ordered list and drawn in
order (a building cell-ref and a raw creature blit interleave exactly as retail
drew them).  This is the pixel-neutral, scroll-ready foundation for the eventual
combined buildings+creatures depth-sort (once the c310 creature grid lands).

Emits:
  src/worldsim_snapshot_data.h   — SIMOBJ_TEX[] (creature/decoration textures) +
                                    SIMOBJ_ENTRY[] (ordered: kind 0 raw / 1 cell)
  tests/objtile_dst_check.h      — {idx,w,h,flip,exp_dx,exp_dy} per building cell,
                                    the host-suite parity check (test_worldsim_obj)

Usage:
  distill_simobj_snapshot.py [--leaf runs/m3-snapshot/sim_obj_leaf.jsonl] \\
      [--grid runs/m3-c30c/c30c_grid.bin] [--town tests/fixtures/town/0.town] \\
      [-o src/worldsim_snapshot_data.h] [--check tests/objtile_dst_check.h]
"""
import argparse
import json
import sys
from pathlib import Path

from distill_building_tiles import SCROLL_ROW, SCROLL_COL, correlate

# Leaf call-sites the PORT ALREADY DRAWS or that need soft-alpha (quirk #22):
#   0x586693 terrain · 0x583215 trees · 0x583198 bushes  → port layers 0/1
#   0x551ffb veg/structure shadows · 0x5595d7 creature shadows → soft-alpha, defer
SKIP_SITES = {"0x586693", "0x583215", "0x583198", "0x551ffb", "0x5595d7"}


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--leaf", default="runs/m3-snapshot/sim_obj_leaf.jsonl")
    ap.add_argument("--grid", default="runs/m3-c30c/c30c_grid.bin")
    ap.add_argument("--town", default="tests/fixtures/town/0.town")
    ap.add_argument("-o", "--out", default="src/worldsim_snapshot_data.h")
    ap.add_argument("--check", default="tests/objtile_dst_check.h")
    args = ap.parse_args()

    # The building leaf↔cell correlation (the same one that bakes the descriptors).
    desc, matches, _unmatched, conflicts = correlate(args.leaf, args.grid, args.town)
    if conflicts:
        print(f"WARNING: {len(conflicts)} correlation conflicts", file=sys.stderr)
    # capture_i -> (tile, sub, idx) for the on-grid building blits
    matched_by_i = {capi: (t, s, idx) for capi, t, s, idx, _b in matches}

    rows = [json.loads(l) for l in Path(args.leaf).read_text().splitlines()
            if '"simleaf"' in l]
    rows.sort(key=lambda r: r["i"])               # capture (painter) order
    frame = rows[0].get("frame") if rows else None

    # Build the ordered entry list + the raw-blit texture table.
    tex_index, tex_list = {}, []
    entries = []                                  # (kind, ...)
    checks = []                                   # building cells for the host test
    n_cell = n_raw = 0
    for r in rows:
        name = r.get("tex_name")
        if not name:
            continue
        ret = (r.get("ret") or "").lower()
        if ret in SKIP_SITES:
            continue
        b = r["blit"]
        if r["i"] in matched_by_i:                # on-grid building → CELL ref
            t, s, idx = matched_by_i[r["i"]]
            entries.append(("cell", t, s, idx))
            checks.append((idx, b["w"], b["h"], b["dx"], b["dy"], t, s))
            n_cell += 1
        else:                                     # creature / decoration → RAW blit
            if b["w"] <= 0 or b["h"] <= 0:
                continue
            key = int(r.get("key") or "0", 16) if isinstance(r.get("key"), str) else 0
            color = int(r.get("color") or "0xffffffff", 16) \
                if isinstance(r.get("color"), str) else 0xffffffff
            if name not in tex_index:
                tex_index[name] = len(tex_list)
                tex_list.append((name, key))
            entries.append(("raw", tex_index[name], b["sx"], b["sy"],
                            b["dx"], b["dy"], b["w"], b["h"], color))
            n_raw += 1

    # ---- src/worldsim_snapshot_data.h ----
    o = []
    o.append("/* GENERATED by tools/distill_simobj_snapshot.py — DO NOT EDIT. */")
    o.append(f"/* In-game object-pass snapshot (town 0 / Luebeck, INGAME frame "
             f"{frame}, 1280x1024,")
    o.append(" * rng 0xC0FFEE), as an ORDERED entry list in retail painter order")
    o.append(" * (pm64). kind 1 = building CELL ref {tile,sub,idx} resolved through")
    o.append(" * worldsim_objtiles_data.h + worldsim_obj.h (the real grid + transform);")
    o.append(" * kind 0 = raw creature/decoration blit. Replayed by "
             "src/worldsim_snapshot.c.")
    o.append(" * See findings/ingame-sim-objects.md §pm64. */")
    o.append("#ifndef OPENMARE_WORLDSIM_SNAPSHOT_DATA_H")
    o.append("#define OPENMARE_WORLDSIM_SNAPSHOT_DATA_H")
    o.append("")
    o.append(f"#define SNAP_SCROLL_ROW {SCROLL_ROW}")
    o.append(f"#define SNAP_SCROLL_COL {SCROLL_COL}")
    o.append("")
    o.append("typedef struct { const char *aim; unsigned int key; } simobj_tex_t;")
    o.append("/* kind 0 (raw): tex,sx,sy,dx,dy,w,h,color used. "
             "kind 1 (cell): tile,sub,idx used. */")
    o.append("typedef struct {")
    o.append("    unsigned char  kind;")
    o.append("    unsigned short tile;          /* cell: tile id   ; raw: tex index */")
    o.append("    unsigned char  sub;           /* cell: footprint sub-cell */")
    o.append("    unsigned int   idx;           /* cell: c30c grid index (row*128+col) */")
    o.append("    short          sx, sy, dx, dy;/* raw blit src/dst */")
    o.append("    unsigned short w, h;          /* raw blit dims */")
    o.append("    unsigned int   color;         /* raw blit constant color */")
    o.append("} simobj_entry_t;")
    o.append("")
    o.append(f"static const simobj_tex_t SIMOBJ_TEX[] = {{   /* {len(tex_list)} "
             f"creature/decoration textures */")
    for name, key in tex_list:
        esc = name.replace("\\", "\\\\")
        o.append(f'    {{ "{esc}", 0x{key:08x}u }},')
    o.append("};")
    o.append(f"#define SIMOBJ_TEX_COUNT {len(tex_list)}")
    o.append("")
    o.append(f"static const simobj_entry_t SIMOBJ_ENTRY[] = {{   /* {len(entries)} "
             f"entries, painter order ({n_cell} cells + {n_raw} raw) */")
    for e in entries:
        if e[0] == "cell":
            _k, t, s, idx = e
            o.append(f"    {{ 1, {t}, {s}, {idx}u, 0,0,0,0, 0,0, 0u }},")
        else:
            _k, ti, sx, sy, dx, dy, w, h, color = e
            o.append(f"    {{ 0, {ti}, 0, 0u, {sx},{sy},{dx},{dy}, {w},{h}, "
                     f"0x{color:08x}u }},")
    o.append("};")
    o.append(f"#define SIMOBJ_ENTRY_COUNT {len(entries)}")
    o.append("")
    o.append("#endif /* OPENMARE_WORLDSIM_SNAPSHOT_DATA_H */")
    Path(args.out).write_text("\n".join(o) + "\n")

    # ---- tests/objtile_dst_check.h (host-suite parity check) ----
    c = []
    c.append("/* GENERATED by tools/distill_simobj_snapshot.py — DO NOT EDIT. */")
    c.append("/* Building-cell → retail dst parity check (pm64): for each on-grid")
    c.append(" * building blit, the captured retail {dx,dy} that worldsim_obj_cell_dst")
    c.append(" * (worldsim_obj.h) must reproduce from {idx,w,h,flip} at scroll 48/59.")
    c.append(" * Exercised by tests/test_worldsim_obj.c. */")
    c.append("#ifndef OPENMARE_OBJTILE_DST_CHECK_H")
    c.append("#define OPENMARE_OBJTILE_DST_CHECK_H")
    c.append(f"#define OBJDST_SCROLL_ROW {SCROLL_ROW}")
    c.append(f"#define OBJDST_SCROLL_COL {SCROLL_COL}")
    c.append("typedef struct { unsigned idx; int w, h, flip, exp_dx, exp_dy; } "
             "objdst_check_t;")
    c.append(f"#define OBJDST_CHECK_COUNT {len(checks)}")
    c.append("static const objdst_check_t OBJDST_CHECK[OBJDST_CHECK_COUNT] = {")
    for idx, w, h, dx, dy, t, s in checks:
        # recover flip from the descriptor (the matched record's flip flag)
        flip = desc[t][s][6]
        c.append(f"    {{ {idx}u, {w}, {h}, {flip}, {dx}, {dy} }},")
    c.append("};")
    c.append("#endif")
    Path(args.check).write_text("\n".join(c) + "\n")

    print(f"baked {len(entries)} entries ({n_cell} building cells + {n_raw} raw) / "
          f"{len(tex_list)} textures → {args.out}", file=sys.stderr)
    print(f"wrote {len(checks)} building-cell parity checks → {args.check}",
          file=sys.stderr)
    return 0


if __name__ == "__main__":
    sys.exit(main())
