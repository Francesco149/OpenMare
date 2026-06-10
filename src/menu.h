/*
 * menu — M1 main-menu interactivity (hover gold overlay + Exit click).
 *
 * The main menu is not a widget tree: the labels (Tutorial…Exit) are baked
 * into the background JPG (Hauptmenu.jpg, drawn by main.c). Interactivity is
 *   1. a pixel-perfect hit-test against `images\Options\hmenu_colormap.bmp`
 *      — an 8bpp mask whose palette index per pixel is the item number
 *      (0..7 top→bottom, 255 = background). The on-screen item rects overlap
 *      in y (the ledger is slanted), so a bbox test is wrong; the colormap
 *      isn't. Read onto the CPU via cpr_read_whole (the renderer can't hand
 *      us back palette indices).
 *   2. a gold-label overlay atlas `images\Options\p_hmenu01.bmp` (251×624,
 *      magenta 0xFF00FF color-keyed), one stacked label per item, faded in
 *      over the baked label while hovered.
 *
 * Full RE: docs/findings/main-menu.md.
 */
#ifndef OPENMARE_MENU_H
#define OPENMARE_MENU_H

#include <windows.h>   /* RECT (menu_gold_blit) */

/* Load the colormap (CPU hit-test mask) + overlay atlas (keyed texture).
 * Returns 1 if the hover overlay is usable, 0 on any asset failure (the
 * menu then renders as the plain baked BG — non-fatal). Idempotent. */
int  menu_init(void);

/* Map client/logical pixel (mx,my) to a menu item 0..7, or -1 for none.
 * Coords are in the 800×600 logical space (== client at 1:1 windowed). */
int  menu_hit_test(int mx, int my);

/* Per-layer gold-atlas blit — the menu_scene_blit_fn the scene model drives
 * (Inc-3 Phase B). For the gold layer (is_gold=1, alpha>0) it binds the
 * magenta-keyed overlay atlas and blits item `item`'s label region modulated
 * by `alpha` (SetConstantColor, alpha<<24|white). The normal layer (is_gold=0)
 * is a no-op — its text is baked into Hauptmenu.jpg. Register via
 * menu_scene_set_blit(); `rect` (the view's dirty rect) is unused (the atlas
 * dst is the authoritative per-item geometry). Signature matches
 * menu_scene_blit_fn. */
void menu_gold_blit(int item, int is_gold, int alpha, const RECT *rect);

/* Port's scene_push: invoked when a menu item 0..6 is activated, carrying the
 * retail (controller_va, scene_id) recovered pm12 (MENU_TARGET; findings/
 * main-menu.md §"Click → sub-screen dispatch").  This is the seam where the
 * menu hands off to a sub-screen — retail's FUN_0042f4f0 jump-table →
 * scene_push(controller, sceneId).  main.c registers a handler that enters
 * the ported sub-screen for known scene_ids (today only scene 3 = Single Game
 * / city selection); unported ids it just logs.  When no handler is set
 * (headless / host paths) menu_on_click falls back to its own stub log.
 * Exit (item 7) never reaches here — it quits directly. */
typedef void (*menu_scene_push_fn)(int item, unsigned controller_va, int scene_id);
void menu_set_scene_push(menu_scene_push_fn fn);

/* Handle a left click at (mx,my): Exit (item 7) → PostQuitMessage(0); items
 * 0..6 hand off via the registered scene_push (or a stub log if none). */
void menu_on_click(int mx, int my);

void menu_shutdown(void);

#endif /* OPENMARE_MENU_H */
