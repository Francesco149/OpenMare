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

/* Hover gold animation — APPROXIMATION of retail, pending a faithful RE.
 *
 * Measured port↔retail (2026-06-02, autonomous-leave SGL/pixel capture;
 * findings/main-menu.md §"Hover animation model"): retail
 *   - **snaps on** to full gold in ~1 frame on hover (no ramp),
 *   - **holds** full while hovered,
 *   - **fades out linearly** to black over ~23 frames (~460 ms at 50 fps)
 *     on leave (autonomous — no further input needed).
 * Gold blends over the black baked label, so measured pixel intensity ∝ alpha;
 * the linear ~23-frame fit is faithful in shape, but the EXACT per-frame
 * decrement is the engine's and is NOT yet recovered: it lives in the menu
 * node's `vtable+0xd4` handler (CView object model, un-RE'd) and the gold
 * rasterizes through an *internal* ddraw_Dll.dll path (the SGL exports +
 * engine import thunks carry no per-frame SetConstantColor for it — verified
 * by Frida, only init/teardown surface). TODO: drill the real constant once
 * the CView object model / SGL-internal draw is RE'd, then replace 255/23.
 */
#define FADE_OUT_STEP 11   /* 255/11 ≈ 23 frames — retail's measured leave decay */

static unsigned char *g_colormap   = NULL;   /* MENU_W*MENU_H, top-down, value=item|255 */
static void          *g_tex_atlas  = NULL;    /* sgl texture handle for p_hmenu01 */
static int            g_alpha[8]    = {0};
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

void menu_draw(int hovered)
{
    if (!g_have_overlay) return;
    ((sgl_SetRenderSource_fn)sgl_SetRenderSource)((int)g_tex_atlas);
    for (int i = 0; i < 8; i++) {
        if (i == hovered) {
            g_alpha[i] = 255;                 /* snap on (retail is instant) */
        } else {
            g_alpha[i] -= FADE_OUT_STEP; if (g_alpha[i] < 0) g_alpha[i] = 0;
        }
        if (g_alpha[i] <= 0) continue;
        /* ARGB: alpha in MSB, white RGB so the gold texel passes through
         * unmodulated in colour and only its coverage is scaled by alpha. */
        ((sgl_SetConstantColor_fn)sgl_SetConstantColor)(
            ((unsigned int)g_alpha[i] << 24) | 0x00FFFFFF);
        const atlas_item_t *a = &ATLAS[i];
        ((sgl_DrawBitmapRect_fn)sgl_DrawBitmapRect)(
            0, a->sy, a->dx, a->dy, a->w, a->h);
    }
}

void menu_on_click(int mx, int my)
{
    int item = menu_hit_test(mx, my);
    if (item < 0) return;
    if (item == 7) {                 /* Exit — quits immediately, no dialog */
        fprintf(stderr, "[menu] Exit clicked → PostQuitMessage\n");
        PostQuitMessage(0);
        return;
    }
    fprintf(stderr, "[menu] click on '%s' (item %d) — target screen not yet "
            "ported (stub)\n", ITEM_NAME[item], item);
}

void menu_shutdown(void)
{
    free(g_colormap); g_colormap = NULL;
    g_tex_atlas = NULL;            /* renderer owns the texture; freed on teardown */
    g_have_overlay = 0;
    memset(g_alpha, 0, sizeof g_alpha);
}
