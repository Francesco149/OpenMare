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

/* Terrain-type code for a tile_id — the `.let` param (low byte), which is
 * exactly what retail's objtable[tile]->vtable[0x50]() (FUN_00552ad0) returns:
 * a code 0x00–0x69 the minimap colorizer (FUN_0059ca00) maps to an ARGB color.
 * Returns -1 when no descriptor was parsed for `tile` (incl. tile 0). The
 * tile→sprite table here IS the engine's objtable (this+0x98); see
 * docs/findings/ingame-minimap.md §pm35 and save-load.md. */
int worldrender_tile_type(uint16_t tile);

/* Free the tile table. Does not free SGL textures (the renderer owns those;
 * they go when the SGL DLL is unloaded). */
void worldrender_shutdown(void);

/* Override the scrollmap origin cell (--scroll-cell R,C dev flag; default =
 * the live-measured town-0 cell). */
void worldrender_set_scroll(int row, int col);

/* Provide the TopFontID font handle for the top-bar text (main.c's font
 * slot 2 = tiepolo_black20, per [GAMESCREEN0] TopFontID=2).  Call once
 * after the font slots load; NULL (the default) leaves the text undrawn. */
void worldrender_set_topbar_font(void *font);

/* Snap the top-bar money readout (and its odometer target) to a live
 * balance — the --load-missav path feeds the loaded player merchant's
 * gold here; without it the readout rolls to the new-game 30.000. */
void worldrender_set_money_live(int value);

/* Render `w`'s terrain (clipped to the map viewport) plus the static in-game
 * UI frame chrome (the GAMESCREEN0 top bar + right panel — see
 * docs/findings/ingame-ui-frame.md) into the active SGL render target, sized
 * for a screen_w × screen_h window.  `tick` is GAME_WORLD.tick (main.c's
 * g_gameworld.tick, seeded via gameworld_init_new_game — see its call sites)
 * — drives the top-bar date text live via gameworld_date_from_tick
 * (src/worldtick.h). Dynamic panel widgets (minimap, tool buttons, the
 * carved detail square, money text) are a later milestone. No-op if
 * worldrender_init has not succeeded or `w` has no grid. */
void worldrender_draw(const world_t *w, int screen_w, int screen_h, uint32_t tick);

#endif /* OPENMARE_WORLDRENDER_H */
