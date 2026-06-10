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

/* ── "Game settings" dialog text ───────────────────────────────────────────
 *
 * The full text payload of the new-game-setup dialog, drawn ON TOP of the
 * wood backdrop.  Retail composites it from the Single-Game controller's
 * draw (FUN_00498xxx, labels), the generic font-slot DrawString helper
 * (FUN_004c1780, values + buttons) and the title draw (FUN_0040ebxx, banner);
 * we don't reconstruct that MFC object — we replay the exact draws.
 *
 * Every (x, y, font, mode, color, string) below is RE'd live from retail's
 * scene-3 text trace (runs/scene3-oracle/text_trace.jsonl, SUBSCREEN frame
 * 216 — the settled, all-white canonical state).  The text path is the same
 * one the in-game top-bar uses (worldrender.c draw_topbar_text): per draw
 * SetConstantColor → SetFont → SetTextMode → DrawText; alignment mode 2 =
 * right-align (x is the right edge), mode 3 = center (x is the centre), via
 * the SGL DrawText impl (DLL FUN_0500edb0).  See
 * docs/findings/subscreen-newgame.md §"Game-settings text".
 *
 * Fonts: labels x493 are font 4 (tiepolo_bold24) right-aligned; values x625
 * and the buttons are font 2 (tiepolo_black20) centred; the banner is font 5
 * (elgreco72), drawn twice — a +2px semi-transparent-black drop shadow then
 * the white face.  The two text-input rows (First/Surname) have empty gold
 * pills on retail — no value text — so they have a label but no value here.
 * Values are the scenario defaults (new game, town 0 = Lübeck/"Luebeck",
 * starting year 1345, Shopkeeper difficulty); the port has no live controller
 * state, so they are the captured INGAME-entry constants — same fidelity
 * class as the in-game top-bar's window-stable strings. */
enum { NG_FONT_VALUE = 0, NG_FONT_LABEL = 1, NG_FONT_BANNER = 2 };

struct ng_text { short x, y; unsigned char font, mode; unsigned color; const char *s; };

static const struct ng_text g_ng_text[] = {
    /* banner — drop shadow (semi-transparent black, +2px) then white face */
    { 759, 13, NG_FONT_BANNER, 2, 0x90000000u, "Game settings" },
    { 757, 11, NG_FONT_BANNER, 2, 0xffffffffu, "Game settings" },
    /* field-row labels — font 4, white, right-aligned at x=493 */
    { 493, 115, NG_FONT_LABEL, 2, 0xffffffffu, "First name of trader" },
    { 493, 141, NG_FONT_LABEL, 2, 0xffffffffu, "Surname of trader" },
    { 493, 175, NG_FONT_LABEL, 2, 0xffffffffu, "Gender" },
    { 493, 223, NG_FONT_LABEL, 2, 0xffffffffu, "World map" },
    { 493, 261, NG_FONT_LABEL, 2, 0xffffffffu, "Home town" },
    { 493, 295, NG_FONT_LABEL, 2, 0xffffffffu, "Starting year" },
    { 493, 361, NG_FONT_LABEL, 2, 0xffffffffu, "Level of difficulty" },
    { 493, 433, NG_FONT_LABEL, 2, 0xffffffffu, "Objective conditions" },
    { 493, 499, NG_FONT_LABEL, 2, 0xffffffffu, "Game speed" },
    /* field values — font 2, white, centred at x=625 */
    { 625, 177, NG_FONT_VALUE, 3, 0xffffffffu, "male" },
    { 625, 225, NG_FONT_VALUE, 3, 0xffffffffu, "Standard Map" },
    { 625, 263, NG_FONT_VALUE, 3, 0xffffffffu, "Luebeck" },
    { 625, 297, NG_FONT_VALUE, 3, 0xffffffffu, "1345" },
    { 625, 363, NG_FONT_VALUE, 3, 0xffffffffu, "Shopkeeper" },
    { 625, 395, NG_FONT_VALUE, 3, 0xffffffffu, "Details" },
    { 625, 435, NG_FONT_VALUE, 3, 0xffffffffu, "none" },
    { 625, 501, NG_FONT_VALUE, 3, 0xffffffffu, "very slow" },
    /* Back / Start button labels — font 2, white, centred */
    { 527, 552, NG_FONT_VALUE, 3, 0xffffffffu, "Back" },
    { 688, 552, NG_FONT_VALUE, 3, 0xffffffffu, "Start" },
};

static void *g_ng_font[3];      /* [VALUE, LABEL, BANNER] = g_fonts[2,4,5]   */

void subscreen_newgame_set_fonts(void *f_value, void *f_label, void *f_banner)
{
    g_ng_font[NG_FONT_VALUE]  = f_value;
    g_ng_font[NG_FONT_LABEL]  = f_label;
    g_ng_font[NG_FONT_BANNER] = f_banner;
}

void subscreen_newgame_render_text(void)
{
    if (!sgl_SetFont || !sgl_SetTextMode || !sgl_DrawText || !sgl_SetConstantColor)
        return;

    int n = (int)(sizeof g_ng_text / sizeof g_ng_text[0]);
    for (int i = 0; i < n; i++) {
        const struct ng_text *t = &g_ng_text[i];
        void *font = g_ng_font[t->font];
        if (!font) continue;
        /* Retail sets the color per draw (the trace shows the banner shadow at
         * 0x90 alpha black, everything else opaque white), so we do too. */
        ((sgl_SetConstantColor_fn)sgl_SetConstantColor)(t->color);
        ((sgl_SetFont_fn)sgl_SetFont)(font);
        ((sgl_SetTextMode_fn)sgl_SetTextMode)(t->mode);
        ((sgl_DrawText_fn)sgl_DrawText)(t->x, t->y, t->s);
    }

    /* Leave the constant color opaque white — alpha-loaded textures modulate
     * by it, so don't poison the next consumer (the cursor blit).  Same
     * discipline as draw_topbar_text. */
    ((sgl_SetConstantColor_fn)sgl_SetConstantColor)(0xffffffffu);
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
