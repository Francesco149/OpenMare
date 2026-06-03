/*
 * minimap.c — in-game panel minimap (M2 dynamic widget).  See minimap.h and
 * docs/findings/ingame-minimap.md.
 *
 * INCOMPLETE — renders only the .aim OVERLAY, not the terrain (RE pm35,
 * 2026-06-03).  Re-reading the build FUN_0059ceb0's decompile
 * (docs/decompiled/by-address/59ceb0.c) showed it wraps the .aim stretch this
 * file reproduces in TWO calls to FUN_0059ca00 (lines 31 + 54) — and
 * FUN_0059ca00 is the REAL minimap terrain renderer: a CPU per-grid-cell
 * colorizer that Locks the display surface (this+0x94 == this[0x25]) and pokes
 * an ARGB color per cell, chosen by the cell's terrain-type code
 * (objtable[cellval]->vtable[0x50]() → a ~106-case color switch, terrain rows
 * via FUN_005303c0's 0x650-stride record table).  The green terrain you see in
 * the panel is THAT, not the .aim.  The .aim (a tan/teal overview bitmap) is
 * composited between the two colorize passes as a detail overlay.  This file
 * ports only the .aim middle (stretch+LUT+composite+box), so on its own it
 * paints the tan overlay without the green terrain underneath — a placeholder.
 *
 * This corrects pm34's "the green is the .aim's 0x5000010→flag-0 blit-out
 * palette" reconciliation: pm34's draw-census found 0 SGL draws to the surface
 * because FUN_0059ca00 writes via a CPU Lock+poke (not a draw/blit export), so
 * the census never saw it.  pm34's other claim — the minimap is a STATIC
 * town-load build product, not a live per-frame render — still holds (the
 * colorize passes are part of that one-time build).  See
 * docs/findings/ingame-minimap.md §pm35.
 *
 *   BUILD  FUN_0059ceb0:  FUN_0059ca00(0) colorize  →  load iso/towns/<town>.aim
 *          → stretch 272×155 into a (grid_w*2+1)×grid_h surface → MINIMAP_LUT
 *          recolor → blit onto display  →  FUN_0059ca00(1) colorize.
 *          ▸ TODO: port FUN_0059ca00 (the terrain colorizer) — that lands the
 *            green.  Needs the tile→terrain-type accessor (vtable[0x50]) + the
 *            color switch; the two grid layers are already loaded (world.h
 *            this+0xc308[2]).
 *   DRAW   FUN_0059c590:  composite displayed → panel (panel+25,42); gray
 *          viewport box.  Markers deferred (need the live sim object list).
 *
 * The 256-entry recolor LUT is runtime-built (minimap_widget+0xc4), not in the
 * EXE image; it is dumped live and baked in below (MINIMAP_LUT).
 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "minimap.h"
#include "sgl.h"

/* In-game frame geometry (shared with worldrender.c). */
#define PANEL_W     284
#define TOPBAR_H    42
#define MM_INSET_X  25      /* composite x within the panel: panel+25 (=1021 @1280) */

/* Viewport box, as deltas off the composite origin (mm_x, mm_y).  The confirmed
 * live retail box for town 0 @ 1280 is (1139,90)–(1200,181) with the composite
 * at (1021,42) (findings/ingame-minimap.md), i.e. these deltas.  The box is the
 * camera's visible region projected into minimap space:
 *     bx = mm_x + 1 + comp_w*2*col / (grid_w*2+1)   ≈ mm_x + 2·col
 *     by = mm_y + 1 + comp_h*row   / (grid_h-1)      ≈ mm_y + row
 * over col∈[scroll_col, scroll_col+vp_w/tile_w], row∈[scroll_row, +vp_h/half_h].
 * The drop-in pins the town-0 @1280 scroll (worldrender SCROLL_ROW=48/COL=59),
 * so the box is hardcoded to the matching live coords; generalize via the
 * formula above once framing derives from the live camera. */
#define BOX_DX0  118
#define BOX_DY0  48
#define BOX_DX1  178
#define BOX_DY1  138

/* 256-entry recolor LUT — minimap widget +0xc4, dumped live from the build
 * (FUN_0059ceb0) at town-load via tools/frida_capture.py --minimap-trace
 * (kind:"mmlut", agent installMinimapBlitTrace).  Run: runs/minimap/lut-dump/
 * (minimap_lut.bin), town 0, no-winter, 2026-06-03.  Maps the SGL-quantized
 * 8-bit source index → the minimap display palette index. */
static const uint8_t MINIMAP_LUT[256] = {
    0x5d, 0x5d, 0x5d, 0x5d, 0x5d, 0x5d, 0x5d, 0x5d, 0x5d, 0x5d, 0x5d, 0x5d, 0x5d, 0x5c, 0x5c, 0x5c,
    0x5c, 0x5c, 0x5c, 0x5c, 0x5c, 0x5c, 0x5c, 0x5c, 0x5c, 0x5c, 0x5b, 0x5b, 0x5b, 0x5b, 0x5b, 0x5b,
    0x5b, 0x5b, 0x5b, 0x5b, 0x5b, 0x5b, 0x5b, 0x5a, 0x5a, 0x5a, 0x5a, 0x5a, 0x5a, 0x5a, 0x5a, 0x5a,
    0x5a, 0x5a, 0x5a, 0x5a, 0x59, 0x59, 0x59, 0x59, 0x59, 0x59, 0x59, 0x59, 0x59, 0x59, 0x59, 0x59,
    0x59, 0x58, 0x58, 0x58, 0x58, 0x58, 0x58, 0x58, 0x58, 0x58, 0x58, 0x58, 0x58, 0x58, 0x57, 0x57,
    0x57, 0x57, 0x57, 0x57, 0x57, 0x57, 0x57, 0x57, 0x57, 0x57, 0x57, 0x56, 0x56, 0x5d, 0x5e, 0x5f,
    0x60, 0x61, 0x62, 0x63, 0x64, 0x65, 0x66, 0x67, 0x68, 0x69, 0x6a, 0x6b, 0x6c, 0x6d, 0x6e, 0x6f,
    0x70, 0x71, 0x72, 0x73, 0x74, 0x75, 0x76, 0x77, 0x78, 0x79, 0x7a, 0x7b, 0x7c, 0x7d, 0x7e, 0x7f,
    0x80, 0x81, 0x82, 0x83, 0x84, 0x85, 0x86, 0x87, 0x88, 0x89, 0x8a, 0x8b, 0x8c, 0x8d, 0x8e, 0x8f,
    0x90, 0x91, 0x92, 0x93, 0x94, 0x95, 0x96, 0x97, 0x98, 0xa4, 0xa4, 0xa4, 0xa5, 0xa5, 0xa5, 0xa5,
    0xa5, 0xa5, 0xa5, 0xa5, 0xa5, 0xa5, 0xa5, 0xa5, 0xa5, 0xa6, 0xa6, 0xa6, 0xa6, 0xa6, 0xa6, 0xa6,
    0xa6, 0xa6, 0xa6, 0xa6, 0xa6, 0xa6, 0xa7, 0xa7, 0xa7, 0xa7, 0xa7, 0xa7, 0xa7, 0xa7, 0xa7, 0xa7,
    0xa7, 0xa7, 0xa7, 0xa8, 0xa8, 0xa8, 0xa8, 0xa8, 0xa8, 0xa8, 0xa8, 0xa8, 0xa8, 0xa8, 0xa8, 0xa8,
    0xa9, 0xa9, 0xa9, 0xa9, 0xa9, 0xa9, 0xa9, 0xa9, 0xa9, 0xa9, 0xa9, 0xa9, 0xa9, 0xaa, 0xaa, 0xaa,
    0xaa, 0xaa, 0xaa, 0xaa, 0xaa, 0xaa, 0xaa, 0xaa, 0xaa, 0xaa, 0xab, 0xab, 0xab, 0xab, 0xab, 0xab,
    0xab, 0xab, 0xab, 0xab, 0xab, 0xab, 0xab, 0xac, 0xac, 0xac, 0xac, 0xac, 0xac, 0xac, 0xac, 0xac,
};

#define SRC_FLAGS   0x5000010u   /* FUN_0058f1b0 source-load + 8-bit working flag */

static void *g_disp;     /* displayed 32-bit surface (composited each frame)  */
static void *g_src;      /* loaded .aim source surface (kept; freed at shutdown) */
static int   g_comp_w;   /* = grid_w*2 + 1  (257 for town 0)                  */
static int   g_comp_h;   /* = grid_h        (226 for town 0)                  */
static int   g_built;

int minimap_build(int container, unsigned town, int grid_w, int grid_h,
                  minimap_log_fn log)
{
    if (g_built) return 1;
    if (!sgl_CreateMemoryTexture || !sgl_FreeMemoryTexture ||
        !sgl_LoadMemoryTexture || !sgl_StretchBitmapRect || !sgl_DrawBitmapRect ||
        !sgl_SetRenderSource || !sgl_SetRenderDest || !sgl_SetConstantColor ||
        !sgl_LockTexture || !sgl_UnlockTexture) {
        if (log) log("minimap_build: required SGL slots missing");
        return 0;
    }

    g_comp_w = grid_w * 2 + 1;
    g_comp_h = grid_h;

    char path[64];
    snprintf(path, sizeof path, "iso/towns/%u.aim", town);

    int prior_arc = 0;
    if (sgl_SetArchive) prior_arc = ((sgl_SetArchive_fn)sgl_SetArchive)(container);

    g_src  = ((sgl_LoadMemoryTexture_fn)sgl_LoadMemoryTexture)(path, SRC_FLAGS);
    if (!g_src) {
        if (sgl_SetArchive) ((sgl_SetArchive_fn)sgl_SetArchive)(prior_arc);
        if (log) log("minimap_build: load '%s' failed", path);
        return 0;
    }

    /* Source dims for the stretch (FUN_004bbb20 GetTextureInfo → out[0]=w,[1]=h). */
    int info[8] = {0};
    if (sgl_GetTextureInfo) ((sgl_GetTextureInfo_fn)sgl_GetTextureInfo)(g_src, info);
    int src_w = info[0] ? info[0] : 272;
    int src_h = info[1] ? info[1] : 155;

    int saved_clip = 0;
    if (sgl_Set2dClippingMode)
        saved_clip = ((sgl_Set2dClippingMode_fn)sgl_Set2dClippingMode)(0);

    ((sgl_SetRenderSource_fn)sgl_SetRenderSource)((int)(intptr_t)g_src);
    ((sgl_SetConstantColor_fn)sgl_SetConstantColor)(0xffffffffu);

    /* Two surfaces, mirroring FUN_0059ceb0:
     *   work  (flag 0x5000010) = lockable system-memory 32-bit scratch — the
     *         stretch target + CPU LUT-recolor surface.
     *   g_disp (flag 0)        = the displayed surface, composited each frame.
     * The recolored work is then blit 1:1 into g_disp.  This must run OUTSIDE
     * the per-frame Begin3D bracket: the stretch into the sysmem `work` works
     * inside it, but the work→g_disp blit (a render to a vidmem offscreen
     * surface) lands all-zero while Begin3D holds the 3D target — so the caller
     * builds once before Begin3D. */
    g_disp = ((sgl_CreateMemoryTexture_fn)sgl_CreateMemoryTexture)(
        g_comp_w, g_comp_h, SRC_FLAGS);
    if (!g_disp) {
        if (sgl_Set2dClippingMode)
            ((sgl_Set2dClippingMode_fn)sgl_Set2dClippingMode)(saved_clip);
        if (sgl_SetArchive) ((sgl_SetArchive_fn)sgl_SetArchive)(prior_arc);
        if (log) log("minimap_build: displayed-surface alloc failed");
        return 0;
    }
    ((sgl_SetRenderDest_fn)sgl_SetRenderDest)((int)(intptr_t)g_disp);

    int saved_flags = 0;
    if (sgl_ChangeTextureFlags)
        saved_flags = ((sgl_ChangeTextureFlags_fn)sgl_ChangeTextureFlags)(g_src, 0);
    ((sgl_StretchBitmapRect_fn)sgl_StretchBitmapRect)(
        0, 0, 0, 0, src_w, src_h, g_comp_w, g_comp_h);
    if (sgl_ChangeTextureFlags)
        ((sgl_ChangeTextureFlags_fn)sgl_ChangeTextureFlags)(g_src, (uint32_t)saved_flags);

    uintptr_t lk[8] = {0};
    ((sgl_LockTexture_fn)sgl_LockTexture)(g_disp, lk, 3);
    uint8_t *base  = (uint8_t *)lk[0];
    int      pitch = (int)lk[4];
    if (base && pitch > 0) {
        uint8_t *end = base + (size_t)g_comp_h * (size_t)pitch;
        for (uint8_t *p = base; p < end; p++) *p = MINIMAP_LUT[*p];
    }
    ((sgl_UnlockTexture_fn)sgl_UnlockTexture)(g_disp);

    if (sgl_Set2dClippingMode)
        ((sgl_Set2dClippingMode_fn)sgl_Set2dClippingMode)(saved_clip);
    if (sgl_SetArchive) ((sgl_SetArchive_fn)sgl_SetArchive)(prior_arc);

    /* Rebind the secondary (-1) — the render target the terrain blits use. */
    ((sgl_SetRenderDest_fn)sgl_SetRenderDest)(-1);

    g_built = 1;
    if (log) log("minimap_build: %dx%d displayed from %s (src %dx%d, pitch %d)",
                 g_comp_w, g_comp_h, path, src_w, src_h, pitch);
    return 1;
}

void minimap_draw(int screen_w, int screen_h)
{
    (void)screen_h;
    if (!g_built || !g_disp) return;
    if (!sgl_SetRenderSource || !sgl_DrawBitmapRect || !sgl_FillSolidRect ||
        !sgl_SetConstantColor)
        return;

    int panel = screen_w - PANEL_W;
    int mm_x  = panel + MM_INSET_X;   /* 1021 @ 1280 */
    int mm_y  = TOPBAR_H;             /* 42 */

    /* Composite the displayed minimap surface into the panel (no scale). */
    ((sgl_SetConstantColor_fn)sgl_SetConstantColor)(0xffffffffu);
    ((sgl_SetRenderSource_fn)sgl_SetRenderSource)((int)(intptr_t)g_disp);
    ((sgl_DrawBitmapRect_fn)sgl_DrawBitmapRect)(0, 0, mm_x, mm_y, g_comp_w, g_comp_h);

    /* Gray viewport box (4 one-pixel edges via FillSolidRect — the line helper
     * FUN_004bd680 reduces to FillSolidRect for axis-aligned edges). */
    int bx0 = mm_x + BOX_DX0, by0 = mm_y + BOX_DY0;
    int bx1 = mm_x + BOX_DX1, by1 = mm_y + BOX_DY1;
    ((sgl_SetConstantColor_fn)sgl_SetConstantColor)(0xff646464u);
    ((sgl_FillSolidRect_fn)sgl_FillSolidRect)(bx0, by0, bx1 - bx0 + 1, 1);  /* top    */
    ((sgl_FillSolidRect_fn)sgl_FillSolidRect)(bx1, by0, 1, by1 - by0 + 1);  /* right  */
    ((sgl_FillSolidRect_fn)sgl_FillSolidRect)(bx0, by1, bx1 - bx0 + 1, 1);  /* bottom */
    ((sgl_FillSolidRect_fn)sgl_FillSolidRect)(bx0, by0, 1, by1 - by0 + 1);  /* left   */

    /* Markers deferred: the per-node 3×3 dots walk the live sim object list at
     * DAT_006e2d50, which the static --render-town world does not populate. */
}

void minimap_shutdown(void)
{
    if (sgl_FreeMemoryTexture) {
        if (g_disp) ((sgl_FreeMemoryTexture_fn)sgl_FreeMemoryTexture)(g_disp);
        if (g_src)  ((sgl_FreeMemoryTexture_fn)sgl_FreeMemoryTexture)(g_src);
    }
    g_disp = g_src = NULL;
    g_comp_w = g_comp_h = 0;
    g_built = 0;
}
