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

/* Load the colormap (CPU hit-test mask) + overlay atlas (keyed texture).
 * Returns 1 if the hover overlay is usable, 0 on any asset failure (the
 * menu then renders as the plain baked BG — non-fatal). Idempotent. */
int  menu_init(void);

/* Map client/logical pixel (mx,my) to a menu item 0..7, or -1 for none.
 * Coords are in the 800×600 logical space (== client at 1:1 windowed). */
int  menu_hit_test(int mx, int my);

/* Per-frame: advance each item's fade alpha (rise for `hovered`, fall for
 * the rest) and blit any item with alpha>0. Call after the BG blit and
 * before the cursor, inside the Begin3D/Finish3D bracket. `hovered` is the
 * menu_hit_test result (-1 = nothing hovered). */
void menu_draw(int hovered);

/* Handle a left click at (mx,my): Exit (item 7) → PostQuitMessage(0); the
 * other items are stubbed (logged) until their target screens are RE'd. */
void menu_on_click(int mx, int my);

void menu_shutdown(void);

#endif /* OPENMARE_MENU_H */
