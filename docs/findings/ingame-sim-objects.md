# In-game SIM-OBJECT render layer (M3) — buildings / city wall / warehouses

Covers `Patrician3.exe` (ImageBase `0x00400000`). Resolves the long-deferred
*"the houses/ships/NPCs are a separate object renderer, a later milestone
(M3+)"* hand-wave (`findings/save-load.md` §pm26) into a fully-mapped
architecture + live ground truth.

> **Status:** architecture cracked + confirmed live (pm58); the **world-build
> creation chain RESOLVED** (pm59); the **creation funnel + the `+0x3fc`
> id↔object registrar RESOLVED**, with the full per-class category map (pm60 —
> see §"The creation funnel + the `+0x3fc` registrar"); the **`.lcr` sprite
> format + the runtime `anim` object RESOLVED** (pm61 — parser `creature_loader_load@0x558770`
> cross-validated against 287 assets + the leaf blit; see §"The `.lcr` format +
> the `anim` object"). The `c310`/`+0x3fc` system is fully RE'd — **but see the
> 2026-06-19 (pm62) CORRECTION below: it is the CREATURE/NPC/ship system, NOT the
> buildings.** **First M3 pixels landed** (pm62): the in-game object layer
> (buildings + creatures) now renders in the port via a captured-snapshot replay.
> **pm63 (2026-06-19): the `+0xc634` walker direction is WRONG — see the pm63
> correction immediately below. The buildings are `c30c` (layer-1) TILES drawn by
> the object pass `town_view_draw_objects@0x591440`, sourced from `stadtplatz00.tow`.**
> **pm64 (2026-06-19): the building TILE-DESCRIPTOR MAP is RESOLVED** via
> leaf↔cell correlation — `tile_id → {aim, key, frames[sub]={src_x,src_y,w,h,flip}}`
> for 73 tiles / 207 frames, validated 280/280 (predicted dst == retail dst, 0
> mismatch). The render transform is pinned: a building cell blits at
> `dst = (sx [+w if flip], sy − h + 11)`. See §pm64 immediately below.
> **pm65 (2026-06-19): the object layer is now SCROLL-DRIVEN by one camera** —
> the raw creature/decoration blits are re-expressed as WORLD anchors (captured
> dst + the object-layer scroll origin `SCROLL_PX = (2023, 496)` =
> `scrollmap+0xc650/+0xc654`), retiring the last baked-absolute coordinates.
> Pixel-neutral (120/120 raw reconstruct; render `dst = wx − SCROLL_PX`). The
> scroll origin is confirmed four independent ways; the creatures' own `plc_x/y`
> reproduce every dst (host test 64/64). See §pm65 immediately below.
> **pm66 (2026-06-19): the SHADOWS now render** (446 tree/building/creature ground
> shadows, deferred since pm62). The "soft-alpha → quirk #22 → defer" bucketing
> was a **misdiagnosis**: the shadow textures are **8-bit palettized** object-pass
> sprites retail draws with the SAME `SetConstantColor(0x64ffffff)` +
> `sgl_DrawBitmapRect` as the buildings, NOT the 32-bit-RGBA C2DAnimation alpha
> wall (quirk #22). Fix = one line (un-skip the shadow call-sites in the distiller;
> they replay as ordinary raw blits with the captured constant color). In-shadow
> meanabs 17.7→11.2 vs retail. See §pm66 immediately below.

## ✅ RESOLVED (pm66, 2026-06-19) — the shadows render via the ordinary object-pass blit (8-bit palettized, NOT the quirk-#22 alpha wall)

The object pass's **446 shadow blits** — tree-cast ground shadows
(`Laubbaum*_Schatten`/`Nadelbaum*_Schatten`), building/wall/dock shadows
(`Schatten_Mauer2`/`Schatten_Steg`/`Schatten_KranLinks`/…) and creature shadows
(`_X_*_shd`) — were deferred since pm62 as "soft-alpha, blocked on the quirk #22
alpha wall." That was a **misdiagnosis on two counts**, both settled by a live
texel dump (a temp port hook that `sgl_LockTexture`s each loaded shadow texture
and histograms the bytes):

1. **The shadow textures are 8-bit PALETTIZED, not 32-bit RGBA.** The lock returns
   `stride ≈ width` (1 byte/pixel). The byte is a **palette index**: most shadows
   are a hard 0/1 mask (`Schatten_Mauer2`, the `Laubbaum*`, `_X_markt_shd`,
   `_X_Kraier_Schatten`, …); a few are anti-aliased coverage (`Nadelbaum01/03`
   bytes 24..215; `_X_reiche_mann_1` up to 255). A CPU compositor that assumes
   32-bpp (the natural first attempt, `sgl_blit_alpha_const`) **bails** on these —
   so it drew *nothing*. The earlier "renders but too light" reading was an
   artifact of mis-reading 4 palette bytes as one ARGB texel; the real symptom was
   *no shadow at all*.
2. **They are NOT the quirk #22 alpha wall.** Quirk #22 is the **32-bit-RGBA**
   blend the EXE-exposed `sgl_DrawBitmapRect` can't reach (the cursor / toolbar
   glyphs / detail lip — C2DAnimation-internal; resolved by the CPU
   `sgl_blit_alpha`). The shadows are **ordinary object-pass blits**: retail draws
   each one with the *same* `SetConstantColor(0x64ffffff)` (a ~39 %-alpha,
   white-tinted constant color) + `sgl_DrawBitmapRect` it uses for the buildings —
   captured verbatim in the leaf trace (`color=0x64ffffff key=0xffff00ff` for all
   446). The port already reproduces that exact call for the buildings (verified
   1:1), so on the **same DLL** with the **same palettized texture** the SGL
   reproduces retail's shadow blend **bit-for-bit**. The shadows just needed to
   **stop being skipped**.

### The fix (one line) + validation

`tools/distill_simobj_snapshot.py`: drop `0x551ffb`/`0x5595d7` from `SKIP_SITES`
so they bake as ordinary **raw blits** (kind 0) carrying their captured constant
color `0x64ffffff`, world-anchored like the creatures (pm65), in capture/painter
order. Re-distill → `src/worldsim_snapshot_data.h` (846 entries: 280 cells + 566
raw, +446 shadows / +62 textures). **No `src/` code change** — the `sgl_DrawBitmapRect`
replay path already carries the constant color through `SetConstantColor`.

Studio `ingame-panel` label 5: **in-shadow port↔retail meanabs 17.7 → 11.2** (now
*below* the whole-frame 565 floor), **in-shadow luminance port 84.8 → 74.2 vs
retail 75.7** (was 9 too light → within 1.5). Headline frame floor **gt8 587k →
565k**, steady-state **meanabs ~12.9 → ~11.0**. Visual A/B (tree-cast ground
shadow, dock/wall shadows): the dark blobs present in retail and absent in the
port now match; residual diff is the global 565 grass noise only. Host suite
**154/154**, clean cross-build.

### Paint-order note (minor, deferred)

Retail draws the `0x551ffb` veg/structure shadows as an **early block**
(`i=2703..3128`, before the trees/buildings/creatures). The port draws its `.town`
trees (layer 1, `worldrender.c draw_objects`) *then* the snapshot, so a tree's
ground shadow paints **after** its tree (snapshot, line ~910). Visually fine —
shadows fall on open ground offset from the trunk, and the aggregate meanabs went
*down* — but a faithful pre-pass (draw the `0x551ffb` block before the layer-1
veg) would remove the last cross-layer order skew. Low urgency.

> 📍 **pm66 anchors:** shadow call-sites `0x551ffb` (veg/structure, 358) /
> `0x5595d7` (creature, 88) — both `color=0x64ffffff`, `key=0xffff00ff`,
> palettized (lock `stride≈width`, 1 byte/pixel). Fix: `SKIP_SITES` in
> `tools/distill_simobj_snapshot.py`. Inputs unchanged (leaf
> `runs/m3-snapshot/sim_obj_leaf.jsonl`). The "soft-alpha defer" of pm62's census
> table is retired for the object-pass shadows (the *panel-widget* alpha note,
> quirk #22 / `sgl_blit_alpha`, still stands for the C2DAnimation widgets).

## ✅ RESOLVED (pm65, 2026-06-19) — the object layer is scroll-driven by one camera (world-anchored raw blits; the scroll origin nailed)

pm64's "next piece" was the combined buildings+creatures depth-sort so the object
layer could scroll as a unit. That depth-sort is already preserved (the snapshot
is one capture-ordered list — §pm64), so the *only* remaining baked-absolute data
was the **raw creature/decoration blit coordinates**. pm65 retires them: every raw
blit is re-expressed as a **WORLD anchor** and the render subtracts a single
**object-layer scroll origin**, so buildings (grid cells) and creatures (world
anchors) now scroll under **one camera**. Pixel-neutral; no new capture needed —
the existing `--sim-obj-trace` leaf data already carried the proof.

### The scroll origin `SCROLL_PX = (2023, 496)` — `scrollmap+0xc650/+0xc654`

The engine subtracts a screen-space scroll offset from every object-pass blit
(pm60 leaf disasm: `dst = iso(cell) + frame.off + plc − scrollmap[+0xc650/4]`).
That offset is `SCROLL_PX = (2023, 496)`, established **four independent ways**:

1. **Least-squares fit** of the 64 creature leaves (`ret 0x559516`, which carry the
   object's own fine origin `plc_x/plc_y` + frame offset `fr.ox/oy`):
   `screen_anchor = plc − (2023, 496)` with residual **~1e-10** (an exact integer
   relation, not a fit).
2. **Algebra from the building scroll** (row 48 / col 59): `SCROLL_PX_X =
   col·TILE_W + HALF_W = 59·34 + 17 = 2023`; `SCROLL_PX_Y = row·HALF_H − 32 =
   48·11 − 32 = 496`.
3. **Live `dumpScrollmapGeom`** (`runs/m3-c30c`): `origin_x = 2023` (exact),
   `origin_y = 538`. ⚠ **`origin_y` (538) = `SCROLL_PX_Y` (496) + `VP_Y` (42)** —
   the geom origin sits at the world frame; the dst-consistent scroll sits `VP_Y`
   below it (because the building `sy = VP_Y + (row−scroll_row)·HALF_H` bakes the
   42 in). **Use 496 for the dst formula, not 538.** (The X has no such offset —
   `vp_x = 0`.)
4. **Forward reproduction** — `dst = plc − SCROLL_PX + frame_off` reproduces all
   **64/64** creature dst exactly (host test `test_worldsim_obj.c`, the
   non-tautological pin: `plc` is captured independently of `dst`).

### One camera for buildings + creatures

A building cell `(row, col)` has world anchor `(col·34 + (row&1?17:0), row·11 +
10)`; with `SCROLL_PX = (2023, 496)` this reproduces the §pm64 building `sx/sy`
formula **exactly** (`sx = wx − 2023`, `sy = wy − 496`). So both classes are now
linear in one camera: **+1 col scroll ⇒ −34 px, +1 row scroll ⇒ −11 px** for
buildings *and* creatures. The `(row&1)` x-wobble is a per-cell property (the
cell's own row), not a scroll term, so a uniform scroll shifts every object the
same. This is the scroll-robust foundation; the port doesn't pan yet, but the
object layer is no longer pinned to the screen.

### Pixel-neutral + what is (not) faithful yet

`tools/distill_simobj_snapshot.py` now bakes each raw blit as `wx,wy = dst +
SCROLL_PX`; `src/worldsim_snapshot.c` renders `dst = wx − SCROLL_PX`. Same
constants both sides ⇒ **bit-identical** to the verified pm64 frame (120/120 raw
reconstruct to the captured dst; host suite 154/154). The 120 raw blits span all
the object-pass animated classes — creatures/NPCs (64, the `plc`-bearing
`0x559516`), ships (`0x56b96a`), fish (`0x569333`), birds (`0x563cf7`), the archer
(`0x55e1f9`), structure decorations (`0x585636` Werft/Arsenal/Badhaus), and the 5
`Animationen_Seekarte/WellenblitzTP` sea-sparkle markers (`0x598ce5`, mostly
off-screen). **Still frozen, not simulated:** the creature *positions* are the
captured INGAME@339 snapshot — making them live needs the `c310` grid + the
composite-object model + animation (the full faithful creature port, future M3).
World-anchoring only makes the frozen layer scroll-coherent. Soft-alpha shadows
(quirk #22) stay excluded.

> 📍 **pm65 anchors:** scroll origin `SCROLL_PX = (SCROLL_COL·34+17, SCROLL_ROW·11−32)
> = (2023, 496)` = live `scrollmap+0xc650/+0xc654` (`dumpScrollmapGeom origin_x`,
> and `origin_y − VP_Y`). Tooling: `tools/distill_simobj_snapshot.py` (emits
> `SNAP_SCROLL_PX_X/Y` + world-anchored `wx,wy` + `tests/creature_anchor_check.h`);
> render `src/worldsim_snapshot.c`; host pin `tests/test_worldsim_obj.c`
> (`test_creature_anchor`, 64/64). Inputs unchanged: leaf
> `runs/m3-snapshot/sim_obj_leaf.jsonl`, grid `runs/m3-c30c/c30c_grid.bin`.

## ✅ RESOLVED (pm64, 2026-06-19) — the building tile-descriptor map, via leaf↔cell correlation (no `+0x98` capture)

pm63's "Next session #1" is **done**: every in-game C30C *building* tile now has a
recovered descriptor `tile_id → {aim, colorkey, per-sub frame records}`, built by
correlating the captured leaf blits to the live `c30c` grid — **no `+0x98`-table
capture needed**. Tool: `tools/distill_building_tiles.py` → `src/worldsim_objtiles_data.h`
(`OBJTILE[tile_id]` dense + `OBJFRAME[]`); self-validating.

### The render transform (pinned + verified 280/280)

A building cell `(row, col, tile, sub)` renders through the **same iso transform
the port's `draw_objects` uses** (live-measured town-0 framing, scroll row 48 /
col 59), with **one building-class adjustment** vs the `.let` veg tiles:

```
par    = row & 1
sx     = −17 + (col−59)·34 + (par ? 17 : 0)        ; cell screen anchor (== draw_objects)
sy     = 42 + (row−48)·11
frame  = OBJTILE[tile].frame[sub]                   ; {src_x, src_y, w, h, flip}
dst_x  = sx + (flip ? w : 0)                        ; flip = the wide right-strip
dst_y  = sy − h + 11                                ; ⚠ buildings anchor +HALF_H (11) BELOW
sgl_DrawBitmapRect(src_x, src_y, dst_x, dst_y, w, h)
```

The **`+11` (one half-row) lower anchor** is the only difference from the verified
veg `blit_cell` (`dst_y = sy − h`): the `.let` trees/bushes anchor at the cell
top, the `module_stadtkarte` building blit (`sprite_building_draw@0x552c90`/`sprite_def_draw@0x551c80`) anchors
one half-row down. Brute-forcing the anchor offset over the leaf trace landed
`base_y = dy + h − 11` with **202/202 on-grid hits, 0 false**, and the **forward**
direction (cell → dst) then reproduces **every** matched blit exactly: **280/280
predicted dst == retail dst, 0 mismatch.** So a grid-driven render off these
descriptors is **pixel-identical** to the verified pm62 snapshot — but driven by
the real grid + real tile resolution + real transform.

### The correlation method

The leaf trace (`sim_obj_leaf.jsonl`, building call-sites
`{0x552d54, 0x551ce2, 0x585636, 0x584f71, 0x58456d, 0x58127d}`) carries every
building tile's `tex_name` + colorkey + **src rect = the frame** + dst rect. The
captured `c30c` grid carries the cells. Inverse-transform each leaf blit's dst → a
`c30c` cell (`row = 48 + (dy+h−11−42)/11`; `col` from `dx` on the half-tile grid,
trying `dx` then `dx−w` to resolve the flip), look up `(tile, sub)`, accumulate
`tile → sub → {aim, key, src, flip}`. **Result: 207 `(tile,sub)` frames, 0
inconsistent** (each pair maps to exactly one src+flip — a strong correctness
signal). The `flip` is per-`(tile,sub)` consistent (202 no-flip + 78 flip).

### What the tiles are (the high-id mystery, solved)

The recovered names confirm the `c30c` building set: walls (`8bit_mauer2`, tiles
957–971), city gates (`8bit_stadttor_links/mitte/rechts`, `mauerendeno`), corner
towers (`8bit_eckturm3`, `8bit_geschuetzturm`), the town hall (`8bit_rathaus`, 9
subs), the shipyard (`8bitkomplettwerft`, 9 subs), `arsenal`/`badhaus`/`gilde`/
`stadtkontor`/`darlehensgeber`, the house classes
(`8bitkomplett_armenhauss/mittelstands/reichs`), the crane (`kranlinks`),
warehouses (`lager1/2`), docks (`steg*`), `statue_luebeck`, market goods
(`gemuese`/`stoffe`/`wurst`/`huehner`/`saecke`), `deko1..11`. The **high-id tiles
924..1018** (not in `iso/let/`) are exactly these `8bitkomplett_*`/`8bit_mauer*`
walls+landmarks — 40 of the 95 the overlay references are now captured.

### Coverage + the off-screen gap (a future, scroll-driven capture)

The single INGAME frame captures only the **viewport-visible** buildings, so only
**40 of the 95** high-id overlay tiles get a descriptor (the other 55 belong to
off-screen cells, **clipped anyway** at this framing — so the current viewport is
fully covered). Scrolling the port (a future M3 piece) needs either a multi-scroll
capture or the `+0x98` per-class sprite walk for the remaining tiles. The 162
low-id overlay cells (`tile ≤ 923`) are `iso/let` tiles the port already parses,
but render with the **building** anchor (`+11`) + flip, not the veg anchor — so
the overlay path must use the captured (building-class) descriptors uniformly, not
`g_tiles`, to avoid an 11px shift.

### The 23 unmatched are animated sub-decorations, not grid tiles

23 building-site blits don't land on a `c30c` cell: the Werft seagulls
(`Werft_Moewen_Flug`/`Moewe_aufTor`), `Badhaus_Wasser`, `Arsenal_Soldat`,
`Flagge`, `RepWerft_Kran`, one off-grid `geschuetzturm` top. These are **animated
sub-object decorations** attached to structures (off the half-tile grid),
rendered by the creature/sub-animation system — not C30C tiles. They stay in the
captured-blit snapshot with the creatures.

### The render-port blocker — painter order needs the COMBINED depth-sort

A grid-driven building pass can't simply *replace* the building portion of the
snapshot, because retail draws the object pass (buildings **and** creatures)
**depth-interleaved** (grid-walk + a depth-sorted flush), and that order is not
reproducible by a clean split:

- **Building-then-creature split** floats NPCs in front of buildings: **34/97
  creatures are occluded by a later building** in capture order (21 of them >50%
  occluded — market vendors / men-with-carts / women / children standing partly
  behind buildings). Drawing all buildings first un-hides them — a visible regression.
- A uniform **ground-contact (`dy+h`) y-sort** is worse (40 overlapping pairs
  flip): retail's order is the grid-walk+flush, not a global y-sort.

So a faithful snapshot **replacement** (dropping the creature raw-blits) needs
buildings + creatures gridded and **depth-sorted together** (the c310 creature
grid must land too — pm62). Until then, the buildings are wired grid-driven
*preserving capture order* (a heterogeneous ordered list: building = cell-ref,
creature = raw blit — `src/worldsim_snapshot.c`, the pure transform in
`src/worldsim_obj.h`), the pixel-neutral, scroll-ready foundation.

**Landed + verified (pm64).** The grid-driven render replaced the baked building
blits. Confirmed bit-identical: host test `tests/test_worldsim_obj.c` (153/153)
pins the transform reproducing all 280 retail dst, and a studio A/B (rebuilt the
old render code, captured, diffed) shows **0 px differ across all 24 frames** —
the port is deterministic, so the grid-driven buildings are exactly the verified
pm62 pixels, now from the real grid. The descriptor map is the durable artifact;
the c310 creature grid (→ the combined depth-sort) is the next piece.

> 📍 **pm64 tooling:** `tools/distill_building_tiles.py` (`correlate()` reusable;
> building anchor `dst_y = sy − h + 11`, `dst_x = sx [+w if flip]`; transform
> constants scroll 48/59, `−17`/`34`/`11`, `OX=42`) → `src/worldsim_objtiles_data.h`.
> Inputs: leaf `runs/m3-snapshot/sim_obj_leaf.jsonl`, grid `runs/m3-c30c/c30c_grid.bin`,
> `tests/fixtures/town/0.town`. Validated: 280/280 forward dst, 0 inconsistent pairs.

## ⚠⚠ CORRECTION (pm63, 2026-06-19) — buildings are `c30c` TILES via the object pass, NOT a `+0xc634` walker; source is `stadtplatz00.tow`

pm62's "Next session #1" (port the `+0xc634` object-walker `town_view_draw_overlays@0x59a320`) is a
**dead end**, and its premise is wrong. Tracing the building render bottom-up +
a live grid capture overturns it cleanly:

1. **`+0xc634` holds only 2 objects, not the buildings.** `+0xc638` is a **u16
   count** (the walker `town_view_draw_overlays@0x59a320` reads `cmp word [esi+0xc638], bx`); the
   dword reads `0x00400002` = `{count 2, capacity 0x40}`. pm62 read it as an i32
   (`4194306`) and assumed a big building array. The walker draws those 2 objects
   only (a depth/special overlay; vtbls `0x676398`/`0x675620`). `+0xc634` is a
   `CArray<obj*>` (data `+0xc634`, u16 count `+0xc638`, u16 cap `+0xc63a`; append
   `town_view_add_overlay@0x59a260`, swap-remove `town_view_remove_overlay@0x59a2c0`, draw-walker `town_view_draw_overlays@0x59a320` — the
   walker is called from **one** site, `0x588a36`).

2. **The buildings/docks/structures are `c30c` (layer-1) TILES.** Every building
   blit's backtrace bottoms out at **`town_view_draw_objects@0x591440 @ 0x591596`** — the object
   pass's section-1 `c30c → +0x98[id] → vtable[0xc]` tile draw — *the same
   call-site as the trees and bushes the port already renders*. (The
   `0x558645 ← 0x59a3e7` frames pm62 read as "the walker" are **identical FUZZY-
   backtrace noise** across *every* leaf category — terrain, veg, building, dock —
   i.e. stale-stack artifacts, not a real frame.) Census-by-leaf
   (`runs/m3-snapshot/sim_obj_leaf.jsonl`, 3750 blits): all of `0x586693`
   (terrain), `0x583215`/`0x583198` (tree/bush), `0x552d54` (building
   `sprite_building_draw@0x552c90`), `0x551ce2` (dock `sprite_def_draw@0x551c80`), `0x585636` (structure) share
   the `0x591596` object-pass caller. The `c310`/`+0x3fc` creatures are a
   *separate* pass (leaf `0x559516`).

3. **The buildings are runtime-ADDED to `c30c`, sourced from `stadtplatz00.tow`.**
   The `.town` file's layer-1 has **2242** tile≠0 cells (veg only); the **live**
   `c30c` has **2815** (= +573 building/dock/structure tiles the world-build
   adds). Those **581 added cells coincide 1:1 (581/581) with the non-zero cells
   of `iso/towns/stadtplatz00.tow`** — the per-cell town-square TYPE grid the port
   already parses (`src/tow.c`). So building placement is **deterministic file
   data**, not random sim. *But* the `.tow`-type → `c30c`-tile mapping is
   **context-dependent** (e.g. `.tow` type 32 → 85 distinct `c30c` tile ids), i.e.
   the world-build "producer" (`town_view_enter_town@0x58a4f0` group drivers) is complex — the
   deferred "literal placement producer" of pm60.

### The faithful render path (revised — far simpler than a `+0xc634` walker)

The port already has the machinery: `draw_objects` (the `town_view_draw_objects@0x591440` object
pass), `blit_cell` (the per-cell tile blit, mirrors `sprite_tile_draw_ground@0x552900`/`sprite_building_draw@0x552c90`),
the iso world→screen transform, **and all 934 `iso/let/*.let` tile descriptors
(ids 1..923)** — *including* the building tiles `mauer1`=20/`mauer2`=192/
`kaimauer`=233/`kranlinks`=270/`arsenal`=865 (verified). The **only** gaps:

- **The 581 building `c30c` cells** the file lacks (the produced grid). Captured
  live (`runs/m3-c30c/c30c_grid.bin`, full `c30c` via the new `--`-less
  `dumpScrollmapObjects` binary dump → `c30c_grid` kind; same rng `0xC0FFEE` as
  the snapshot, so positions match). **Deferred-sim part** — bake as a captured
  overlay (the analog of the current snapshot, but at the grid level).
- **The high-id tiles.** The overlay references tile ids **178..1018**; ids
  924..1018 (the walls / big buildings, the high-count tiles) are **not** in
  `iso/let/` (port `g_max_tile`=923). These are loaded into the `+0x98` table at
  runtime ids beyond the `.let` range — **a `+0x98`-table capture is needed**
  (id → `.aim` + 8-byte frame records + colorkey) to feed the port's `g_tiles`.

**Getting the high-id tile descriptors (the snag pm63 hit).** The naïve "read
`+0x98[id]`" capture fails: `+0x98[id]` is the tile *object*; its sprite (the
`+0xc` handle / `+0x10` 8-byte frame table / `+0x2a` count) is a **sub-object
reached via `tile_obj->vtable[0x74]()`, and the getter is PER-CLASS** — for the
main building/dock class (vtbl `0x673d10`) it is a global sprite table
`0x6dfcc0` (stride 60) indexed by `tile_obj[+0x18]` (`sprite_house_get_def@0x54eac0`); for the
high-id wall class (vtbl `0x677288`) it is a fixed singleton `0x6e48c0`
(`sprite_lighthouse_get_def@0x583ca0`) whose huge frame table is indexed by the cell `sub`. So a
`+0x98` capture must resolve the sprite per class (invoke `vtable[0x74]` from
frida, or replicate each getter). **Cleaner alternative: leaf↔cell correlation.**
The leaf trace (`sim_obj_leaf.jsonl`, ret `0x552d54`/`0x551ce2`/…) already carries
every building tile's `tex_name` + src rect (= the frame) + colorkey + dst; the
`c30c` grid carries the cells (`tile`,`sub`,col,row). Inverse-transform each leaf
blit's dst → a `c30c` cell (the per-cell blit is bottom-anchored: `dst_y =
base_y - h`, `dst_x = base_x` [+w for the wide-sub flip]; the port's `blit_cell`
mirrors this), match to a building cell → `tile_id → {aim, frames[], key}`. This
needs no `+0x98` capture.

**Port plan (next session):** (a) build the `tile_id → {aim, frames, key}` map by
correlating `sim_obj_leaf.jsonl` ↔ the captured `c30c` grid (positions); (b)
distill `worldsim_overlay_data.h` = the 717 `c30c` cells `{idx, tile, sub, flags}`
+ the high-id tile descriptors; (c) load the captured tiles into `g_tiles[id]`,
merge the overlay into `layer[1]`, and let the existing `draw_objects` render them
— real grid + real tile resolution + real transform; (d) re-distill the leaf
snapshot to **creatures only** (`c310` leaves) to avoid double-draw; (e) validate
vs retail in the studio.

> 📍 **pm63 anchors:** object pass `town_view_draw_objects@0x591440` (building draw =
> section-1 `vtable[0xc]` @ `0x591593`/ret `0x591596`); per-cell tile blits
> `sprite_building_draw@0x552c90` (building, ret `0x552d54`) / `sprite_def_draw@0x551c80`
> (dock, ret `0x551ce2`) — both read an **8-byte** frame record `{src_x,src_y,w,h}`
> at `sprite[+0x10] + sub*8`, tex at `sprite[+0xc]`, dst = base ∓ frame offsets
> (the `.let` format `blit_cell` already mirrors). `+0xc634` list ops: append
> `town_view_add_overlay@0x59a260`, remove `town_view_remove_overlay@0x59a2c0`, walker `town_view_draw_overlays@0x59a320` (called @ `0x588a36`;
> per-frame order = walker → `[0x6e2d50]` list → object pass `town_view_draw_objects@0x591440`).
> Capture: live `c30c` → `c30c_grid.bin` (agent `dumpScrollmapObjects`, kind
> `c30c_grid`); source = `iso/towns/stadtplatz00.tow` (581/581 cell match).

## ⚠ CORRECTION (pm62, 2026-06-19) — `c310`/`+0x3fc` is the CREATURES, not the buildings; + FIRST M3 PIXELS

A live leaf-blit trace of the actual object-render pass (new tool `--sim-obj-trace`,
town 0 / INGAME@339, 1280×1024) **overturns the core pm58–61 assumption** that the
`c310`/`+0x3fc` object grid holds the buildings. It does **not** — every one of its
leaf draws is a **creature**: NPCs (`_X_arme_mann`, `reiche_frau`, `bettler`,
`kinder`…), animals (`katze`, `hund`, `rehbock`, `hase`), birds (`spatz`, `möwe`),
fish, **ships** (`kogge`/`kraier` — these are the multi-cell class `0x6758f8`, *not*
landmark buildings as pm58 guessed), and **market stalls** (`markt`). All via
`images\creatures/*.aim` through the `.lcr` anim leaves `creature_draw_sprite@0x559470` (0x559516) /
`creature_ship_draw@0x56b980` (0x56ba82). So the pm58–61 RE is **correct for the creature system**
but **mislabelled it "buildings".** The placement funnel / `.lcr` parser / `+0x3fc`
registrar all stand — they're the **creature/NPC** machinery.

**The actual buildings** (houses, city wall, docks, warehouses, market, town hall)
are a **separate renderer**: the in-game scrollmap draws via a `module_stadtkarte/`
tile system. Full call-site census (one INGAME frame, 3749 blits):

| call-site | n | pass / content | port? |
|-----------|--:|----------------|-------|
| `0x586693` | 2695 | terrain pass (`town_view_draw_terrain@0x590f30`): grass/water/**roads**/cliffs/flowers | ✅ port layer 0 |
| `0x583215` | 148 | object pass: **trees** (`laubbaum`/`nadelbaum`) | ✅ port layer 1 |
| `0x583198` | 58 | object pass: **bushes** (`busch1x1`) | ✅ port layer 1 |
| `0x551ffb` | 358 | object pass: **shadows** (`Schatten_*`) — soft-alpha | ✗ deferred (quirk #22) |
| `0x5595d7` | 88 | creature **shadows** (`_X_*_shd`) — soft-alpha | ✗ deferred |
| **`0x552d54`** | **141** | object pass: **BUILDINGS** — `8bit_mauer`/`rathaus`/`mittelstands`/`reichs` | ✗ **was missing** |
| **`0x551ce2`** | **129** | object pass: **docks/cranes/warehouses** — `8bit_steg`/`kranlinks` | ✗ **was missing** |
| `0x559516` | 64 | creature leaves: NPCs/market | ✗ was missing |
| `0x585636`/`84f71`/`58127d`/`58456d` | 33 | structures: `Werft`/`Arsenal`/`Badhaus`/`geschuetzturm`/`repwerft` | ✗ was missing |
| `0x563cf7`/`56b96a`/`56ba82`/`569333`/`55e1f9` | 28 | birds / ships / fish / archer | ✗ was missing |

**Render chains (backtrace-confirmed):**
- terrain ground: `town_view_draw_terrain@0x590f30` (terrain pass, ported as `draw_layer`) → `0x586693`.
- buildings/trees/docks: **`town_view_draw_objects@0x591440`** (object pass, ported as `draw_objects`)
  → `0x558645` → walker **`FUN_0059a3xx`** → tile blits (`0x552d54` etc.). The
  walker iterates an object array at **`scrollmap+0xc634`** (a SECOND object system,
  distinct from `c310`/`+0x3fc`), `vtable[0x20]`→type / `vtable[8]`→draw. The port's
  `draw_objects` only walks the `.town` layer-1 grid (trees/bushes), so it **misses
  the runtime buildings** added to `+0xc634` at world-build. *(The exact `+0xc634`
  layout — the `+0xc638` bound read needs the full walker analysis — is the next-
  session lead for the faithful port.)*
- creatures: `town_view_draw_objects@0x591440` → `creature_draw@0x558560`/`creature_ship_draw@0x56b980` → `creature_draw_sprite@0x559470`/leaf.

### First M3 pixels (pm62) — captured-snapshot replay

Exactly the **pm61 plan** ("first buildings off a captured town-0 object snapshot
baked as a static table"): `--sim-obj-trace` captures every object-pass leaf blit at
INGAME@339 (`tex_name` + colorkey + src rect + dst rect + tint), filtered by
call-site to the categories the port lacks (buildings/docks/structures/creatures/
ships — excluding terrain/trees/bushes it draws + soft-alpha shadows). The distiller
`tools/distill_simobj_snapshot.py` bakes them (400 blits / 93 textures) into
`src/worldsim_snapshot_data.h`; `src/worldsim_snapshot.c` replays them through the
port's SGL blit pair (same `ensure_tex` recipe as terrain), after the terrain + under
the chrome. **Result: the in-game city now renders, matching retail** (studio
`newgame-ingame` label 5; buildings white in the diff). Remaining gaps: building
shadows (soft-alpha, quirk #22), the water animation (pre-existing), the 565 floor.
This is the **same hardcoded-captured-sim-state pattern** as the top-bar money/date
strings + the minimap box (`worldrender.c`); the faithful `+0xc634` object-walker
port is the follow-up, validated against this snapshot.

> 📍 **pm62 tooling:** `--sim-obj-trace` (`tools/frida_capture.py` →
> `installSimObjTrace` in `tools/frida/openmare-agent.js`): leaf trace
> `creature_draw_sprite@0x559470`/`DrawBitmapRect` (region `[0x558000,0x56c000)`, widen for
> discovery) + `handle→.aim`/colorkey map (texture-load DLL exports) → `sim_obj_leaf.jsonl`.
> Building grid `scrollmap+0xc634` (count region `+0xc638`); walker `FUN_0059a3xx`.
> Distiller `tools/distill_simobj_snapshot.py`; runs `runs/m3-snapshot/`.

## The gap (visually confirmed)

At the self-replayed new-game `INGAME` frame (studio `newgame-ingame`, town 0 /
Lübeck, 1280×1024), the port renders terrain + water + roads + **vegetation**
(trees/bushes) + the docks/piers + the full static UI chrome — all matching
retail. **Absent:** the entire built city — **houses, the city wall, the dock
warehouses, market stalls/goods, and NPCs.** That absence is ~all of the
settled diff (meanabs ~23, 61 % of px differ by >8). The terrain/veg/chrome are
already 1:1 (`findings/verified-parity.md`); the sim-object layer is the dominant
remaining INGAME gap.

## Why the `.town` can't give it (recap + new confirmation)

`findings/save-load.md` §pm26 established the `.town` carries only two grids —
layer 0 = terrain (`scrollmap+0xc308`), layer 1 = vegetation/scenery
(`+0xc30c`) — with **no building sprite classes** in either. This session
re-confirms it from the *render side* and rules out the other files the port
already reads:

- **`.spawn` is not the buildings.** The town-0 `.spawn` has 61 `(a,b)` pairs;
  the live building set has **106 roots**. Only **13/106** roots coincide with a
  spawn pair under `(a,b)=(col,row)` (3/106 the other way) — i.e. no
  correspondence. `.spawn` is NPC/unit spawn points (its name), not placements.
- So building placement is **runtime sim state**, produced by the new-game
  orchestrator (`ui_new_game_on_frame@0x498760`) / per-town world-build, *not* deserialized from
  any file the M2 readers touch. The port has no offline source for it yet.

## The architecture — a per-cell object-id grid + an object table

The scrollmap (CLightningView, live object `g_town_view@0x6e51ac`) holds a **third
grid** beyond the two `.town` layers, plus an object table:

| field | what | town-0 live |
|-------|------|-------------|
| `+0xc308` | layer-0 terrain grid (`.town`) — `u16 tile`,`u8 sub`,`u8 tall` | 28 928 cells (full) |
| `+0xc30c` | layer-1 vegetation grid (`.town`) | 2 815 non-zero |
| **`+0xc310`** | **object-id grid** — 4-byte cells: `u16 obj_id @0`, `u8 sub @2` | **132 non-zero** |
| **`+0x3fc`** | **object table** — `obj_id → object*` | **108 distinct objects** |
| `+0xc6d4`/`+0xc6d0` | route/convoy marker list (ptr/count) — **not buildings** | **0** at fresh INGAME |
| `+0x520` | overlay-pass count | 9 |

`+0xc310` is allocated **zeroed** at world-load (`town_view_load_town_map@0x58eb30`,
`findings/save-load.md`) and populated at runtime by the world-build/sim. Each
non-zero cell names an object via `+0x3fc[obj_id]`; the `sub` byte (`@2`)
selects which **footprint cell** of a multi-cell object this is (so one object
spans several `c310` cells with the same `obj_id`, distinct `sub`).

**Hit-test confirms the read** — `creature_walker_cell_is_blocked@0x55d700` (object-at-cell query) does
exactly `obj = +0x3fc[ *(u16*)(c310 + cell*4) ]`, then walks a linked list
(`creature_next_in_cell@0x559970` = next), switching on the layer-0 tile's terrain-type
(`vtable[0x50]`, the `.let` param; `findings/save-load.md` §pm36).

## The objects are composite "creature" sprites (the `iso\lcr\` system)

`+0x3fc` entries are **not** tile sprites (the `+0x98` table). They are
animated-sprite objects from the **creature** path
(`CreaturePath = iso\lcr\`, loaded by `creature_table_add_class@0x568c40`; `findings/save-load.md`
§pm24 step 5), with a multi-level class hierarchy:

- ctor `creature_ship_ctor@0x56ad30` (+ sibling `creature_ship_dtor@0x56adb0`): base `creature_ctor@0x557a00` →
  `aim_shape_ctor@0x585a60` → installs `obj+0 = 0x675948…`, `obj+4 = vtable 0x6758f8`.
- Four classes observed in town 0, by vtable @ `obj+4`:

  | vtable | blit `vtable[+8]` | ids (live) | note |
  |--------|-------------------|------------|------|
  | `0x6758f8` | `creature_ship_draw@0x56b980` | 2,4,6 | multi-cell (4–5 footprint cells each); special class |
  | `0x6766f8` | `creature_draw@0x558560` | 42,44,46,48,49,50,52,56,57 | 2 cells each |
  | `0x6765c8` | `creature_draw@0x558560` | 29,30,31 | 2 cells each |
  | `0x6753e8` | `creature_draw@0x558560` | 75 + most singles | 1 cell |

  (`obj+0x16` carries the object's own id; the per-class semantics — which
  building type each class is — are **not yet resolved**, a next-session task.)

## The render path

Vtable-dispatched from the live screen's per-frame draw, **paired with** the
terrain pass:

- `town_view_draw_terrain@0x590f30` — terrain pass (layer 0 `c308`), ground + tall-terrain. **Ported**
  (`src/worldrender.c draw_layer`).
- `town_view_draw_objects@0x591440` — the **object pass**. Three sections over `c30c` (layer-1 veg,
  via the `+0x98` tile table — the port draws this as `draw_objects`) **and**
  `c310` (the object grid, via `+0x3fc`), then a depth-sorted flush. Per non-zero
  `c310` cell it calls:

  ```
  obj = +0x3fc[c310_cell.obj_id];
  obj->vtable[+8]( c310_cell.sub );           // creature_draw@0x558560 (most classes)
  ```

  `creature_draw@0x558560(sub)` → `obj->vtable[+0x4c](obj+8)` (a getter) → `creature_draw_sprite@0x559470`
  → **`creature_draw_next_in_cell@0x5599d0(sub)`**, which is **recursive**:

  ```
  sub_id = obj[+4][sub & 0xff];               // sub-part → another +0x3fc id
  if (sub_id) (+0x3fc[sub_id])->vtable[+8]();  // recurse into the sub-object
  ```

  So a building is a **composite of creature sub-objects**; the leaf draw
  bottoms out in `sgl_DrawBitmapRect` (the same SGL primitive the terrain uses).

- `+0xc6d4` marker list (lines 236-249 of `town_view_draw_objects@0x591440`): `sprite[tile]->vtable
  [+0x1c](x,y,0xb4ffffff)` — semi-transparent overlay markers, set by
  trade/caravan code (`ui_menu_build_roll_close@0x4791f0`/`0x47b3c0`/`0x522a00`/`0x5226c0`). Empty at
  fresh INGAME → **not the buildings.**

### The leaf blit + sprite source — the render-port blueprint (pm60)

Disassembled the composite draw to the leaf. The chain bottoms out in the
**same SGL `SetRenderSource → DrawBitmapRect` pair the terrain already uses**
(`src/worldrender.c`), so the blit machinery is already ported — the new work is
the **sprite source** (the per-class `anim` object) and the composite walk.

```
creature_draw@0x558560(sub)  [vtable+8, the per-object draw]:
    anim = this->vtable[0x4c](this+8)     ; per-class getter → the sprite/anim object
    creature_draw_sprite@0x559470(anim, this+8)            ; draw THIS object's current frame  (leaf)
    creature_draw_next_in_cell@0x5599d0(sub)                     ; recurse into the obj+4 sub-table

creature_draw_next_in_cell@0x5599d0(sub)  [the composite recursion]:
    e = this->[+4] + (sub & 0xff)*4       ; sub-table entry {u16 id @0, u8 sub @2}
    if (e.id) { o = (*(scrollmap+0x3fc))[e.id];  o->vtable[8](e) }   ; tail-recurse

creature_draw_sprite@0x559470(anim, plc)  [the LEAF — proven SGL machinery]:
    rot   = (plc[+0xc] * anim[+0x14] + 0x80) >> 8  & (anim[+0x14]-1)  ; orientation→rotation slot
    frame = anim[+0x18][rot] + plc[+0xd]*12         ; 12-byte frame record (src x/y/w/h @0/2/4/6, off x/y @8/0xa)
    sgl_SetRenderSource(anim[+0x34])                ; sgl_set_render_source@0x4bb9c0 → [0x6da8a8]  (the texture/source handle)
    dst_x = scrollmap->vtable[0x6c](…) + frame.off_x + plc[+6] - scrollmap[+0xc650]   ; world→screen X
    dst_y = scrollmap->vtable[0x70](…) + frame.off_y + plc[+0xa] - scrollmap[+0xc654]  ; world→screen Y
    sgl_DrawBitmapRect(frame.src_x, frame.src_y, dst_x, dst_y, frame.w, frame.h)       ; sgl_draw_bitmap_rect@0x4bb330 → [0x6daa28]
```

So a building renders as: **walk its `c310` cell → object → recurse the `obj+4`
sub-table → per leaf, look up the current animation frame in the class's `anim`
object and blit it** with the same SGL pair the terrain uses. `plc` (= `obj+8`)
carries the orientation (`+0xc`) + subframe (`+0xd`) + fine origin (`+6`/`+0xa`).

**The one remaining unknown = the `anim` sprite objects.** `this->vtable[0x4c]`
returns a per-class animation object whose `+0x14`=rotation count, `+0x18`=the
rotation→frame-record table, `+0x34`=the SGL source/texture handle. These are the
`iso\lcr\` **creature sprites** (loaded by `creature_table_add_class@0x568c40`, `CreaturePath`; pm58).
Resolving their on-disk format + load (→ how `+0x18`/`+0x34` get populated) is the
**next sub-increment** — the last piece before buildings can render. Everything
*structural* (the walk, the recursion, the coordinate transform, the SGL blit) is
now mapped to already-ported primitives.

#### `iso\lcr\` sprite-asset survey (pm60) — a close cousin of the ported `.let`

The building/creature sprites are **`iso\lcr\*.lcr`** (287 in `p2arch0_eng.cpr`:
`markt.lcr` = market, `arme_frau`/`arme_mann` = NPCs, `armbrust` = crossbowman, …),
loaded by the **same generic ISO loader `town_view_load_tiles@0x589360`** as the already-ported
`.let` tile sprites (`src/worldrender.c`). Extracted + byte-compared a `.lcr`
header against the ported `.let` layout:

| field | `.let` (ported) | `.lcr` (markt / armbrust) |
|-------|-----------------|---------------------------|
| `@0` magic u16 | `0x5200` | **`0x0600`** |
| `@8` colorkey u32 | `0xffff00ff` (magenta) | `0xffff00ff` (markt) / `0` (unit) |
| `@0x14/@0x18` dims | w/h | 8/8 (markt), 8/10 (armbrust) |
| `@0x1c/@0x20` subA/subB | rect-record counts | 0x201/0x6400, 0x401/0 |

So `.lcr` is **structurally a `.let` cousin** — same loader, same magenta-key
convention, same header skeleton — differing in the magic (`0x0600`) and the
richer per-**rotation/frame** sub-records (it animates; `.let` is static). The
port can therefore **adapt the existing `.let` parser** (`sprite_def_load@0x551000` →
`src/worldrender.c`) for `.lcr` rather than write a new one. **Open for the next
sub-increment:** (a) the `.lcr` sub-record/rotation-table format → how it
populates the runtime `anim` (`+0x14` rot count, `+0x18` frame table, `+0x34`
texture); (b) the **`type` → `.lcr` asset** mapping (which file each building
creature class loads — via the per-`type` ctor + `iso\lcr\files.lst`). Extract:
`tools/extract/cpr.py extract <cpr> -o <dir> --pattern '*.lcr'`.

## The `.lcr` format + the `anim` object — RESOLVED (pm61)

Both pm60 open items closed by disassembling the **`.lcr` parser `creature_loader_load@0x558770`**
and the **scene loader `town_view_load_tiles@0x589360`**, cross-validated against 287 extracted
`.lcr` headers and the leaf blit `creature_draw_sprite@0x559470`. The load entry is the creature's
`vtable[0x10]` = **`creature_poor_citizen_load@0x567c20`** (a thin wrapper: arc-opens the file, then calls
`creature_loader_load@0x558770` to parse it into the **`anim` sub-object at `creature+0x1c`** — the
0..0x7c creature carries the sprite/anim inline). The `.lcr` is a `.let` cousin
(same base shape: header → records → length-prefixed `.aim` path) but a **richer
animated** layout populating the `anim` at the offsets the blit reads
(`+0x14`/`+0x18`/`+0x34`).

### (b) The `type` → asset model: each `.lcr` self-declares its class

`town_view_load_tiles@0x589360`'s **second** loader loop (the first does `.let` tiles) iterates
`iso\lcr\files.lst` (a flat NUL-list of 287 filenames, no ids) and per file:

```
type = (read u32 @ .lcr+0x04)          ; lcr_file_read_type@0x558d00 = arc_Seek(+4); arc_Read(4)
obj  = creature_create@0x557d10(type)              ; THE factory — 37-case switch, malloc(0x7c)+ctor
       creature_table_add_class@0x568c40(obj)               ; append obj to the creature registry (CArray @ loader+8)
obj->vtable[0x10](filename)            ; = creature_loader_load@0x558770: parse the .lcr into obj
```

So **`type` is the `.lcr`'s own `@0x04` field** (== `anim+0x08`), and it is the
**same 0..36 component-class id** the placement factory `creature_create@0x557d10` switches on
(pm60). The 287 files are loaded into a load-order registry; each is one concrete
**sprite template**. Header survey (all 287, magic `0x0600`, 0 bad):

- `type@0x04 ∈ {0..36}` (35 used; 12, 33 absent). **`type 18` = 111 files, `type
  13` = 100 files** dominate (211/287) — the composite sub-part classes (pm60:
  `type 18` the common sub-component, `type 13` the multi-cell landmark parts);
  the rest are 1–7 files each.
- `rotcount@0x14 ∈ {1, 8, 16, 32}` — **always a power of two** (the blit masks
  `& (rotcount-1)`; a non-pow2 would corrupt the rotation index).
- `colorkey@0x08 ∈ {0, 0xff000000, 0xfffe02fe, 0xffff00ff, 0xffff01ff}` — magenta
  variants + black + none (`.let` was always `0xffff00ff`).

A placed building (composite of these) selects its template via the object's
`vtable[0x4c]` anim getter — that per-object selection is a **draw-chain** detail
(next increment), not part of the asset map.

### (a) The on-disk `.lcr` layout (→ the runtime `anim`)

Read by a single forward cursor; `creature_loader_load@0x558770` fills the `anim` object (`param_2`)
and `creature_texture_get@0x557bb0` loads `.aim` textures (path-keyed cache → `creature_texture_load@0x557c20` =
`sgl_LoadMemoryTexture`-equiv with the colorkey). Fixed header (`0x1d` bytes):

| off | type | → anim | meaning |
|----:|------|--------|---------|
| 0x00 | u16 | — | magic `0x0600` |
| 0x02 | u16 | — | unread (file-id/version; markt 7, armbrust 0x33) |
| 0x04 | u32 | `+0x08` | **`type`** (factory class; also read standalone by the loader) |
| 0x08 | u32 | (key) | colorkey for texture loads |
| 0x0c | u32 | `+0x04` | aux (markt 1) |
| 0x10 | u32 | `+0x0c` | aux (markt 0x50) |
| 0x14 | u32 | `+0x14` | **rotation count** (1/8/16/32) |
| 0x18 | u32 | `+0x10` | anim rate → `anim+0x10 = max(1, 1000/rate)` ms/frame |
| 0x1c | u8  | `+0x30` | **shadow-frames flag** (gates the `+0x24` arrays) |

Then the body (cursor continues at `0x1d`):

1. **Sub-parse** via the `anim`-class `vtable[+4]` = **`creature_loader_skip_class_data@0x558e90`**: read
   `u32 N`, then **skip `N` u32s** (cursor += `4 + N*4`) — the *same* "count then
   skip" idiom as the ported `.let` sub-parse `sprite_load_def_data@0x5512a0` (`parse_let`); markt
   N=2. (Shared across all creature classes — it's the `anim` member's vtable, not
   the per-creature one; the creature's own `vtable[1]` is unrelated cleanup.)
2. `u32 N0 → anim+0x28`; then `N0 × {u32,u32,u32}` → `anim+0x2c` (12-byte aux
   records; markt N0=4).
3. `u32 Lshadow`; **if non-zero** the sprite has a shadow → alloc `anim+0x1c`
   (rotcount ptrs) and `creature_texture_get@0x557bb0(cursor → anim+0x38, key)` (the **shadow**
   `.aim`, e.g. `_X_markt_shd_TP_8.aim`); cursor += Lshadow.
4. **Per-rotation loop** `r = 0 .. rotcount-1`:
   - `u32 framecount → anim+0x20[r]`; `anim+0x18[r] = malloc(framecount*12)`
     (+ `anim+0x1c[r]` if shadow, `anim+0x24[r]` if flag).
   - **Per frame** `f`: `u32 ax, u32 ay` (anchor); *[if shadow]* 6 u32 →
     `anim+0x1c[r][f]`; *[if flag]* `u32 K` + `K×{x1,y1,x2,y2}` → `anim+0x24[r][f]`
     sub-anim; then the **main** record `{x1,y1,x2,y2}` →
     `anim+0x18[r][f]` as the 12-byte `{src_x=x1, src_y=y1, w=x2-x1+1,
     h=y2-y1+1, off_x=x1-ax, off_y=y1-ay}`.
5. `u32 Lmain`; `creature_texture_get@0x557bb0(cursor → anim+0x34, key)` (the **main** `.aim`, e.g.
   `_X_markt_tp_8.aim`); cursor += Lmain.
6. `u32 M`; `M ×` the `anim`-class `vtable[+8]` = **`creature_loader_skip_overlays@0x558eb0`** (same
   read-`N`-then-`N×`-recurse shape) — trailing attached/child sprites (markt M=0).

The **12-byte frame record is byte-identical to what the blit reads** (`creature_draw_sprite@0x559470`:
`puVar1[0..5] = {src_x@0, src_y@2, w@4, h@6, off_x@8, off_y@0xa}`,
`rot = (plc[+0xc]*rotcount + 0x80)>>8 & (rotcount-1)`, `frame = anim+0x18[rot] +
plc[+0xd]*12`, source = `anim+0x34`). So parser and blit are two ends of one
contract — confirmed independently.

### Port plan (first increment, deferring animation)

`src/worldrender.c`'s `parse_let`/`ensure_tex`/`blit_cell` are the template. A
`parse_lcr` reads the header + per-rotation main records (steps 1–5, **skipping**
the shadow/flag/sub-anim arrays by advancing the cursor — render frame 0 of
rotation `rot` only) into a creature-`anim` mirror, loads `anim+0x34` via the
existing texture recipe (colorkey from `@0x08`), and a `blit_anim(anim, orient,
sub)` reuses the terrain `sgl_SetRenderSource → sgl_DrawBitmapRect` pair. Drive
it from a ported object pass over the live/captured `c310`+`+0x3fc` (the
composite walk `creature_draw@0x558560`/`creature_draw_next_in_cell@0x5599d0`). Static buildings (rotcount-driven
orientation, subframe 0) come first; idle animation (`anim+0x10` timing) later.

> 📍 **`.lcr`:** load wrapper `creature_poor_citizen_load@0x567c20` (creature `vtable[0x10]`,
> arc-opens) → parser `creature_loader_load@0x558770` (magic `0x0600`, fills the `anim`
> at `creature+0x1c`); `anim`-class sub-parses `vtable[1]`=`creature_loader_skip_class_data@0x558e90` @
> 0x558e90 / `vtable[2]`=`creature_loader_skip_overlays@0x558eb0` (both "read N, skip/recurse N",
> the `.let` idiom; `anim` ctor `creature_loader_ctor@0x558750` sets vtable 0x674b44);
> type-read `lcr_file_read_type@0x558d00` (`@0x04`); scene loader
> `town_view_load_tiles@0x589360` (2nd loop = creatures); texture cache `creature_texture_get@0x557bb0` @
> 0x557bb0 → `creature_texture_load@0x557c20`; factory `creature_create@0x557d10`. anim:
> `+0x08` type, `+0x10` ms/frame, `+0x14` rotcount, `+0x18` frame-table[rot]
> (12-byte recs), `+0x20` per-rot framecount, `+0x24` flag-anim, `+0x1c`/`+0x38`
> shadow, `+0x34` main texture. Assets: `iso\lcr\*.lcr` (287) + `iso\lcr\files.lst`.

## The placement writer chain (faithful-route launch point)

Traced the *writers* of `c310`/`+0x3fc` (most `c310`-referencing functions are
readers — render passes, hit-tests; the writers are a short chain):

- **`town_view_occupy_cell@0x5934e0(scrollmap /*ecx*/, &col, &row, &id, &sub)`** — the
  **placement primitive** (`__thiscall`, `ret 0x10`): `c310[grid_w·row + col] =
  {u16 id @0, u8 sub @2}`; if the cell is already occupied it **merges** via
  `creature_cell_insert@0x559a50` (so several objects can share a cell — a linked list, walked by
  `creature_next_in_cell@0x559970`). Removal: `town_view_vacate_cell@0x593540` → `creature_cell_remove@0x559bb0`. Buildability/blocked
  query: `town_view_cell_is_blocked@0x593580` (terrain-type + occupancy). **Arg order
  `(&col, &row, …)` byte-verified** (write-trace below): the multiplied stack arg
  (`[esp+8]`) is the row, the added one (`[esp+4]`) is the col; `scrollmap` is
  `ecx` (== `g_town_view@0x6e51ac`).
- **`creature_stamp_footprint@0x559810(footprint_template, placement_desc)`** — the **footprint
  stamp** (`__cdecl`, bare `ret`). **CORRECTION (pm59):** the earlier
  `(scrollmap, obj)` signature was wrong. Arg0 is a **footprint-template object**
  (class vtable `0x674b5c` at `obj+0`; `obj+0x24` = the per-cell offset table,
  `obj+0x14` = the rotation count, here 8); arg1 is a **placement descriptor**
  (origin in fine/sub-tile coords at `+6`/`+0xa`, orientation indices at
  `+0xc`/`+0xd`). It walks the template's cells and calls `town_view_occupy_cell@0x5934e0` once per
  cell with the scrollmap fetched from the global `g_town_view@0x6e51ac` — the source of
  the multi-cell `sub`-indexed footprints (1–5 cells; see below).
- **Callers of `creature_stamp_footprint@0x559810`** = per-creature-class **add-to-map** methods in
  the `0x56xxxx`–`0x57xxxx` creature region. The five that fire during the
  new-game world-build are pinned by the write-trace below.

**RESOLVED (pm59) — see §"The world-build creation chain" below.** A live
placement write-trace (`--sim-write-trace`) hooking both primitives during the
world-load burst confirmed the full creation chain (root = `ui_new_game_on_frame@0x498760`, the
new-game orchestrator), cross-validated against the live grid census. The two
*still-open* pieces are the placement **data source** (what the orchestrator
iterates to pick each building's template + origin) and the `+0x3fc`
id↔render-object registrar.

## The world-build creation chain — RESOLVED (write-trace, pm59)

Added a live **placement write-trace** (`frida_capture.py --sim-write-trace`,
agent `installSimWriteTrace`): hooks both placement primitives, and per call
emits the args + the EXE-side FUZZY backtrace (Ghidra VAs) → `sim_write_trace.jsonl`,
then a de-duped creator-chain summary on the first INGAME edge (the build is
done by then). Run: `runs/m3-write-trace/` (replay `new_game.seg.jsonl` → INGAME@339).

**All 267 placement calls fire in one burst at engine frame 337** (120 ×
`creature_stamp_footprint@0x559810` per-object stamps + 147 × `town_view_occupy_cell@0x5934e0` per-cell writes),
i.e. the world-load burst (`findings/save-load.md` frames 336-337), producing
the live grid the dump reads (132 cells / 108 objects).

### The chain (root → leaf), 100 % of placements

```
main_loop_body@0x4b8a40  main loop                         (ret 0x4b8b1d, 79–100% of calls)
  └─ FUN_0049a8xx  new-game command handler      (ret 0x49a96b, 100%)
       └─ ui_new_game_on_frame@0x498760  NEW-GAME ORCHESTRATOR     (ret 0x499923, 100%; size 4607 → [0x498760,0x499d5f])
            └─ … per-class add-to-map method (5 distinct call sites) …
                 └─ creature_stamp_footprint@0x559810(template, desc)  footprint stamp
                      └─ town_view_occupy_cell@0x5934e0(&col,&row,&id,&sub)  per-cell write
```

`0x499923` lands **inside** `ui_new_game_on_frame@0x498760` (the M2-predicted new-game driver,
`findings/save-load.md` §M2 orchestrators) in **every** backtrace, and
`0x49a96b` in its direct caller, itself called from the main loop — so the
**new-game orchestrator is unambiguously the city builder**. (For a *load-save*,
the sibling driver `ui_load_start_game@0x4335b0` is the expected root; not yet trace-confirmed.)

### The five add-to-map call sites (per-object stamp `bt[0]`)

| call-site (ret VA) | calls | object pointers | notes |
|--------------------|------:|-----------------|-------|
| `0x5597a4` (in `creature_add_to_map@0x559790`, 128 B standalone placer) | **79** | one **singleton** `0x6e2350` (static data) | the bulk placer — most buildings |
| `0x57e765` | 20 | heap, distinct | sibling class method (see template below) |
| `0x57c165` | 10 | heap, distinct | "" |
| `0x572293` | 10 | heap, distinct | "" |
| `0x56e693` |  1 | heap | "" |

The four `0x57xxxx`/`0x56xxxx` sites are **byte-identical** code — the same
add-to-map method compiled into sibling creature classes:

```
lea …; push args; call creature_get_screen_rects@0x559260      ; build the placement descriptor (arg1)
mov ecx,[0x6e51ac]                        ; scrollmap
… push; call town_view_invalidate_screen_rect@0x59b5b0 (×1–2)          ; cell query/validate (reads scrollmap +0x14/+0x18/+0x2c/+0x30 geometry)
push esi; push edi; call creature_stamp_footprint@0x559810     ; stamp the footprint
```

So **`creature_get_screen_rects@0x559260` = build placement descriptor**, **`town_view_invalidate_screen_rect@0x59b5b0` = the
buildable/occupancy cell query** (104 B; reads the scrollmap viewport+grid
geometry), **`creature_stamp_footprint@0x559810` = stamp**. The bulk placer `creature_add_to_map@0x559790` drives
the same stamp via a shared singleton template object.

### Footprints + ids (per-cell `place` records)

- **30 distinct footprint templates** stamped (obj pointers on the 120 stamps).
- Footprint sizes by written `id`: `id 2,4` → 5 cells (`sub 0..4`); `id 6` → 4;
  `id 29/30/31/42/44/46/48/…` → 2 cells (`sub 0,1`); singles (`id 28,32-41,43,…`)
  → 1 cell (`sub 0`). Matches the pm58 class table (multi-cell 0x6758f8 vs
  2-cell vs 1-cell). **`sub` is the footprint-cell index; the cell `id` is a
  property of the template** (read from its `+0x24` cell table, not a separate
  arg).

### Per-class → object-id band (the "per-object type" map)

Correlating each `place` record's written `id` with its add-to-map caller (the
`bt[1]` stamp-caller) shows the five placers own **disjoint, contiguous id
bands** — i.e. they partition the `+0x3fc` object-id space into categories:

| placer (add-to-map) | cells | object-id band |
|---------------------|------:|----------------|
| `creature_add_to_map@0x559790` (bulk) | 94 | `2,4,6` (the multi-cell landmarks) + `69–132` (single-cell tail) |
| sibling-A `0x57e765` | 29 | `38–57` |
| sibling-B `0x57c165` | 13 | `28–37` |
| sibling-C `0x572293` | 10 | `59–68` |
| sibling-D `0x56e693` |  1 | `58` |

The union `{2,4,6} ∪ {28–132}` = **108 ids** — exactly the dump's 108 distinct
objects, each mapped to one placer category. So `obj_id` is banded by category,
and each creature class owns one band; the bulk placer carries the landmark
buildings (2/4/6) plus the long single-cell tail. (The category *labels* — which
band is houses vs. wall vs. warehouses — await the `+0x3fc` render-object
resolution, open-item 2.)

### Cross-validation vs the live grid census

The first `place` record `{col 24, row 44, id 2, sub 4}` (cell `128·44+24 =
5656`) equals the dump's grid cell `{r 44, c 24, id 2, sub 4}` exactly — and
every other sampled cell lines up. This both proves the trace is faithful and
**fixes the primitive's arg order** (`&col, &row` — the row is the multiplied
arg). The first-version agent had col/row swapped in the emitted `cell`; fixed
in `installSimWriteTrace` (now `cell = grid_w·row + col`).

### The dispatcher — narrowed (pm59, same trace)

Mining the deeper backtrace frames (above the add-to-map `bt[0]`) localised the
dispatch, and the dispatch site disassembles cleanly:

```
ui_new_game_on_frame@0x498760 (new-game)               ret 0x499923
  └─ town_view_enter_town@0x58a4f0 (town setup, pm22)  ret 0x58a8ac / 0x58a8b3 ; size 1071 [0x58a4f0,0x58a91f]
       │  0x58a8ae  mov ecx,esi; call town_view_place_market_people@0x598280   ; placement group A
       └─ 0x58a8b5  mov ecx,esi; call town_view_place_citizens@0x595ca0   ; placement group B  ← pm58's predicted per-town builder, CONFIRMED
            └─ per-class placer (0x58b2b8/0x58b3bd/0x59833f/0x59848d) → add-to-map → stamp
```

So **`town_view_enter_town@0x58a4f0` (the pm22 switch-to-town orchestrator) is the placement
dispatcher**, calling two group drivers **`town_view_place_market_people@0x598280`** and **`town_view_place_citizens@0x595ca0`**
straight from the new-game orchestrator (`esi`/`ecx` = the town object).
For the **bulk** path (`creature_add_to_map@0x559790`, 79×) the disasm shows a stride-8 roster
loop — `FUN_0055c7xx`: `… add esi,8; push esi; call creature_add_to_map@0x559790` — i.e. it
iterates an **8-byte-stride array** (the bulk building roster) and places each.
(The `0x63cb50/63` CRT frames the FUZZY backtrace inserted on this path are
noise — the call to `creature_add_to_map@0x559790` is direct; quirk #32.)

### Still open (next increments)

1. **`+0x3fc` registrar — RESOLVED (pm60).** `CArray<object*>` container @
   `scrollmap+0x3f8` (`+0x3fc` = data ptr); ids via first-free `creature_table_find_free_id@0x568a70`,
   write via `creature_table_register@0x568b20`. See §"The creation funnel + the `+0x3fc` registrar".
2. **Placement data source — funnel + categories RESOLVED (pm60), literal
   producer still open.** The shared funnel (factory `type` → register → add-to-
   map) and the full per-class category map are resolved. The remaining unknown
   is the **literal placement producer**: what each block reads for origins
   (the deterministic categories — landmarks, the 4 sibling classes 28–68, the
   20 NPCs) and what seeds `rand` for the procedural filler (ids 69–132). Both
   are upstream of the factory; the group drivers read scrollmap roster fields
   (`+0xc5xx/+0xc6xx`) populated at world-load. Trace **where those fields are
   written** (town record `0x6de508[town]` / config) next.
3. **The render port** — `town_view_draw_objects@0x591440` object pass → composite/recursive draw
   (`creature_draw@0x558560`/`creature_draw_next_in_cell@0x5599d0`) → `sgl_DrawBitmapRect`. Blit machinery proven.
   Inputs now fully mapped (c310 grid + `+0x3fc` table population); this is the
   first visible M3 increment.

## The creation funnel + the `+0x3fc` registrar — RESOLVED (pm60)

pm59 left two open: the placement **data source** (#1) and the **`+0x3fc`
registrar** (#2). Both are now resolved. Byte-prep (r2) on the two group drivers
showed **every** placement block — in `town_view_place_market_people@0x598280` (group A), `town_view_place_citizens@0x595ca0`
(group B, 4594 B), and the per-class sites — funnels through one shared sequence:

```
obj = creature_create@0x557d10(type)            ; creature-class factory (37-case switch
                                    ;   @0x5584b4 → operator new + class ctor);
                                    ;   `type` (0..36) = the component class
id  = creature_table_find_free_id@0x568a70(table, 1)        ; allocate id = first FREE slot (scan from 1)
      creature_table_register@0x568b20(table, obj, id)  ; (*(scrollmap+0x3fc))[id] = obj   ← REGISTRAR
obj->vtable[0x40](pos…)             ; add-to-map → creature_get_screen_rects@0x559260 (descriptor)
                                    ;   → town_view_invalidate_screen_rect@0x59b5b0 (query) → creature_stamp_footprint@0x559810
                                    ;   (stamp) → town_view_occupy_cell@0x5934e0 (per-cell c310 write)
```

### #2 — the `+0x3fc` id↔object table is a `CArray<object*>` container

`scrollmap+0x3f8` is a small dynamic-array container; **`+0x3fc` is its data
pointer** (container field `+4`), `+0xc` = max live id, `+0x14` = capacity.
(So pm58's "`+0x3fc[id]`" is shorthand for `(*(scrollmap+0x3fc))[id]`.)

- **`creature_table_find_free_id@0x568a70(table, start=1)`** — allocate id: scans `data[i]` from `i=1`
  for the first `== 0` (free) slot; returns it (or appends at the end / `1` if
  empty). So **ids are first-free**, hence assigned in *registration = build
  order*.
- **`creature_table_register@0x568b20(table, obj, id)`** — grows `data` if `id ≥ capacity` (realloc
  to `id+0x64`, memmove, free old), bumps max-id, writes `data[id] = obj`.

### #1 — the data source: a per-block creature `type` + (mostly) procedural placement

A live trace (`--sim-write-trace`, now also hooking the factory `creature_create@0x557d10`
and the registrar `creature_table_register@0x568b20`; run `runs/m3-create-funnel/`) captured the full
funnel during the world-build burst and correlated it by object pointer / id with
the pm59 stamp/place records:

```
factory 401   register 134   stamp 120   place 147   (frame 337, → INGAME@339)
```

- **`type` is the COMPONENT class, not the building id.** Register-rate splits
  **roots** (addressable objects that get a `+0x3fc` id) from **sub-parts**
  (composite components, created by the factory but never registered):

  | role | factory classes (`type`) | evidence |
  |------|--------------------------|----------|
  | sub-part only (0 % registered) | 7,10,11,14,**18 (112×→1)**,19–26,28,29,31–36 | created as composite parts |
  | landmark composite | **13** (83 factory → 3 roots) | the 3 multi-cell landmarks + **80 sub-parts** |
  | building/creature root | 0,1,2,3,4,5,6,8,9,15,16,17,30 | high register-rate |

- **134 registered = 108 on-grid buildings + 26 off-grid creatures.** The 108
  that write a `c310` cell == the live dump's 108 distinct objects exactly. The
  26 that register but never stamp a footprint are non-building creatures
  (NPCs/markers).

  | `type` | #roots | id band | footprint | what (lead) | place |
  |-------:|-------:|---------|----------:|-------------|-------|
  | 13 | 3 | 2,4,6 | 4–5 cells | landmark composites (pm58 class `0x6758f8`) | deterministic |
  | 17 | 10 | 28–37 | 1–2 | = pm59 sibling-B (`0x57c165`) | deterministic |
  | 16 | 20 | 38–57 | 1–2 | = pm59 sibling-A (`0x57e765`) | deterministic |
  | 6 | 1 | 58 | 1 | = pm59 sibling-D (`0x56e693`) | deterministic |
  | 5 | 10 | 59–68 | 1 | = pm59 sibling-C (`0x572293`) | deterministic |
  | 0,1,2,3,4,8,9 | 60 | 69–132 | 1–2 | scattered "filler" houses | **rand (procedural)** |
  | **15** | **20** | **8–27** | — (off-grid) | **NPCs / population** | deterministic |
  | 30 | 4 | 1,3,5,7 | — (off-grid) | town markers / key objects | deterministic |
  | 18,27 | 2 | 133,134 | — (off-grid) | singletons | — |

  (Counts sum to 108 on-grid + 26 off-grid = 134.) **ids 1–7 register first**
  (landmarks `2,4,6` interleaved with markers `1,3,5,7`), **then NPCs 8–27**,
  **then the sibling-class buildings 28–68**, **then the rand-scattered tail
  69–132** — first-free allocation makes the id order == the build order.

- **Placement is a MIX of deterministic + procedural.** `0x639c03` is the MSVCRT
  `rand()` (LCG `x*0x343fd+0x269ec3`, `>>16 & 0x7fff`). Rand return-sites appear
  in the placement frames for **types 0–4,8,9 only** (≈52 roots, the ids-69–132
  filler houses, via group B `town_view_place_citizens@0x595ca0`'s rand-scatter blocks); the
  landmarks, the four sibling classes (28–68), and the 20 NPCs are placed
  **deterministically** (no rand). This is why the harness pins `--rng-seed`:
  the filler layout is seeded-procedural. **(Still a LEAD — the rand evidence is
  FUZZY-backtrace-adjacent, quirk #32; confirm by tracing the position math.)**

### Still genuinely open after pm60

The *creation architecture* is fully mapped, but the **literal placement
producer** for each block remains: the deterministic categories must read a
roster (origins / counts) and the procedural tail seeds `rand` off something —
both upstream of the factory. The group drivers read scrollmap roster fields
(group A: `+0xc690/+0xc694` counts, arrays `+0xc6a4/+0xc6a8`, 8-byte
`{value,flags}` entries; group B: many `+0xc5xx/+0xc6xx` fields) populated at
world-load. Tracing **where those fields are written** (the town record
`0x6de508[town]` / a config) is the next, smaller hop. The per-object
origins themselves are already captured (pm59 stamp `d6`/`da`).

## Live ground truth — `dumpScrollmapObjects`

Added `dumpScrollmapObjects(frame)` to `tools/frida/openmare-agent.js` (fires
once at the first `INGAME`, alongside `dumpScrollmapGeom`; read-only, one-shot —
reads the whole `c310` grid in one `readByteArray`, histograms the object ids,
probes `+0x3fc`). Emits `{kind:'scrollmap_objects'}` → `agent.log` (`[unhandled]`)
+ a `SCROLLMAP_OBJECTS` log line.

Reproduce (the proven retail-replay path):

```
nix develop --command python3 tools/frida_capture.py \
  --run-dir runs/m3-objects-dump \
  --input-trace traces/new_game.seg.jsonl --force-input \
  --hide-window --silent-audio --force-windowed --turbo \
  --force-resolution 1280x1024 \
  --anchor-trace --capture-at-anchor INGAME \
  --rng-seed 0xC0FFEE --max-frames 380 --duration-ms 90000
grep SCROLLMAP_OBJECTS runs/m3-objects-dump/agent.log
```

Town-0 result: `c310_nz=132 distinct=108 (l0=28928 l1=2815) markers=0
overlay=9`. The building cells cluster at rows 55-59 / cols 50-80 — exactly the
viewport region where retail's city sits (scroll row 48 / col 59).

## Port plan (next increment)

Two routes; both are M3-scale (the placement source is the sim):

1. **Faithful** — port the creature object system (`creature_ctor@0x557a00`/`00559xxx`
   hierarchy) + the world-build that populates `c310`/`+0x3fc` (trace what
   `ui_new_game_on_frame@0x498760` writes). Correct, multi-session. Open sub-tasks: resolve each
   creature class → building type; find the placement producer; port the
   composite/recursive draw + the `sub`-cell footprint model.
2. **Draw-trace first increment** — the leaf blits **are** `sgl_DrawBitmapRect`,
   which `--sgl-trace` hooks (`installSglDllExportProbes`, the `want` list). An
   INGAME `--sgl-trace --sgl-trace-until-frame 340` captures every building blit
   (texture + src/dst); filter to the building region + map texture handles →
   `.aim`, replay in the port. A faster visible parity win (like the dialog text
   trace, pm57), not a true sim port. Caveat: an INGAME frame emits thousands of
   terrain blits too — capture one frame and filter.

The sprite/blit machinery itself is already proven (`.let`/`.aim` +
`sgl_LoadMemoryTexture`/`sgl_DrawBitmapRect`, `findings/save-load.md` §pm26);
the missing piece is the **placement + the per-object sprite selection**, both
sim-side.

> 📍 **Creation:** new-game orchestrator `ui_new_game_on_frame@0x498760` → dispatch
> `town_view_enter_town@0x58a4f0` → group drivers `town_view_place_market_people@0x598280` (A) /
> `town_view_place_citizens@0x595ca0` (B). Per object the shared funnel is **factory
> `creature_create@0x557d10` `(type)`** (37-case switch @ `0x5584b4`) → **id-alloc
> `creature_table_find_free_id@0x568a70`** (first-free) → **registrar `creature_table_register@0x568b20` @
> 0x568b20 `(table,obj,id)`** writes `(*(scrollmap+0x3fc))[id]=obj` (container @
> `scrollmap+0x3f8`) → add-to-map `obj->vtable[0x40]` (`creature_add_to_map@0x559790`
> bulk + sibling sites 0x57e765/0x57c165/0x572293/0x56e693) → footprint stamp
> `creature_stamp_footprint@0x559810` → per-cell placement `town_view_occupy_cell@0x5934e0`
> `(scrollmap=ecx, &col,&row,&id,&sub)`. Helpers: descriptor `creature_get_screen_rects@0x559260` @
> 0x559260, cell query `town_view_invalidate_screen_rect@0x59b5b0`; `rand` `0x639c03`.
> **Render:** object pass `town_view_draw_objects@0x591440`; terrain
> `town_view_draw_terrain@0x590f30`; object blit `creature_draw@0x558560` →
> `creature_draw_next_in_cell@0x5599d0` (recursive); hit-test `creature_walker_cell_is_blocked@0x55d700`;
> ctor `creature_ship_ctor@0x56ad30`; object table `scrollmap+0x3fc`, object-id grid
> `+0xc310`. **Tools:** `dumpScrollmapObjects` + `installSimWriteTrace`
> (`--sim-write-trace`, now also hooking factory `0x557d10` + registrar
> `0x568b20`) in `tools/frida/openmare-agent.js`; runs `runs/m3-objects-dump/`
> (census) + `runs/m3-write-trace/` (creation chain) + `runs/m3-create-funnel/`
> (the pm60 funnel: factory `type` + `+0x3fc` id per object).
