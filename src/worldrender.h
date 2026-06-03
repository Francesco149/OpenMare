/*
 * worldrender.h — the live scrollmap terrain renderer (M2).
 *
 * Ports the engine's tile load + iso-walk render path so the drop-in can
 * draw a loaded `world_t` (e.g. 0.town = Lübeck) by driving the SGL DLL the
 * same way the game does:
 *
 *   - worldrender_init   ports the tile-table loader FUN_00589360 + the
 *     per-`.let` parser FUN_00551000: read `iso/let/files.lst`, parse each
 *     `*.let` sprite descriptor (header + per-sub_id src-rects + `.aim`
 *     path), keyed by the tile_id baked at byte offset 2. Textures are
 *     loaded lazily on first blit (sgl_LoadMemoryTexture).
 *   - worldrender_draw   ports the terrain renderer FUN_00590f30 (ground
 *     pass for now; the tall-object depth-sort pass is Inc-3): the staggered
 *     iso walk over the layer-0 grid, blitting each cell's sub-image via
 *     sgl_SetRenderSource + sgl_DrawBitmapRect.
 *
 * See docs/findings/save-load.md ("Tile load + blit — the SGL recipe",
 * "terrain renderer FUN_00590f30") and engine-quirks #41/#42/#43.
 */
#ifndef OPENMARE_WORLDRENDER_H
#define OPENMARE_WORLDRENDER_H

#include "world.h"

typedef void (*worldrender_log_fn)(const char *fmt, ...);

/* Build the tile-sprite table from the archive container's `iso/let/`.
 * `container` is the archiver.dll handle (main.c's g_sgl_archive). Parses
 * every `.let` descriptor up front (cheap); defers texture loads to first
 * use. Returns the number of tile descriptors parsed (0 on failure).
 * Idempotent — a second call is a no-op. */
int worldrender_init(int container, worldrender_log_fn log);

/* Free the tile table. Does not free SGL textures (the renderer owns those;
 * they go when the SGL DLL is unloaded). */
void worldrender_shutdown(void);

/* Render `w`'s terrain (clipped to the map viewport) plus the static in-game
 * UI frame chrome (the GAMESCREEN0 top bar + right panel — see
 * docs/findings/ingame-ui-frame.md) into the active SGL render target, sized
 * for a screen_w × screen_h window.  Dynamic panel widgets (minimap, tool
 * buttons, the carved detail square, money/date text) are a later milestone.
 * No-op if worldrender_init has not succeeded or `w` has no grid. */
void worldrender_draw(const world_t *w, int screen_w, int screen_h);

#endif /* OPENMARE_WORLDRENDER_H */
