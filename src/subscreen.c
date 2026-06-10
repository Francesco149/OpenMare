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

void subscreen_newgame_shutdown(void)
{
    g_ng_bg = NULL;         /* renderer owns the texture; freed on teardown */
    g_ng_inited = 0;
}
