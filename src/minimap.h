/*
 * minimap.h — the in-game panel minimap (M2 dynamic widget).
 *
 * Port of the engine's minimap build + draw (the first of the three dynamic
 * panel widgets the static GAMESCREEN0 chrome leaves gray).  See
 * docs/findings/ingame-minimap.md for the full RE.
 *
 *   BUILD  (FUN_0059ceb0, once at town-load):  CPU-colorize the two `.town`
 *          tile layers into a (grid_w*2+1)×grid_h 32-bit display surface — the
 *          terrain renderer FUN_0059ca00 (per-cell type→ARGB switch).  The
 *          `.aim` detail overlay is deferred (see minimap.c).
 *   DRAW   (FUN_0059c590, every frame):  composite the displayed surface to
 *          the panel at (panel+25, 42); draw the gray viewport box.  (Markers
 *          are deferred — they walk the live sim object list, not present in
 *          the static --render-town world.)
 */
#ifndef OPENMARE_MINIMAP_H
#define OPENMARE_MINIMAP_H

#include <stdint.h>

typedef void (*minimap_log_fn)(const char *fmt, ...);

/* Build the displayed minimap surface by CPU-colorizing the world terrain
 * (port of FUN_0059ca00).  container/town are accepted for signature symmetry
 * (the `.aim` overlay they'd feed is deferred — see minimap.c).  grid_w/grid_h
 * + layer0/layer1 come from the loaded world (world_t.town, 128×226 / two
 * layers for town 0).  `tile_type(tile)` returns the cell's terrain-type code
 * (worldrender_tile_type — the engine's objtable[tile]->vtable[0x50]()).
 * Idempotent — builds once.  Returns 1 on success, 0 on an SGL surface failure
 * or a missing grid. */
int  minimap_build(int container, unsigned town, int grid_w, int grid_h,
                   const uint32_t *layer0, const uint32_t *layer1,
                   int (*tile_type)(uint16_t tile), minimap_log_fn log);

/* Composite the built minimap into the right panel + draw the viewport box.
 * screen_w/screen_h = render resolution.  No-op until minimap_build succeeds.
 * Leaves the active render dest bound to the secondary surface (-1) so the
 * caller's per-frame draw chain is unaffected. */
void minimap_draw(int screen_w, int screen_h);

/* Set the WORLD scroll cell the viewport box derives from (retail: the
 * world object's +0xc640/+0xc644 fields, fed to the box updater
 * FUN_0059d400).  NOTE this is the pixel-aligned render-origin row + 1 —
 * the 47↔48 provenance gap (findings/save-load.md).  Defaults to the
 * canonical town-0 live state (48, 59). */
void minimap_set_view(int world_row, int world_col);

/* Free the displayed surface. */
void minimap_shutdown(void);

#endif /* OPENMARE_MINIMAP_H */
