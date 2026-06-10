/* subscreen — the ported main-menu sub-screens.  See subscreen.h. */
#include <stdio.h>

#include "sgl.h"
#include "subscreen.h"

/* ── Single Game → new-game setup, the "Game settings" screen (scene 3) ── */

#define NG_W 800
#define NG_H 600

/* Full-screen backdrop = images/Background/spieleinstellungen.jpg ("game
 * settings"), the dark wood-panel scene behind the new-game setup dialog —
 * one of the per-sub-screen JPG backdrops under images/Background (optionen,
 * spielladen, spielspeichern, mehrspieler…).  Opaque JPG, loaded exactly
 * like the menu BG (Hauptmenu.jpg): slot-indexed, flags 0.  Slots 0/1/2 are
 * the menu BG / feather cursor / gold-overlay atlas (src/main.c, src/menu.c);
 * this takes slot 3.  The settings panel (parchment + field rows + values) and
 * the Back/Start buttons render ON TOP of this and are deferred (text + alpha
 * widgets); see docs/findings/subscreen-newgame.md. */
#define NG_BG_NAME "images/Background/spieleinstellungen.jpg"
#define NG_BG_SLOT 3

static void *g_ng_bg;       /* SGL texture handle for Vollansichtskarte800.bmp */
static int   g_ng_inited;

int subscreen_newgame_init(void)
{
    if (g_ng_inited) return g_ng_bg != NULL;
    g_ng_inited = 1;
    if (sgl_LoadTexture)
        g_ng_bg = ((sgl_LoadTexture_fn)sgl_LoadTexture)(NG_BG_NAME, NG_BG_SLOT, 0);
    fprintf(stderr, "[subscreen] New-Game (scene 3) init: bg=%p\n", g_ng_bg);
    return g_ng_bg != NULL;
}

void subscreen_newgame_render(void)
{
    if (!g_ng_bg) return;
    /* Full-screen opaque blit in the menu's 800x600 logical space (top-left
     * of the surface; the sub-screen runs at the menu resolution).  Mirrors
     * the menu-BG draw in main.c's per-frame block. */
    ((sgl_SetRenderSource_fn)sgl_SetRenderSource)((int)g_ng_bg);
    ((sgl_DrawBitmapRect_fn)sgl_DrawBitmapRect)(0, 0, 0, 0, NG_W, NG_H);
}

/* ── Back / Start button hit-test (the two wired widgets) ──────────────────
 *
 * Retail's "Game settings" screen has Back (bottom-left) and Start
 * (bottom-right) gold-pill buttons.  We don't RENDER them yet (text + alpha
 * widgets, deferred — see the header), but we hit-test their rectangles so a
 * replayed Start click drives the SUBSCREEN→INGAME world load: the transition
 * retail runs through the Single-Game controller's Start handler (the new-game
 * orchestrator FUN_00498760; docs/findings/save-load.md).  Rects measured off
 * the retail frame (studio newgame-subscreen frame_00034 — the gold pill
 * borders).  y is padded a few px past the border so the pill interior counts. */
#define NG_BTN_Y0   545
#define NG_BTN_Y1   580
#define NG_BACK_X0  456
#define NG_BACK_X1  600
#define NG_START_X0 617
#define NG_START_X1 761

int subscreen_newgame_hit(int x, int y)
{
    if (y < NG_BTN_Y0 || y > NG_BTN_Y1) return SUBSCREEN_HIT_NONE;
    if (x >= NG_BACK_X0  && x <= NG_BACK_X1)  return SUBSCREEN_HIT_BACK;
    if (x >= NG_START_X0 && x <= NG_START_X1) return SUBSCREEN_HIT_START;
    return SUBSCREEN_HIT_NONE;
}

void subscreen_newgame_shutdown(void)
{
    g_ng_bg = NULL;         /* renderer owns the texture; freed on teardown */
    g_ng_inited = 0;
}
