/* menu — M1 main-menu hover overlay + Exit click. See menu.h. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>

#include "sgl.h"
#include "cpr.h"
#include "menu.h"

#define MENU_W 800
#define MENU_H 600

/* Which CPR holds the menu assets (cwd = game dir at runtime). */
#define MENU_CPR "p2arch0_eng.cpr"
#define COLORMAP_NAME "images\\Options\\hmenu_colormap.bmp"
#define ATLAS_NAME    "images\\Options\\p_hmenu01.bmp"

/* p_hmenu01.bmp gold-label atlas layout — per item (top→bottom):
 * src=(0, sy), size w×h, screen dst (dx, dy). Captured from retail
 * (SetRenderSource+DrawBitmapRect trace); see docs/findings/main-menu.md. */
typedef struct { int w, h, dx, dy, sy; } atlas_item_t;
static const atlas_item_t ATLAS[8] = {
    /* 0 Tutorial    */ { 157, 55, 235, 185,   0 },
    /* 1 Campaign    */ { 191, 68, 208, 211,  55 },
    /* 2 Single Game */ { 246, 88, 180, 239, 123 },
    /* 3 Multiplayer */ { 235, 87, 148, 268, 211 },
    /* 4 Load Game   */ { 238, 94, 115, 300, 298 },
    /* 5 Options     */ { 169, 77,  80, 334, 393 },
    /* 6 Credits     */ { 165, 81,  41, 372, 470 },
    /* 7 Exit        */ { 112, 68,   0, 412, 551 },
};
static const char *ITEM_NAME[8] = {
    "Tutorial", "Campaign", "Single Game", "Multiplayer",
    "Load Game", "Options", "Credits", "Exit",
};

/* Hover gold animation.  The fade state machine now lives in the scene model
 * (src/menu_scene.c, Inc-4): selecting snaps the gold to full, de-selecting
 * ramps it down linearly over ~23 render frames (MENU_FADE_OUT_STEP).  This
 * module only owns the *assets* (colormap hit-test + the keyed overlay atlas)
 * and the per-layer blit (menu_gold_blit) the scene drives.
 *
 * Why the curve is a linear approximation, not byte-exact: retail's whole
 * per-frame menu render — including the gold fade — runs through
 * ddraw_Dll.dll's internal C2DAnimation path, which never calls the named SGL
 * exports per frame (directly measured 2026-06-02: a DLL-export probe over the
 * full hover→leave→fade window logged zero per-frame SetConstantColor/
 * DrawBitmapRect — findings/main-menu-scene-state.md §"Inc-4 RE", quirk #27).
 * The exact decrement is therefore inside the SGL DLL, unobservable from the
 * EXE and irrelevant to our explicit-draw drop-in; 255/23 is the faithful
 * achievable curve. */

static unsigned char *g_colormap   = NULL;   /* MENU_W*MENU_H, top-down, value=item|255 */
static void          *g_tex_atlas  = NULL;    /* sgl texture handle for p_hmenu01 */
static int            g_have_overlay = 0;     /* colormap + atlas both loaded */

/* Parse an uncompressed 8bpp BMP's pixel plane into a freshly malloc'd,
 * top-down index buffer of exactly w*h bytes (each byte = palette index).
 * Returns the buffer (caller frees) + sets *w,*h, or NULL on any mismatch. */
static unsigned char *parse_bmp8_indices(const unsigned char *bmp, int len,
                                         int *out_w, int *out_h)
{
    if (len < 54 || bmp[0] != 'B' || bmp[1] != 'M') return NULL;
    unsigned int off_bits;  memcpy(&off_bits, bmp + 10, 4);
    int width;              memcpy(&width,    bmp + 18, 4);
    int height;             memcpy(&height,   bmp + 22, 4);
    unsigned short bpp;     memcpy(&bpp,      bmp + 28, 2);
    unsigned int compress;  memcpy(&compress, bmp + 30, 4);
    if (bpp != 8 || compress != 0) return NULL;
    int top_down = 0;
    if (height < 0) { height = -height; top_down = 1; }
    if (width <= 0 || height <= 0 || off_bits >= (unsigned)len) return NULL;

    int row_stride = (width + 3) & ~3;            /* 4-byte aligned rows */
    if (off_bits + (unsigned)(row_stride * height) > (unsigned)len) return NULL;

    unsigned char *out = malloc((size_t)width * height);
    if (!out) return NULL;
    for (int y = 0; y < height; y++) {
        int src_row = top_down ? y : (height - 1 - y);   /* BMP is bottom-up */
        memcpy(out + (size_t)y * width,
               bmp + off_bits + (size_t)src_row * row_stride,
               (size_t)width);
    }
    *out_w = width; *out_h = height;
    return out;
}

int menu_init(void)
{
    if (g_have_overlay) return 1;

    /* 1. Colormap → CPU index plane. */
    if (cpr_load("archiver.dll")) {
        void *buf = NULL; int blen = 0;
        if (cpr_read_whole(MENU_CPR, COLORMAP_NAME, &buf, &blen)) {
            int w = 0, h = 0;
            unsigned char *idx = parse_bmp8_indices(buf, blen, &w, &h);
            free(buf);
            if (idx && w == MENU_W && h == MENU_H) {
                g_colormap = idx;
            } else {
                free(idx);
                fprintf(stderr, "[menu] colormap parse/size mismatch "
                        "(%dx%d, want %dx%d)\n", w, h, MENU_W, MENU_H);
            }
        }
    }

    /* 2. Gold-overlay atlas → magenta-keyed texture. sgl_SetColorKey sets
     *    the loader's key global; the texture ctor (FUN_05013500) keys it
     *    against the 8bpp palette (clearing alpha on matching entries) ONLY
     *    when (flags & 7) == 7 (loader line 13072), so we pass flags=7.
     *    Critically we DON'T poke the +0x37 blend byte: the loader sets it to
     *    1 for a keyed palettized texture, which is the blend that honours
     *    the palette color-key (magenta transparent) AND modulates by
     *    SetConstantColor for the fade. (Forcing 3 — the feather cursor's
     *    RGBA source-alpha index — renders the magenta opaque; verified by a
     *    +0x37 sweep, 2026-05-29.) */
    if (sgl_LoadTexture && sgl_SetColorKey) {
        ((unsigned int (*)(unsigned int))sgl_SetColorKey)(0xFF00FF);
        g_tex_atlas = ((sgl_LoadTexture_fn)sgl_LoadTexture)(ATLAS_NAME, 2, 7);
    }

    g_have_overlay = (g_colormap != NULL && g_tex_atlas != NULL);
    fprintf(stderr, "[menu] init: colormap=%p atlas=%p overlay=%s\n",
            (void *)g_colormap, g_tex_atlas, g_have_overlay ? "on" : "off");
    return g_have_overlay;
}

int menu_hit_test(int mx, int my)
{
    if (!g_colormap || mx < 0 || my < 0 || mx >= MENU_W || my >= MENU_H)
        return -1;
    int v = g_colormap[(size_t)my * MENU_W + mx];
    return (v < 8) ? v : -1;
}

void menu_gold_blit(int item, int is_gold, int alpha, const RECT *rect)
{
    (void)rect;                      /* atlas dst (below) is authoritative */
    /* Normal layer = baked into Hauptmenu.jpg → nothing to draw. Only the
     * gold layer rasterizes, and only while it has coverage (alpha>0). */
    if (!is_gold || alpha <= 0) return;
    if (!g_have_overlay || item < 0 || item >= 8) return;

    const atlas_item_t *a = &ATLAS[item];
    ((sgl_SetRenderSource_fn)sgl_SetRenderSource)((int)g_tex_atlas);
    /* ARGB: alpha in MSB, white RGB so the gold texel passes through
     * unmodulated in colour and only its coverage is scaled by alpha. */
    ((sgl_SetConstantColor_fn)sgl_SetConstantColor)(
        ((unsigned int)alpha << 24) | 0x00FFFFFF);
    ((sgl_DrawBitmapRect_fn)sgl_DrawBitmapRect)(
        0, a->sy, a->dx, a->dy, a->w, a->h);
}

/* Retail item → sub-screen dispatch, recovered pm12 (RE in
 * docs/findings/main-menu.md §"Click → sub-screen dispatch").  Retail's menu
 * dispatcher FUN_0042f4f0 (menu vtable[0x12c]) jump-tables the activated item
 * to scene_push(controller, scene_id):
 *     FUN_004b90e0(ctx=0x6da5f0, controller, scene_id)   // AddTail to scene list
 * then runs that controller modally (vtable[0x120] until -2) and pops it
 * (FUN_004b9150).  controller_va = the EXE global holding the sub-controller
 * object ptr; scene_id = retail's screen enum.  Wiring map for when the
 * target sub-screens exist in src/ (item 7 Exit needs no controller). */
typedef struct { unsigned controller_va; int scene_id; } menu_target_t;
static const menu_target_t MENU_TARGET[8] = {
    /* 0 Tutorial    */ { 0x6d9594, 10 },
    /* 1 Campaign    */ { 0x6cbb6c, 11 },
    /* 2 Single Game */ { 0x6d1c7c,  3 },   /* New-Game / city selection */
    /* 3 Multiplayer */ { 0x6cbb94,  5 },
    /* 4 Load Game   */ { 0x6cbb7c,  6 },
    /* 5 Options     */ { 0x6cbdf0,  2 },
    /* 6 Credits     */ { 0x6cbaa4,  9 },
    /* 7 Exit        */ { 0,        -5 },   /* returns exit code, no scene push */
};

static menu_scene_push_fn g_scene_push;

void menu_set_scene_push(menu_scene_push_fn fn) { g_scene_push = fn; }

void menu_on_click(int mx, int my)
{
    int item = menu_hit_test(mx, my);
    if (item < 0) return;
    if (item == 7) {                 /* Exit — quits immediately, no dialog */
        fprintf(stderr, "[menu] Exit clicked → PostQuitMessage\n");
        PostQuitMessage(0);
        return;
    }
    /* Items 0-6 hand off to their target sub-screen via the port's scene_push
     * (retail FUN_0042f4f0 jump-table → scene_push(controller, sceneId)).  The
     * handler decides what's renderable (today: scene 3 = Single Game). */
    if (g_scene_push) {
        g_scene_push(item, MENU_TARGET[item].controller_va,
                     MENU_TARGET[item].scene_id);
        return;
    }
    /* No handler registered (headless / host paths): log the recovered target
     * so the trace still shows where retail would have gone. */
    fprintf(stderr, "[menu] click on '%s' (item %d) → retail scene_push("
            "[0x%06x], scene_id=%d) — no scene_push handler (stub)\n",
            ITEM_NAME[item], item,
            MENU_TARGET[item].controller_va, MENU_TARGET[item].scene_id);
}

void menu_shutdown(void)
{
    free(g_colormap); g_colormap = NULL;
    g_tex_atlas = NULL;            /* renderer owns the texture; freed on teardown */
    g_have_overlay = 0;
}
