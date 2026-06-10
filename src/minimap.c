/*
 * minimap.c — in-game panel minimap (M2 dynamic widget).  See minimap.h and
 * docs/findings/ingame-minimap.md.
 *
 * TERRAIN colorizer — port of FUN_0059ca00 (the real minimap terrain renderer,
 * RE pm35 2026-06-03).  The build FUN_0059ceb0 creates a flag-0 32-bit display
 * surface sized (grid_w*2+1) × grid_h, then paints terrain into it by a CPU
 * per-grid-cell colorize:
 *
 *   disp = CreateMemoryTexture(grid_w*2+1, grid_h, 0)   // 32-bit ARGB
 *   FUN_0059ca00(0)                 // colorize from .town layer 0  → disp
 *   if (.aim present) { stretch .aim → LUT → MODULATE2X over disp }  // pm48
 *   FUN_0059ca00(1)                 // colorize from .town layer 1  → disp
 *
 * FUN_0059ca00 walks the world grid (DAT_006e51ac: +0xc314 cols × +0xc318 rows,
 * the two tile layers at +0xc308[param]), and per non-zero cell reads the
 * terrain-type code via objtable[cell]->vtable[0x50]() (FUN_00552ad0 =
 * *(byte*)(sprite-0xf) = the sprite-class param), then a ~106-case switch maps
 * the code → a fixed ARGB color (default 0xFF5A832D grass-green; 0xe→water-blue;
 * roads, trees, …).  It pokes 2 px per grid column (the surface is 2·w+1 wide),
 * with the odd/even row stagger that gives the iso diamond edges.  Cells whose
 * tile id is 0 are skipped (left as-is).
 *
 * The port reuses worldrender's tile table as the objtable: worldrender_tile_type
 * (tile) returns the same param vtable[0x50] would (both read the `.let` @4) —
 * see docs/findings/save-load.md (the `this+0x98` tile-sprite table) and
 * ingame-minimap.md §pm35.  The two `.town` layers come straight from the loaded
 * world (world_t.town.layer[0/1]).
 *
 * The `.aim` detail overlay IS now composited (pm48): rather than the engine's
 * GPU work→display blit (which lands all-zero outside a render context — the
 * abandoned pm34/35 two-surface path), the port does the equivalent on the CPU
 * in the same locked buffer — a per-pixel MODULATE2X of the LUT'd, channel-
 * swapped, stretched .aim over the colorize base.  See overlay_aim/modulate_aim
 * and ingame-minimap.md §"The `.aim` overlay pipeline — SOLVED (pm48)".
 *
 * DEVIATIONS from retail (documented):
 *   - The surface is pre-cleared to the deep-water color (0xFF004841, the
 *     switch's low-param "void/sea" color) so tile-0 gaps (map border) read as
 *     sea rather than the uninitialised/transparent black retail's `.aim` base
 *     would otherwise cover.
 *   - Building/town-marker switch cases (0x12/0x13 town colors; 0x2a–0x69 via
 *     FUN_005303c0's record table) are stubbed to the default: those type codes
 *     never appear in the `.town` terrain layers (save-load.md — layers carry
 *     only terrain params 14/15/16/17/20/23/24/26/28/40 + tile-0 markers).
 *
 *   DRAW   FUN_0059c590:  composite displayed → panel (panel+25,42); gray
 *          viewport box.  Markers deferred (need the live sim object list).
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "minimap.h"
#include "town.h"
#include "arc.h"
#include "sgl.h"
#include "sgl_alpha.h"

/* In-game frame geometry (shared with worldrender.c). */
#define PANEL_W     284
#define TOPBAR_H    42
#define MM_INSET_X  25      /* composite x within the panel: panel+25 (=1021 @1280) */

/* Viewport box — retail computes the corners from the WORLD's scroll fields
 * each time the scroll changes (FUN_0059d400, the box updater):
 *     x1 = dst_x + (scroll_col · comp_w·2) / (grid_w·2 + 1)
 *     y1 = dst_y + (scroll_row · comp_h)   / (grid_h − 1)
 *     x2 = x1 + (vis_cols · comp_w·2) / (grid_w·2 + 1)
 *     y2 = y1 + ((vis_rows − 1) · comp_h) / (grid_h − 1)
 * where scroll_row/col = world+0xc640/+0xc644 (the LIVE world scroll: 48,59
 * for the canonical town-0 state) and vis_cols/vis_rows are the camera's
 * visible-extent helpers FUN_00593bf0/3b70 (ceil(viewport/tile) forms).  At
 * 1280x1024 they evaluate to 30 and 91; with grid 128×226 and the composite
 * 257×226 @ (1021,42) the corners land (1139,90)–(1199,180) — matching the
 * mmdraw probe.  (An older findings line said (1200,181); the formula and
 * the probe agree on (1199,180).)
 *
 * vis values are resolution-derived constants until the port has a live
 * camera object; the scroll comes in via minimap_set_view (world cell —
 * note the world scroll row = render-origin row + 1, the 47↔48 provenance
 * gap in save-load.md). */
#define MM_GRID_W   128
#define MM_GRID_H   226
#define MM_VIS_COLS 30   /* FUN_00593bf0 @ 1280x1024 */
#define MM_VIS_ROWS 91   /* FUN_00593b70 @ 1280x1024 */

static int g_view_row = 48, g_view_col = 59;   /* world scroll (canonical town-0) */

void minimap_set_view(int world_row, int world_col)
{
    g_view_row = world_row;
    g_view_col = world_col;
}

/* Deep-water / "void" base — the switch's low-param group color (-0xffb7bf),
 * used to pre-clear the surface so map-border gaps don't read black. */
#define MM_SEA   0xFF004841u

/* ── Carved wood frame — the minimap border (screenGame.ini [GAMESCREEN0]
 * Linker/Rechter/Oberer/UntererRandKarte = anims 59..62).  Each anim is one
 * Frame0=TEXID subframe ... w h: left/right share TEX20 (Hauptscreen_RahmenHoch
 * .tga, a 19×204 two-subframe atlas), top/bottom share TEX21 (Hauptscreen_
 * RahmenQuer.tga, 260×23).  Positions are the confirmed retail @1280 values
 * (findings/ingame-minimap.md "Carved frame"), expressed resolution-independent
 * off the panel origin: the frame outer box is a fixed 260×227 rect at
 * (panel+24, 42) wrapping the minimap composite, so its edge strips overlay the
 * composite's top/bottom/left/right rows.  Drawn last (over the composite + the
 * viewport box), with true source-alpha.
 *
 * The TGAs are UseAlpha=true with a ~26 % soft-alpha bevel along the inner
 * edge.  Drawn via `sgl_blit_alpha` (pm49) — the CPU source-alpha "over" lerp
 * into the secondary (engine-quirks #22; `sgl_DrawBitmapRect` is additive-only
 * and can't lerp) — so the bevel now FADES into the minimap beneath it,
 * matching retail's soft inner shadow instead of the crisp opaque edge the
 * additive path drew. */
#define FRAME_X_OFF  24      /* outer-left = panel + 24 (= mm_x − 1, = screen_w−260) */
#define FRAME_Y      TOPBAR_H /* outer-top = the 42px top bar bottom               */

static const char *const g_frame_file[2] = {
    "images/Hauptscreen_RahmenHoch.tga",   /* [0] left + right (vertical)   */
    "images/Hauptscreen_RahmenQuer.tga",   /* [1] top + bottom (horizontal) */
};
static void *g_frame_tex[2];               /* loaded texture handles (cached) */

/* dx is panel-relative; dy is FRAME_Y-relative; (sx,sy) the atlas subframe. */
static const struct { int tex, sx, sy, w, h, dx, dy; } g_frame[4] = {
    { 1, 0, 0,  260, 11,  FRAME_X_OFF,        0   },   /* ObererRandKarte  (top)    */
    { 1, 0, 11, 260, 12,  FRAME_X_OFF,        215 },   /* UntererRandKarte (bottom) */
    { 0, 0, 0,  9,   204, FRAME_X_OFF,        11  },   /* LinkerRandKarte  (left)   */
    { 0, 9, 0,  10,  204, FRAME_X_OFF + 250,  11  },   /* RechterRandKarte (right)  */
};

static void *g_disp;     /* displayed 32-bit surface (composited each frame)  */
static int   g_comp_w;   /* = grid_w*2 + 1  (257 for town 0)                  */
static int   g_comp_h;   /* = grid_h        (226 for town 0)                  */
static int   g_built;
static int   g_container;  /* archiver.dll container for the frame-TGA loads  */

static void draw_frame(int panel);

/* ── the FUN_0059ca00 / FUN_0059d780 color switch ─────────────────────────
 * type code 0x00–0x69 → ARGB.  `cur` is the existing pixel (case 0xf keeps it).
 * Negative literals from the decompile resolved to ARGB (e.g. -0xa57cd3 =
 * 0xFF5A832D).  type < 0 (no descriptor) falls to the grass default. */
static uint32_t type_color(int type, uint32_t cur)
{
    switch (type) {
    case 0x00: case 0x01: case 0x02: case 0x03: case 0x04: case 0x05:
    case 0x06: case 0x07: case 0x08: case 0x09: case 0x0a: case 0x0b:
    case 0x15: case 0x16: case 0x1b: case 0x29: case 0x2e: case 0x2f:
    case 0x30: case 0x31: case 0x37: case 0x52:
        return 0xFF004841u;                /* sea / void                      */
    case 0x0e: return 0xFF226192u;         /* water-blue                      */
    case 0x0f: return cur;                 /* passthrough (keep underlying)   */
    case 0x10: case 0x17: case 0x18:
        return 0xFFAB9F8Cu;                /* road / paving (tan-gray)        */
    case 0x14: return 0xFF1C5D19u;         /* tree / bush (dark green)        */
    case 0x2c: return 0xFF0A0099u;
    case 0x2d: return 0xFF930012u;
    /* 0x12/0x13 town markers (own-town vs other), 0x2a–0x69 buildings via
     * FUN_005303c0 — never appear in `.town` terrain layers; default below. */
    default:   return 0xFF5A832Du;         /* grass-green (switch default)    */
    }
}

/* Write/read one pixel honouring the locked surface's bpp (4=ARGB, 2=565,
 * 1=indexed).  The colorizer writes ARGB; convert down for narrower surfaces. */
static void put_px(uint8_t *row, int x, int bpp, uint32_t argb)
{
    if (bpp >= 4) { ((uint32_t *)row)[x] = argb; return; }
    if (bpp == 2) {
        uint32_t r = (argb >> 16) & 0xff, g = (argb >> 8) & 0xff, b = argb & 0xff;
        ((uint16_t *)row)[x] = (uint16_t)(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
        return;
    }
    row[x] = (uint8_t)argb;
}

static uint32_t get_px(uint8_t *row, int x, int bpp)
{
    if (bpp >= 4) return ((uint32_t *)row)[x];
    if (bpp == 2) {
        uint16_t v = ((uint16_t *)row)[x];
        uint32_t r = (v >> 11) & 0x1f, g = (v >> 5) & 0x3f, b = v & 0x1f;
        return 0xFF000000u | (r << 19) | (g << 10) | (b << 3);
    }
    return row[x];
}

/* ── the `.aim` detail overlay — MODULATE2X (pm48) ────────────────────────
 * The build (FUN_0059ceb0) blits the per-town `iso\towns\<idx>.aim` painting
 * BETWEEN colorize(0) and colorize(1), as a D3D MODULATE2X over the colorize
 * base (out = 2·src·dst/255).  So the displayed mottle is the LUT'd .aim
 * *modulating* the flat per-cell terrain color, not replacing it.  Verified
 * offline to mean-abs 0.94 / 99.7 % of water px < 8 against the built-surface
 * dump (tools/analyze/aim_residual.py; ground truth runs/mmdisp/).  Two
 * alignment facts that the verification pinned and the port must honour:
 *   - NO vertical flip: the engine consumes the .aim in its native (file)
 *     row order; the built surface is in that order too.
 *   - Channels are read B,G,R: displayed R uses .aim file byte 2, G byte 1,
 *     B byte 0.  (The "RGB888" file is consumed BGR by the SGL loader/blit.)
 * Nearest stretch, centre sampling (the variant that maximised the fit). */

/* The recolor LUT = the CTownMap ctor contrast curve (FUN_0059c200): darks
 * compress into 86..93, mids pass, brights compress into 164..172.  Generated
 * here, verified byte-identical to the live widget+0xc4 dump (runs/mmdisp). */
static void build_lut(uint8_t lut[256])
{
    for (int i = 0; i < 256; i++) {
        if (i < 0x5d)       lut[i] = (uint8_t)(0x5d - i / 13);
        else if (i <= 0x98) lut[i] = (uint8_t)i;
        else                lut[i] = (uint8_t)(i / 13 - 0x67);
    }
}

/* MODULATE2X the locked display surface by the LUT'd, channel-swapped,
 * nearest-stretched .aim.  `aim` is aw·ah RGB888 (file byte order); `aw/ah`
 * come from the header (u32 @0x2f / @0x33).  Runs over the whole surface (the
 * engine's blit covers it all); colorize(1) overpaints layer-1 cells after. */
static void modulate_aim(uint8_t *base, int stride, int bpp,
                         const uint8_t *aim, int aw, int ah,
                         const uint8_t *lut)
{
    for (int y = 0; y < g_comp_h; y++) {
        int sy = ((y * 2 + 1) * ah) / (g_comp_h * 2);   /* centre sample */
        if (sy >= ah) sy = ah - 1;
        uint8_t *row = base + (size_t)y * stride;
        const uint8_t *arow = aim + (size_t)sy * aw * 3;
        for (int x = 0; x < g_comp_w; x++) {
            int sx = ((x * 2 + 1) * aw) / (g_comp_w * 2);
            if (sx >= aw) sx = aw - 1;
            const uint8_t *ap = arow + (size_t)sx * 3;  /* file bytes [0][1][2] */
            uint32_t la_r = lut[ap[2]], la_g = lut[ap[1]], la_b = lut[ap[0]];
            uint32_t cur = get_px(row, x, bpp);
            uint32_t r = 2 * la_r * ((cur >> 16) & 0xff) / 255;
            uint32_t g = 2 * la_g * ((cur >>  8) & 0xff) / 255;
            uint32_t b = 2 * la_b * ( cur        & 0xff) / 255;
            if (r > 255) r = 255;
            if (g > 255) g = 255;
            if (b > 255) b = 255;
            put_px(row, x, bpp, 0xFF000000u | (r << 16) | (g << 8) | b);
        }
    }
}

/* Read iso\towns\<town>.aim from the container, then MODULATE2X it over the
 * locked surface.  Fail-soft: any miss (no member, bad header) leaves the flat
 * colorize intact — exactly the pre-pm48 behaviour.  NB the town index is used
 * raw; retail remaps it through DAT_006de4e0 (quirk #39) for non-zero towns —
 * a deviation that only matters once the port loads a town other than 0. */
static void overlay_aim(int container, unsigned town,
                        uint8_t *base, int stride, int bpp, minimap_log_fn log)
{
    char name[64];
    snprintf(name, sizeof name, "iso/towns/%u.aim", town);

    void *buf = NULL;
    int   len = 0;
    if (!arc_read_member(container, name, &buf, &len)) {
        char alt[64];
        snprintf(alt, sizeof alt, "iso\\towns\\%u.aim", town);
        if (!arc_read_member(container, alt, &buf, &len)) {
            if (log) log("minimap: %s not found — flat colorize (no .aim mottle)",
                         name);
            return;
        }
    }

    const uint8_t *p = (const uint8_t *)buf;
    if (len < 0x3b) { if (log) log("minimap: .aim too short (%d B)", len); goto done; }
    uint32_t aw, ah;
    memcpy(&aw, p + 0x2f, 4);          /* header W (u32 LE) */
    memcpy(&ah, p + 0x33, 4);          /* header H (u32 LE) */
    long need = (long)aw * ah * 3;
    long data_off = (long)len - need;  /* header precedes the RGB888 block */
    if (aw == 0 || ah == 0 || need <= 0 || data_off < 0x3b) {
        if (log) log("minimap: .aim bad dims %ux%u (len %d)", aw, ah, len);
        goto done;
    }

    uint8_t lut[256];
    build_lut(lut);
    modulate_aim(base, stride, bpp, p + data_off, (int)aw, (int)ah, lut);
    if (log) log("minimap: .aim %ux%u modulated (MODULATE2X over colorize base)",
                 aw, ah);
done:
    free(buf);
}

/* Port of FUN_0059ca00: CPU-colorize one `.town` layer into the locked display
 * surface.  `layer` is width*height 4-byte cells (low u16 = tile id).  The
 * surface is comp_w = 2*width+1 wide; each grid column writes 2 px, with the
 * odd-row leading / even-row trailing single px that stagger the iso diamond. */
static void colorize_layer(uint8_t *base, int stride, int bpp,
                           const uint32_t *layer, int W, int H,
                           int (*type_of)(uint16_t))
{
    for (int r = 0; r < H; r++) {
        uint8_t *row = base + (size_t)r * stride;
        const uint32_t *cells = layer + (size_t)r * W;
        int x = 0;

        if (r & 1) {                              /* odd row: leading px (col 0) */
            uint16_t t0 = town_cell_tile(cells[0]);
            if (t0 != 0)
                put_px(row, x, bpp, type_color(type_of(t0), get_px(row, x, bpp)));
            x++;
        }
        for (int c = 0; c < W; c++) {             /* 2 px per grid column        */
            uint16_t tile = town_cell_tile(cells[c]);
            if (tile != 0) {
                uint32_t col = type_color(type_of(tile), get_px(row, x, bpp));
                put_px(row, x,     bpp, col);
                put_px(row, x + 1, bpp, col);
            }
            x += 2;
        }
        if (!(r & 1)) {                           /* even row: trailing px (col W-1) */
            uint16_t tn = town_cell_tile(cells[W - 1]);
            if (tn != 0)
                put_px(row, x, bpp, type_color(type_of(tn), get_px(row, x, bpp)));
            x++;
        }
        (void)x;   /* x == comp_w here for both row parities */
    }
}

int minimap_build(int container, unsigned town, int grid_w, int grid_h,
                  const uint32_t *layer0, const uint32_t *layer1,
                  int (*tile_type)(uint16_t tile), minimap_log_fn log)
{
    g_container = container;   /* kept for the carved-frame TGA loads in _draw */
    if (g_built) return 1;
    if (!sgl_CreateMemoryTexture || !sgl_FreeMemoryTexture ||
        !sgl_LockTexture || !sgl_UnlockTexture) {
        if (log) log("minimap_build: required SGL slots missing");
        return 0;
    }
    if (!layer0 || grid_w <= 0 || grid_h <= 0) {
        if (log) log("minimap_build: no world grid");
        return 0;
    }

    g_comp_w = grid_w * 2 + 1;
    g_comp_h = grid_h;

    /* Display surface — flag 0 (32-bit ARGB, lockable for the CPU colorize).
     * Mirrors FUN_0059ceb0's `in_ECX[0x25] = FUN_004bb2a0(comp_w, comp_h, 0)`. */
    g_disp = ((sgl_CreateMemoryTexture_fn)sgl_CreateMemoryTexture)(
        g_comp_w, g_comp_h, 0);
    if (!g_disp) {
        if (log) log("minimap_build: display-surface alloc failed");
        return 0;
    }

    uintptr_t lk[8] = {0};
    ((sgl_LockTexture_fn)sgl_LockTexture)(g_disp, lk, 3);
    uint8_t *base   = (uint8_t *)lk[0];
    int      stride = (int)lk[4];
    if (!base || stride <= 0) {
        ((sgl_UnlockTexture_fn)sgl_UnlockTexture)(g_disp);
        ((sgl_FreeMemoryTexture_fn)sgl_FreeMemoryTexture)(g_disp);
        g_disp = NULL;
        if (log) log("minimap_build: surface lock failed (base=%p stride=%d)",
                     base, stride);
        return 0;
    }
    int bpp = stride / g_comp_w;
    if (bpp < 1) bpp = 1;

    /* Pre-clear to sea so tile-0 gaps (map border) read as water, not black. */
    for (int r = 0; r < g_comp_h; r++) {
        uint8_t *row = base + (size_t)r * stride;
        for (int x = 0; x < g_comp_w; x++) put_px(row, x, bpp, MM_SEA);
    }

    /* colorize(0) → .aim MODULATE2X overlay → colorize(1) — the FUN_0059ceb0
     * build order.  The .aim modulates the layer-0 terrain base (adding the
     * harbour-water mottle + ground texture); layer-1 (roads/walls/buildings)
     * overpaints flat on top, so it carries no mottle — matching retail. */
    colorize_layer(base, stride, bpp, layer0, grid_w, grid_h, tile_type);
    overlay_aim(container, town, base, stride, bpp, log);
    if (layer1)
        colorize_layer(base, stride, bpp, layer1, grid_w, grid_h, tile_type);

    ((sgl_UnlockTexture_fn)sgl_UnlockTexture)(g_disp);

    g_built = 1;
    if (log) log("minimap_build: %dx%d colorized (bpp=%d, stride=%d)",
                 g_comp_w, g_comp_h, bpp, stride);
    return 1;
}

void minimap_draw(int screen_w, int screen_h)
{
    (void)screen_h;
    if (!g_built || !g_disp) return;
    if (!sgl_SetRenderSource || !sgl_DrawBitmapRect || !sgl_SetConstantColor)
        return;

    int panel = screen_w - PANEL_W;
    int mm_x  = panel + MM_INSET_X;   /* 1021 @ 1280 */
    int mm_y  = TOPBAR_H;             /* 42 */

    /* Composite the displayed minimap surface into the panel (no scale). */
    ((sgl_SetConstantColor_fn)sgl_SetConstantColor)(0xffffffffu);
    ((sgl_SetRenderSource_fn)sgl_SetRenderSource)((int)(intptr_t)g_disp);
    ((sgl_DrawBitmapRect_fn)sgl_DrawBitmapRect)(0, 0, mm_x, mm_y, g_comp_w, g_comp_h);

    /* Viewport box — corners per retail's updater (FUN_0059d400; see the
     * formula block above), edges drawn with the ADDITIVE blend the line
     * helper FUN_004bd680 actually uses: the constant color 0xff646464
     * BRIGHTENS the pixels under it by +100/channel (saturating), it does
     * not paint opaque gray — session pixels: terrain (85,126,43) under an
     * edge reads (185,227,143), deep water (0,72,65) reads (100,172,165),
     * and the four corners, covered by two edges each, double-add to
     * +200 (e.g. (255,255,243), clamped).  4 one-pixel edge rects, corner
     * overlap included, mirroring the 4 endpoint-sharing line calls. */
    int bx0 = mm_x + (g_view_col * g_comp_w * 2) / (MM_GRID_W * 2 + 1);
    int by0 = mm_y + (g_view_row * g_comp_h)     / (MM_GRID_H - 1);
    int bx1 = bx0  + (MM_VIS_COLS * g_comp_w * 2) / (MM_GRID_W * 2 + 1);
    int by1 = by0  + ((MM_VIS_ROWS - 1) * g_comp_h) / (MM_GRID_H - 1);
    sgl_add_rect(bx0, by0, bx1 - bx0 + 1, 1, 0x646464u);  /* top    */
    sgl_add_rect(bx1, by0, 1, by1 - by0 + 1, 0x646464u);  /* right  */
    sgl_add_rect(bx0, by1, bx1 - bx0 + 1, 1, 0x646464u);  /* bottom */
    sgl_add_rect(bx0, by0, 1, by1 - by0 + 1, 0x646464u);  /* left   */

    /* Markers deferred: the per-node 3×3 dots walk the live sim object list at
     * DAT_006e2d50, which the static --render-town world does not populate. */

    /* Carved wood frame (anims 59..62) — drawn last, over the composite + box,
     * with true source-alpha so the inner bevel fades into the minimap (pm49). */
    draw_frame(panel);
}

/* Load (once) and blit the four carved-frame edge strips around the minimap. */
static void draw_frame(int panel)
{
    if (!sgl_LoadTexture) return;

    int prior = 0;
    if (sgl_SetArchive) prior = ((sgl_SetArchive_fn)sgl_SetArchive)(g_container);
    for (int i = 0; i < 2; i++)
        if (!g_frame_tex[i])
            g_frame_tex[i] = ((sgl_LoadTexture_fn)sgl_LoadTexture)(
                g_frame_file[i], 0x48 + i, 0);
    if (sgl_SetArchive) ((sgl_SetArchive_fn)sgl_SetArchive)(prior);

    /* Composite each edge strip with TRUE source-alpha (sgl_blit_alpha — the
     * CPU lerp into the secondary, the same proven path the toolbar glyphs /
     * sidemenu shadow / coin / cursor use; engine-quirks #22).  The TGAs'
     * ~26 %-alpha inner bevel now fades softly into the minimap underneath
     * instead of the crisp opaque edge the additive sgl_DrawBitmapRect drew.
     * Drawn over the composite + box already on the secondary. */
    for (int i = 0; i < 4; i++) {
        void *tex = g_frame_tex[g_frame[i].tex];
        if (!tex) continue;
        sgl_blit_alpha(tex, g_frame[i].sx, g_frame[i].sy,
                       panel + g_frame[i].dx, FRAME_Y + g_frame[i].dy,
                       g_frame[i].w, g_frame[i].h);
    }
}

void minimap_shutdown(void)
{
    if (sgl_FreeMemoryTexture && g_disp)
        ((sgl_FreeMemoryTexture_fn)sgl_FreeMemoryTexture)(g_disp);
    g_disp = NULL;
    g_comp_w = g_comp_h = 0;
    g_built = 0;
    /* Frame TGAs live in the SGL slot table (not memory surfaces); just drop the
     * cached handles so a fresh draw reloads them (the slots get overwritten). */
    g_frame_tex[0] = g_frame_tex[1] = NULL;
}
