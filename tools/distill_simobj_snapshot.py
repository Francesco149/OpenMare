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

from distill_building_tiles import (SCROLL_ROW, SCROLL_COL, TILE_W, HALF_W,
                                    HALF_H, VP_Y, correlate)

# Leaf call-sites the PORT ALREADY DRAWS (terrain + the .town vegetation):
#   0x586693 terrain · 0x583215 trees · 0x583198 bushes  → port layers 0/1
# The shadow call-sites 0x551ffb (veg/structure shadows Schatten_*/*_Schatten)
# and 0x5595d7 (creature shadows _X_*_shd) are NO LONGER skipped: they are
# 8-bit *palettized* sprites the object pass draws with the SAME
# SetConstantColor + sgl_DrawBitmapRect the buildings use — just with the
# captured ~39 %-alpha constant color 0x64ffffff instead of opaque white.  They
# are NOT the 32-bit-RGBA alpha wall (quirk #22, which only bites C2DAnimation
# widgets), so they replay as ordinary raw blits and the SGL reproduces retail's
# blend bit-for-bit (same DLL, same call).  See findings/ingame-sim-objects.md.
# The terrain pass 0x586693 is handled specially (see the loop): the port
# regenerates it from the .town via draw_layer (proven drawcall-faithful, pm68 —
# live c308 == .town, frames match), EXCEPT the runtime-generated overlays that
# are NOT in the .town file, which must be baked + replayed.
SKIP_SITES = {"0x583215", "0x583198"}

# Terrain-pass (0x586693) textures the port does NOT regenerate because they are
# runtime overlays absent from the .town file: klippen_flut = the coastal cliff
# flood/water shimmer (~6 % alpha, 134 blits at INGAME@339), the only terrain
# drawcall pm68's audit found missing.  Baked into SIMOBJ_TERRAIN_OVERLAY[] and
# replayed right after draw_layer (it overlays the cliff tiles).
TERRAIN_OVERLAY_SUBSTR = ("klippen_flut",)

# The structure/veg shadows (0x551ffb) are drawn by retail as a contiguous EARLY
# block (capture i=2703..3128) that precedes ALL the trees (i=3134+), buildings
# (i=3156+) and creatures (i=3200+) — i.e. they paint on the bare ground first,
# then the trees/buildings cover them.  The port draws its .town trees (layer 1,
# draw_objects) and the snapshot buildings AFTER the terrain, so these shadows
# must run in their own PRE-PASS (after the terrain, before draw_objects) or they
# land on TOP of the trees/buildings (the "shadow drawn over the tree" bug).  So
# 0x551ffb → SIMOBJ_SHADOW_PRE[] (a separate pre-pass list); the creature shadows
# 0x5595d7 stay interleaved in SIMOBJ_ENTRY (they sort with their creatures).
SHADOW_PRE_SITES = {"0x551ffb"}

# Object-layer scroll origin (pm65) — the screen offset the engine subtracts from
# every object-pass blit (scrollmap+0xc650/+0xc654; live dumpScrollmapGeom gives
# origin_x=2023, origin_y=538 at the town-0 framing).  Expressing every raw
# creature/decoration blit as a WORLD anchor (= captured dst + this origin) makes
# the whole object layer scroll-driven by one camera, consistent with the
# building cells (which scroll by SCROLL_ROW/COL): a +1 col scroll shifts both by
# -TILE_W, a +1 row scroll by -HALF_H.  Pixel-neutral at the captured framing
# (render dst = world - origin == captured dst).  The creature leaf trace's
# independent plc_x/plc_y confirm the X exactly and the Y up to VP_Y (the geom
# origin sits VP_Y below the creature-anchor frame) — see findings §pm65.
SCROLL_PX_X = SCROLL_COL * TILE_W + HALF_W       # = 2023 (== live origin_x)
SCROLL_PX_Y = SCROLL_ROW * HALF_H - 32           # = 496  (== origin_y 538 - VP_Y 42)
assert SCROLL_PX_X == 2023 and SCROLL_PX_Y == 496


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--leaf", default="runs/m3-snapshot/sim_obj_leaf.jsonl")
    ap.add_argument("--grid", default="runs/m3-c30c/c30c_grid.bin")
    ap.add_argument("--town", default="tests/fixtures/town/0.town")
    ap.add_argument("-o", "--out", default="src/worldsim_snapshot_data.h")
    ap.add_argument("--check", default="tests/objtile_dst_check.h")
    ap.add_argument("--check-cre", default="tests/creature_anchor_check.h")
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
    entries = []                                  # (kind, ...) main pass (capture order)
    pre_entries = []                              # 0x551ffb shadow pre-pass (capture order)
    terr_overlay = []                             # 0x586693 runtime overlays (klippen_flut)
    checks = []                                   # building cells for the host test
    cre_checks = []                               # creature plc->dst anchor checks
    n_cell = n_raw = n_pre = n_terr = 0

    def raw_tuple(r, b, key_override=None):
        """Bake one leaf blit as a WORLD-anchored raw entry (tex_idx, sx, sy,
        wx, wy, w, h, color); registers the texture.  pm65 anchoring.
        key_override forces the texture's color-key (the leaf trace records the
        SGL's live SetColorKey register, which is 0 for klippen_flut even though
        the .bmp is magenta-keyed — pm68b)."""
        nm = r.get("tex_name")
        key = int(r.get("key") or "0", 16) if isinstance(r.get("key"), str) else 0
        if key_override is not None:
            key = key_override
        color = int(r.get("color") or "0xffffffff", 16) \
            if isinstance(r.get("color"), str) else 0xffffffff
        if nm not in tex_index:
            tex_index[nm] = len(tex_list)
            tex_list.append((nm, key))
        return (tex_index[nm], b["sx"], b["sy"],
                b["dx"] + SCROLL_PX_X, b["dy"] + SCROLL_PX_Y, b["w"], b["h"], color)

    for r in rows:
        name = r.get("tex_name")
        if not name:
            continue
        ret = (r.get("ret") or "").lower()
        b = r["blit"]
        if ret == "0x586693":                     # terrain pass — port regenerates it
            # ...except runtime overlays absent from the .town (the cliff flood
            # shimmer): bake those, skip the rest (draw_layer draws them).
            if (any(s in name.lower() for s in TERRAIN_OVERLAY_SUBSTR)
                    and b["w"] > 0 and b["h"] > 0):
                # Klippen_Flut.bmp is magenta-keyed (mean RGB ~magenta) but the
                # leaf trace records key=0 — force the magenta key so the padding
                # doesn't bleed (else a 6%-alpha magenta wash over the coast).
                terr_overlay.append(raw_tuple(r, b, key_override=0xffff00ff))
                n_terr += 1
            continue
        if ret in SKIP_SITES:                     # trees/bushes — port layer 1
            continue
        if ret in SHADOW_PRE_SITES:               # structure/veg shadow → PRE-PASS
            if b["w"] <= 0 or b["h"] <= 0:
                continue
            pre_entries.append(raw_tuple(r, b))
            n_pre += 1
            continue
        if r["i"] in matched_by_i:                # on-grid building → CELL ref
            t, s, idx = matched_by_i[r["i"]]
            entries.append(("cell", t, s, idx))
            checks.append((idx, b["w"], b["h"], b["dx"], b["dy"], t, s))
            n_cell += 1
        else:                                     # creature / decoration → RAW blit
            if b["w"] <= 0 or b["h"] <= 0:
                continue
            # WORLD-anchored (pm65): captured dst + the object-layer scroll origin;
            # the render subtracts it back (pixel-neutral) but scrolls with the cells.
            entries.append(("raw", *raw_tuple(r, b)))
            n_raw += 1
            # The creature class leaf (FUN_00559470, ret 0x559516) carries the
            # object's own fine origin plc_x/plc_y + frame offset fr.ox/oy — an
            # INDEPENDENT measurement that dst == plc - SCROLL_PX + frame_off, i.e.
            # the proof SCROLL_PX is the real scrollmap origin (pinned by the test).
            if "plc_x" in r and "fr" in r:
                fr = r["fr"]
                cre_checks.append((r["plc_x"], r["plc_y"], fr["ox"], fr["oy"],
                                   b["dx"], b["dy"]))

    # ---- src/worldsim_snapshot_data.h ----
    o = []
    o.append("/* GENERATED by tools/distill_simobj_snapshot.py — DO NOT EDIT. */")
    o.append(f"/* In-game object-pass snapshot (town 0 / Luebeck, INGAME frame "
             f"{frame}, 1280x1024,")
    o.append(" * rng 0xC0FFEE), as an ORDERED entry list in retail painter order")
    o.append(" * (pm64). kind 1 = building CELL ref {tile,sub,idx} resolved through")
    o.append(" * worldsim_objtiles_data.h + worldsim_obj.h (the real grid + transform);")
    o.append(" * kind 0 = raw creature/decoration blit, WORLD-anchored (pm65): wx,wy =")
    o.append(" * captured dst + the object-layer scroll origin (SNAP_SCROLL_PX), so the")
    o.append(" * render (dst = wx-X, wy-Y) is pixel-neutral at the captured framing but")
    o.append(" * scrolls with the building cells under one camera. Replayed by")
    o.append(" * src/worldsim_snapshot.c. See findings/ingame-sim-objects.md §pm64/§pm65. */")
    o.append("#ifndef OPENMARE_WORLDSIM_SNAPSHOT_DATA_H")
    o.append("#define OPENMARE_WORLDSIM_SNAPSHOT_DATA_H")
    o.append("")
    o.append(f"#define SNAP_SCROLL_ROW {SCROLL_ROW}")
    o.append(f"#define SNAP_SCROLL_COL {SCROLL_COL}")
    o.append("/* Object-layer scroll origin (== live scrollmap+0xc650/+0xc654, pm65):")
    o.append(" * the screen offset subtracted from every world-anchored raw blit.")
    o.append(" * Derived from SNAP_SCROLL_ROW/COL so buildings + raw blits scroll as one. */")
    o.append(f"#define SNAP_SCROLL_PX_X {SCROLL_PX_X}")
    o.append(f"#define SNAP_SCROLL_PX_Y {SCROLL_PX_Y}")
    o.append("")
    o.append("typedef struct { const char *aim; unsigned int key; } simobj_tex_t;")
    o.append("/* kind 0 (raw): tex,sx,sy,wx,wy,w,h,color used. "
             "kind 1 (cell): tile,sub,idx used. */")
    o.append("typedef struct {")
    o.append("    unsigned char  kind;")
    o.append("    unsigned short tile;          /* cell: tile id   ; raw: tex index */")
    o.append("    unsigned char  sub;           /* cell: footprint sub-cell */")
    o.append("    unsigned int   idx;           /* cell: c30c grid index (row*128+col) */")
    o.append("    short          sx, sy;        /* raw blit src */")
    o.append("    short          wx, wy;        /* raw blit WORLD anchor (dst + scroll origin) */")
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
            _k, ti, sx, sy, wx, wy, w, h, color = e
            o.append(f"    {{ 0, {ti}, 0, 0u, {sx},{sy},{wx},{wy}, {w},{h}, "
                     f"0x{color:08x}u }},")
    o.append("};")
    o.append(f"#define SIMOBJ_ENTRY_COUNT {len(entries)}")
    o.append("")
    o.append("/* Structure/veg shadow PRE-PASS (kind 0 layout): drawn after the terrain")
    o.append(" * and BEFORE the .town vegetation (draw_objects) + the snapshot, mirroring")
    o.append(" * retail's early shadow block (capture i=2703..3128 precede all trees/")
    o.append(" * buildings) — so the shadows land on the bare ground UNDER the trees, not")
    o.append(" * on top of them. Same SIMOBJ_TEX indices. See findings §pm67. */")
    o.append(f"static const simobj_entry_t SIMOBJ_SHADOW_PRE[] = {{   /* {len(pre_entries)} "
             f"structure/veg shadows */")
    for ti, sx, sy, wx, wy, w, h, color in pre_entries:
        o.append(f"    {{ 0, {ti}, 0, 0u, {sx},{sy},{wx},{wy}, {w},{h}, 0x{color:08x}u }},")
    o.append("};")
    o.append(f"#define SIMOBJ_SHADOW_PRE_COUNT {len(pre_entries)}")
    o.append("")
    o.append("/* Terrain-pass runtime OVERLAYS not in the .town (kind 0 layout): the")
    o.append(" * coastal cliff flood/water shimmer (klippen_flut, ~6% alpha). Drawn right")
    o.append(" * after the terrain (draw_layer) — it overlays the cliff tiles — and before")
    o.append(" * the shadow pre-pass, mirroring its place in retail's terrain pass. The one")
    o.append(" * terrain drawcall the port can't regenerate from the .town (pm68). */")
    o.append(f"static const simobj_entry_t SIMOBJ_TERRAIN_OVERLAY[] = {{   /* {len(terr_overlay)} "
             f"runtime terrain overlays */")
    for ti, sx, sy, wx, wy, w, h, color in terr_overlay:
        o.append(f"    {{ 0, {ti}, 0, 0u, {sx},{sy},{wx},{wy}, {w},{h}, 0x{color:08x}u }},")
    o.append("};")
    o.append(f"#define SIMOBJ_TERRAIN_OVERLAY_COUNT {len(terr_overlay)}")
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

    # ---- tests/creature_anchor_check.h (host-suite RE pin, pm65) ----
    a = []
    a.append("/* GENERATED by tools/distill_simobj_snapshot.py — DO NOT EDIT. */")
    a.append("/* Creature world-anchor parity (pm65): each in-game creature leaf")
    a.append(" * (FUN_00559470, ret 0x559516) carries its object's own fine origin")
    a.append(" * plc_x/plc_y + frame offset fr.ox/oy, measured INDEPENDENTLY of the dst.")
    a.append(" * The object-layer scroll origin (CREANCHOR_SCROLL_PX) must satisfy")
    a.append(" *     dst = plc - SCROLL_PX + frame_off")
    a.append(" * for every creature — the RE proof that SCROLL_PX (2023,496) is the real")
    a.append(" * scrollmap+0xc650/+0xc654 offset, not a curve-fit.  (plc is captured")
    a.append(" * separately from dst, so this is non-tautological.)  Exercised by")
    a.append(" * tests/test_worldsim_obj.c. See findings/ingame-sim-objects.md §pm65. */")
    a.append("#ifndef OPENMARE_CREATURE_ANCHOR_CHECK_H")
    a.append("#define OPENMARE_CREATURE_ANCHOR_CHECK_H")
    a.append(f"#define CREANCHOR_SCROLL_PX_X {SCROLL_PX_X}")
    a.append(f"#define CREANCHOR_SCROLL_PX_Y {SCROLL_PX_Y}")
    a.append("typedef struct { int plc_x, plc_y, ox, oy, exp_dx, exp_dy; } "
             "creanchor_check_t;")
    a.append(f"#define CREANCHOR_CHECK_COUNT {len(cre_checks)}")
    a.append("static const creanchor_check_t CREANCHOR_CHECK[CREANCHOR_CHECK_COUNT] = {")
    for px, py, ox, oy, dx, dy in cre_checks:
        a.append(f"    {{ {px}, {py}, {ox}, {oy}, {dx}, {dy} }},")
    a.append("};")
    a.append("#endif")
    Path(args.check_cre).write_text("\n".join(a) + "\n")

    print(f"baked {len(entries)} entries ({n_cell} building cells + {n_raw} raw) + "
          f"{n_pre} shadow pre-pass + {n_terr} terrain overlay / {len(tex_list)} "
          f"textures → {args.out}", file=sys.stderr)
    print(f"wrote {len(checks)} building-cell + {len(cre_checks)} creature-anchor "
          f"parity checks → {args.check}, {args.check_cre}", file=sys.stderr)
    print(f"object-layer scroll origin SCROLL_PX = ({SCROLL_PX_X},{SCROLL_PX_Y})",
          file=sys.stderr)
    return 0


if __name__ == "__main__":
    sys.exit(main())
