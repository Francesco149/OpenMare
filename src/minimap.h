/*
 * minimap.h — the in-game panel minimap (M2 dynamic widget).
 *
 * Port of the engine's minimap build + draw (the first of the three dynamic
 * panel widgets the static GAMESCREEN0 chrome leaves gray).  See
 * docs/findings/ingame-minimap.md for the full RE.
 *
 *   BUILD  (FUN_0059ceb0, once at town-load):  load iso/towns/<town>.aim
 *          (272x155 RGB888) → StretchBitmapRect into a (grid_w*2+1)x grid_h
 *          8-bit working surface (SGL does the 32→8 quantize) → recolor every
 *          byte through a 256-entry LUT → copy to the displayed surface.
 *   DRAW   (FUN_0059c590, every frame):  composite the displayed surface to
 *          the panel at (panel+25, 42); draw the gray viewport box.  (Markers
 *          are deferred — they walk the live sim object list, not present in
 *          the static --render-town world.)
 */
#ifndef OPENMARE_MINIMAP_H
#define OPENMARE_MINIMAP_H

typedef void (*minimap_log_fn)(const char *fmt, ...);

/* Build the displayed minimap surface from iso/towns/<town>.aim.  container =
 * the SGL archive (same one worldrender uses).  grid_w/grid_h come from the
 * loaded world (128/226 for town 0).  Idempotent — builds once.  Returns 1 on
 * success, 0 if the source asset or an SGL surface op failed. */
int  minimap_build(int container, unsigned town, int grid_w, int grid_h,
                   minimap_log_fn log);

/* Composite the built minimap into the right panel + draw the viewport box.
 * screen_w/screen_h = render resolution.  No-op until minimap_build succeeds.
 * Leaves the active render dest bound to the secondary surface (-1) so the
 * caller's per-frame draw chain is unaffected. */
void minimap_draw(int screen_w, int screen_h);

/* Free the displayed surface. */
void minimap_shutdown(void);

#endif /* OPENMARE_MINIMAP_H */
