/*
 * worldcam.h — the world-load camera/scroll tail of FUN_0058eb30.
 *
 * Port of the *engine-state tail* of retail's FUN_0058eb30 (Patrician3.exe
 * @ 0x58eb30) — everything the data-half (src/world.c) deliberately left to
 * "the caller": the town-index remap, the initial scroll-origin math, the
 * map pixel extents, plus the pure core of the scroll-clamp FUN_00590ae0
 * @ 0x590ae0 that the success branch drives.
 *
 * Why a separate module: world.c owns the *data* assembled out of the three
 * `.town`/`.spawn`/`.nodes` members (terrain grid, record tables). This
 * module owns the *camera* placement computed on top of that grid — it reads
 * the grid dimensions + the town's centre cell (the `.town` trailer words),
 * combines them with the live isometric viewport geometry, and produces the
 * starting scroll cell + map extents. None of it decodes files; all of it is
 * pure arithmetic over (viewport geometry, grid, centre).
 *
 * Faithful boundary — what is HERE vs what is the live integration's:
 *
 *   HERE (pure, host-tested):
 *     - the town-index remap (FUN_0058eb30 head @ 0x58eb44, also reused by
 *       FUN_0058f1b0 @ 0x58f1c0): raw → resolved member index;
 *     - the visible iso-tile span across the viewport (both axes);
 *     - the initial scroll cell requested from the town centre
 *       (FUN_0058eb30 success branch @ 0x58ec48..0x58ecb0);
 *     - the scroll-cell clamp + even-row snap (the pure core of
 *       FUN_00590ae0 @ 0x590ae0, lines computing the final scroll cell);
 *     - the map pixel extents (FUN_0058eb30: this+0xc31c / this+0xc320).
 *
 *   NOT here (engine-coupled, the render integration's job — M2 #1):
 *     - FUN_00590ae0's stateful tail: the "did the scroll actually move"
 *       early-out (this+0xc640/c644/c648/c64c), the render pixel-origin
 *       fields (this+0xc650/c654) and the screen push (FUN_004b9650);
 *     - the `this[+0xc324]` member-handle churn (FUN_0058b490) and the
 *       no-`.town`-fallback (FUN_0058b680);
 *     - sourcing the live viewport geometry + remap table from the running
 *       game/scrollmap object (the `worldcam_viewport_t` fields below are
 *       supplied by the caller).
 *
 * Field provenance (retail `this` offsets on the game/scrollmap object,
 * recovered from FUN_0058eb30 + FUN_00590ae0 + the tile-draw loop
 * FUN_00590e20 @ 0x590e20):
 *
 *   this+0x14   vp_x     viewport origin x (screen px, left)  [0x590f30]
 *   this+0x18   vp_y     viewport origin y (screen px, top)   [0x590f30]
 *   this+0x2c   vp_w     viewport visible width  (px)   [0x590f30 right edge]
 *   this+0x30   vp_h     viewport visible height (px)   [0x590f30 bottom edge]
 *   this+0x510  tile_w   iso tile width  (px)           [0x590f30 x-step]
 *   this+0x514  tile_h   iso tile height (px); row/extent math uses tile_h+1
 *   this+0x4d0  half_w   iso half-tile x shift (px)     [0x590f30 odd-row x]
 *   this+0x4d4  half_h   iso half-tile y step  (px)     [0x590f30 row y-step]
 *   this+0x98            tile-sprite table base (sprite[tile_id], NOT ported)
 *   this+0xc308          layer-0 terrain grid base (= world_t.town layer 0)
 *   this+0xc314 grid_w   town grid width   (= world.width)
 *   this+0xc318 grid_h   town grid height  (= world.height)
 *   this+0xc31c           map pixel extent X   (output: tile_w * grid_w)
 *   this+0xc320           map pixel extent Y   (output: (grid_h>>1)*(tile_h+1))
 *   this+0xc640 scroll_row  scroll cell ROW (y); FUN_00590f30 does
 *                           `imul [+0xc640],[+0xc314 grid_w]` so it IS the row,
 *                           and it is also the iso odd-row parity source (`&1`).
 *   this+0xc644 scroll_col  scroll cell COLUMN (x); added straight to the grid
 *                           index. (Byte-verified 0x590f53..0x590f7d — the
 *                           earlier "c640/c644 = x/y" label was REVERSED; seed
 *                           worldcam scroll_y→+0xc640, scroll_x→+0xc644.)
 *   this+0xc650/0xc654    render pixel origin (computed in FUN_0058a4f0)
 *   this+0xf    (remap fallback selector byte; see worldcam_resolve_index)
 *
 * The viewport-geometry fields (vp_x/y/w/h, tile/half px) are NOT in the
 * `worldcam_viewport_t` the host tests use synthetic geometry for — but the
 * vp_x/vp_y ORIGIN is needed by the *render* (FUN_00590f30), not the camera
 * math, so it is documented here but not part of `worldcam_t`. The live screen
 * object is the global `DAT_006e51ac`; the render integration reads these six+
 * fields off it at the INGAME anchor. The terrain renderer itself is
 * FUN_00590f30 (NOT the overlay FUN_00590e20).
 *
 * See docs/findings/save-load.md (M2 camera-tail + "terrain renderer"
 * sections) and engine-quirks #39/#40/#41.
 */
#ifndef OPENMARE_WORLDCAM_H
#define OPENMARE_WORLDCAM_H

#include <stddef.h>
#include <stdint.h>

#include "world.h"

/*
 * The live isometric viewport geometry the scroll math runs against. These
 * are runtime config on retail's game/scrollmap object (the offsets above),
 * set up by the SGL/screen bring-up — not world data. The caller fills this
 * from the live object; the host tests fill it with synthetic geometry to
 * pin the arithmetic.
 */
typedef struct {
    int32_t vp_w;    /* this+0x2c  viewport visible width  (px) */
    int32_t vp_h;    /* this+0x30  viewport visible height (px) */
    int32_t tile_w;  /* this+0x510 iso tile width  (px) */
    int32_t tile_h;  /* this+0x514 iso tile height (px); steps use tile_h+1 */
    int32_t half_w;  /* this+0x4d0 iso half-tile x shift (px) */
    int32_t half_h;  /* this+0x4d4 iso half-tile y step  (px) */
} worldcam_viewport_t;

/*
 * The camera placement this module produces for a loaded town.
 */
typedef struct {
    int32_t visible_x;   /* iso tiles spanning the viewport, x (ceil) */
    int32_t visible_y;   /* iso tiles spanning the viewport, y */
    int32_t scroll_x;    /* final top-left scroll cell, x (clamped) */
    int32_t scroll_y;    /* final top-left scroll cell, y (clamped, even) */
    int32_t extent_x;    /* map pixel extent X (this+0xc31c) */
    int32_t extent_y;    /* map pixel extent Y (this+0xc320) */
} worldcam_t;

/*
 * The town-index remap (FUN_0058eb30 @ 0x58eb44; identical at FUN_0058f1b0
 * @ 0x58f1c0). Maps a raw town selector to the member index used to name
 * `<dir>/<index>.<ext>`:
 *
 *   raw == 0xff                      → 0xff   (the "no town / sea" sentinel)
 *   (raw & 0x7f) < remap_count       → remap[raw & 0x7f] | (raw & 0x80)
 *   else                             → fallback   (& 0xff)
 *
 * `remap`/`remap_count` are retail's DAT_006de4e0[] / DAT_006de4b0 — the
 * town-list remap table + its length, game state populated by the scenario
 * load (not yet sourced live; pass what you have, or NULL/0 to force the
 * fallback on any in-range raw). The high bit (raw & 0x80) is preserved
 * across the table lookup — it is an orthogonal flag the loader carries
 * through, not part of the table index.
 *
 * `fallback` is retail's FUN_00515d20 result `0xfe - (this[0xf] & 3)` —
 * a game-state-derived index in 0xfb..0xfe used when raw is out of range
 * (engine-quirk #39). Pure: the caller computes it from its own state byte
 * and passes the value.
 *
 * A NULL `remap` is treated as remap_count == 0 (every non-0xff raw takes
 * the fallback).
 */
int worldcam_resolve_index(int raw, const uint8_t *remap, int remap_count,
                           uint8_t fallback);

/*
 * Visible iso-tile span across the viewport, both axes. Mirrors the
 * duplicated ceil math in FUN_0058eb30 (success branch) and FUN_00590ae0:
 *
 *   *vx = ceil((vp_w + half_w) / tile_w)
 *   r   = (vp_h + half_h) / (tile_h + 1)        [float]
 *   *vy = trunc(r) + (trunc(r) != 2*r ? 1 : 0)  [the engine's odd y-formula]
 *
 * The y-formula compares trunc(r) against *2r* (engine-quirk #40); it is
 * not a plain ceil. Reproduced exactly. Guards: a zero `tile_w` or
 * `tile_h+1` yields a 0 span on that axis instead of dividing by zero (a
 * drop-in guard; retail's geometry is never zero).
 */
void worldcam_visible_tiles(const worldcam_viewport_t *vp, int *vx, int *vy);

/*
 * Map pixel extents (FUN_0058eb30 this+0xc31c / this+0xc320):
 *   *extent_x = tile_w * grid_w
 *   *extent_y = (grid_h >> 1) * (tile_h + 1)
 */
void worldcam_extents(const worldcam_viewport_t *vp, int grid_w, int grid_h,
                      int *extent_x, int *extent_y);

/*
 * Clamp a requested scroll cell to the valid range for a grid + snap the
 * y cell to an even row — the pure core of FUN_00590ae0 (@ 0x590ae0). The
 * clamp uses this module's own visible-tile span, so it is the single
 * source of truth for the span both functions need.
 *
 *   x: clamp to [0, grid_w - visible_x]
 *   y: clamp to [0, grid_h - visible_y] (retail's off-by-one upper test),
 *      then snap down to an even row (retail's `& 0x80000001` parity fix).
 *
 * The stateful remainder of FUN_00590ae0 (move-detection early-out, render
 * pixel offsets, screen push) is the render integration's — see the header
 * boundary note.
 */
void worldcam_clamp_scroll(const worldcam_viewport_t *vp, int grid_w, int grid_h,
                           int req_x, int req_y, int *scroll_x, int *scroll_y);

/*
 * Place the camera for a loaded town: resolve the requested scroll origin
 * from the town's centre cell, clamp it, and compute the map extents — the
 * whole pure tail of FUN_0058eb30's success branch, in one call. Fills `*out`.
 *
 * Centre source: we read the `.town` trailer words (world.town.field_a/
 * field_b) for convenience, but note retail's switch-to-town orchestrator
 * (FUN_0058a4f0) actually centres on the GLOBAL town record
 * `DAT_006de508[town]+0x800`, NOT the .town trailer — the file load never
 * writes that field. They coincide for town 0 (both (67,74)); whether the
 * trailer feeds the town record at load time is unconfirmed. When the render
 * wires this live, pass the town-record centre to match retail exactly.
 * See findings/save-load.md "Scrollmap-screen object — bring-up map".
 *
 * `w` must be a successfully loaded world (world_load_town returned 1).
 * Pure; no allocation, no I/O.
 */
void worldcam_place(const world_t *w, const worldcam_viewport_t *vp,
                    worldcam_t *out);

#endif /* OPENMARE_WORLDCAM_H */
