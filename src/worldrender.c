/*
 * worldrender.c — live scrollmap terrain renderer (M2). See worldrender.h.
 *
 * Port of the engine's tile load + iso-walk render, driving the SGL DLL via
 * the public exports (the same recipe the game's sprite classes use; see
 * docs/findings/save-load.md "Tile load + blit — the SGL recipe"):
 *
 *   LOAD  (FUN_00589360 → FUN_00551000):  read iso/let/files.lst, parse each
 *         .let { magic 0x5200, tile_id@2, colorkey@8, w@0x14, h@0x18,
 *         subA@0x1c, subB@0x20, then sub-parse, (subA+subB-1) rect records
 *         {u32 x,y,w,h}, then {u32 len, char[len] aimPath} }.  Texture via
 *         sgl_SetColorKey + sgl_SetArchive + sgl_LoadMemoryTexture(aim, 7).
 *   BLIT  (FUN_00590f30 + FUN_00552900):  iso walk; per cell
 *         sgl_SetRenderSource(tex) + sgl_DrawBitmapRect(rec.x, rec.y, dst_x,
 *         dst_y - rec.h, rec.w, rec.h)   (bottom-anchored).
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "worldrender.h"
#include "town.h"
#include "arc.h"
#include "sgl.h"
#include "sgl_alpha.h"
#include "worldsim_snapshot.h"
#include "worldtick.h"

/* iso geometry — scripts/iso.ini [LIGHTNINGVIEW0] TileSize=34 21,
 * DownVector=17 11.  The .let sub-rects are 34×21, so these are the real
 * per-tile pixel dims; retail just shows more of them at higher res. */
#define TILE_W 34
#define HALF_W 17
#define HALF_H 11

/* sgl_* extern slots are untyped `sgl_fn`; cast at the call site. The typed
 * fn-pointer typedefs live in sgl.h (sgl_SetArchive_fn etc.). */
typedef unsigned int (*setcolorkey_fn)(unsigned int);

typedef struct { uint16_t x, y, w, h; } trec_t;

typedef struct {
    char    *aim;       /* first .aim path (malloc'd) — NULL if none parsed   */
    uint32_t colorkey;  /* .let@8 (magenta key, 0xffff00ff for terrain)       */
    int      n_sub;     /* sub-image record count                             */
    uint8_t  subA;      /* .let@0x1c — blit x-offset threshold (sprite[-0x12]) */
    uint8_t  param;     /* .let@4 (low byte) — the sprite-class param; == the  */
                        /* terrain-type code retail's objtable[tile]->         */
                        /* vtable[0x50]() returns (FUN_00552ad0 = *(this-0xf),  */
                        /* set from the param the factory FUN_0054f7e0 picks    */
                        /* the class by).  Consumed by the minimap colorizer.   */
    uint8_t  valid;     /* 1 once a descriptor was parsed into this slot        */
    trec_t  *sub;       /* [n_sub] {src_x, src_y, src_w, src_h}               */
    void    *tex;       /* SGL texture handle — lazily loaded on first blit   */
    int      tried;     /* 1 once a load was attempted (don't retry failures) */
} tile_sprite_t;

#define MAX_TILES 1024   /* tile_ids run 1..923 (0.town max 904)              */

static tile_sprite_t  g_tiles[MAX_TILES];
static int            g_max_tile;     /* highest tile_id with a descriptor    */
static int            g_container;    /* archiver.dll container for texture IO */
static int            g_ready;        /* 1 after a successful worldrender_init */

/* Map-viewport clip rect (the retail scrollmap is clipped to its viewport, so
 * bottom-anchored / wide-overhang sprites never bleed into the top bar or the
 * right UI panel).  Set per-frame in worldrender_draw; applied in blit_cell by
 * trimming the dest rect (and src origin) before sgl_DrawBitmapRect. */
static int g_clip_x0, g_clip_y0, g_clip_x1, g_clip_y1;

static uint32_t rd32(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 |
           (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

/* Parse one .let descriptor (the terrain sprite-class layout, FUN_00551000).
 * Fills *t (records + aim path + colorkey) and *out_tile (the baked tile_id).
 * Returns 1 on a usable parse, 0 on a malformed/short file. */
static int parse_let(const uint8_t *d, int len, tile_sprite_t *t,
                     uint16_t *out_tile)
{
    if (len < 0x24 || d[0] != 0x00 || d[1] != 0x52)   /* magic 0x5200 */
        return 0;
    *out_tile    = (uint16_t)(d[2] | d[3] << 8);
    t->param     = (uint8_t)rd32(d + 4);   /* terrain-type code (vtable[0x50]) */
    t->colorkey  = rd32(d + 8);
    int subA = d[0x1c], subB = d[0x20];
    t->subA = (uint8_t)subA;
    int n = subA + subB - 1;
    if (n < 1) n = 1;                                  /* defensive            */

    const uint8_t *p = d + 0x24, *end = d + len;

    /* sub-parse (FUN_005512a0): N = u32; skip N u32s after it. */
    if (p + 4 > end) return 0;
    uint32_t N = rd32(p); p += 4;
    if (N) {
        if (p + (size_t)N * 4 > end) return 0;
        p += (size_t)N * 4;
    }

    /* (subA+subB-1) sub-image records, each 4×u32 → {x,y,w,h} (stored u16). */
    if (p + (size_t)n * 16 > end) return 0;
    t->n_sub = n;
    t->sub   = (trec_t *)calloc((size_t)n, sizeof(trec_t));
    if (!t->sub) { t->n_sub = 0; return 0; }
    for (int i = 0; i < n; i++) {
        t->sub[i].x = (uint16_t)rd32(p);
        t->sub[i].y = (uint16_t)rd32(p + 4);
        t->sub[i].w = (uint16_t)rd32(p + 8);
        t->sub[i].h = (uint16_t)rd32(p + 12);
        p += 16;
    }

    /* {u32 len, char[len] aimPath} — len includes the NUL. */
    if (p + 4 <= end) {
        uint32_t plen = rd32(p); p += 4;
        if (plen > 0 && plen < 512 && p + plen <= end) {
            t->aim = (char *)malloc(plen + 1);
            if (t->aim) { memcpy(t->aim, p, plen); t->aim[plen] = '\0'; }
        }
    }
    return 1;
}

static worldrender_log_fn g_log;

int worldrender_init(int container, worldrender_log_fn log)
{
    if (g_ready) return g_max_tile;
    g_container = container;
    g_log = log;

    void *man = NULL; int manlen = 0;
    if (!arc_read_member(container, "iso/let/files.lst", &man, &manlen) ||
        !man || manlen <= 0) {
        if (log) log("worldrender_init: iso/let/files.lst not found");
        return 0;
    }

    int parsed = 0, failed = 0;
    const char *names = (const char *)man;
    int off = 0;
    char path[300];
    while (off < manlen) {
        const char *nm = names + off;
        int nlen = (int)strnlen(nm, (size_t)(manlen - off));
        off += nlen + 1;
        if (nlen == 0) continue;

        snprintf(path, sizeof path, "iso/let/%s", nm);
        void *blob = NULL; int blen = 0;
        if (!arc_read_member(container, path, &blob, &blen) || !blob) {
            failed++;
            continue;
        }
        tile_sprite_t tmp; memset(&tmp, 0, sizeof tmp);
        uint16_t tid = 0;
        if (parse_let((const uint8_t *)blob, blen, &tmp, &tid) &&
            tid < MAX_TILES) {
            tmp.valid = 1;
            g_tiles[tid] = tmp;          /* struct owns aim+sub (copied out)   */
            if (tid > g_max_tile) g_max_tile = tid;
            parsed++;
        } else {
            free(tmp.aim); free(tmp.sub);
            failed++;
        }
        free(blob);
    }
    free(man);

    g_ready = (parsed > 0);
    if (log)
        log("worldrender_init: %d tiles parsed (%d failed), max tile_id=%d",
            parsed, failed, g_max_tile);
    return parsed;
}

int worldrender_tile_type(uint16_t tile)
{
    if (!g_ready || tile >= MAX_TILES || !g_tiles[tile].valid)
        return -1;
    return g_tiles[tile].param;
}

void worldrender_shutdown(void)
{
    for (int i = 0; i <= g_max_tile; i++) {
        free(g_tiles[i].aim);
        free(g_tiles[i].sub);
    }
    memset(g_tiles, 0, sizeof g_tiles);
    g_max_tile = 0; g_ready = 0; g_container = 0;
}

/* Lazily load a tile's texture via the engine's recipe (FUN_0054f330). */
static void ensure_tex(tile_sprite_t *t)
{
    if (t->tried) return;
    t->tried = 1;
    if (!t->aim || !sgl_LoadMemoryTexture) return;

    ((setcolorkey_fn)sgl_SetColorKey)(t->colorkey);
    int prior = 0;
    if (sgl_SetArchive)
        prior = ((sgl_SetArchive_fn)sgl_SetArchive)(g_container);
    int flags = (t->colorkey ? 4 : 0) + 3;   /* FUN_0054f330: 7 with key */
    t->tex = ((sgl_LoadMemoryTexture_fn)sgl_LoadMemoryTexture)(t->aim, flags);
    if (sgl_SetArchive)
        ((sgl_SetArchive_fn)sgl_SetArchive)(prior);
}

/* Blit one cell's sub-image, bottom-anchored at (dst_x, dst_y). */
static void blit_cell(uint16_t tile, uint8_t sub, int dst_x, int dst_y)
{
    if (tile == 0 || tile > g_max_tile) return;
    tile_sprite_t *t = &g_tiles[tile];
    if (!t->aim || t->n_sub == 0) return;

    int s = sub;
    if (s >= t->n_sub) s = t->n_sub - 1;     /* clamp (FUN_00552900 guards) */
    const trec_t *r = &t->sub[s];

    /* FUN_00552900: for sub-images past the subA threshold (the right/overhang
     * parts of a wide sprite, e.g. a tree split across two cells), the blit
     * shifts dst_x right by the sub-image width so the parts reassemble. */
    int dx = dst_x;
    if (sub >= t->subA) dx += r->w;
    int dy = dst_y - r->h;                    /* bottom-anchored top edge */
    int sx = r->x, sy = r->y, w = r->w, h = r->h;

    /* Clip the dest rect to the map viewport, trimming the src origin to match
     * (sgl_DrawBitmapRect samples a w×h block at src (sx,sy)).  Mirrors the
     * scrollmap view's own clipper — keeps terrain off the UI chrome. */
    if (dx < g_clip_x0) { int d = g_clip_x0 - dx; sx += d; w -= d; dx = g_clip_x0; }
    if (dy < g_clip_y0) { int d = g_clip_y0 - dy; sy += d; h -= d; dy = g_clip_y0; }
    if (dx + w > g_clip_x1) w = g_clip_x1 - dx;
    if (dy + h > g_clip_y1) h = g_clip_y1 - dy;
    if (w <= 0 || h <= 0) return;

    ensure_tex(t);
    if (!t->tex) return;
    ((sgl_SetRenderSource_fn)sgl_SetRenderSource)((int)(intptr_t)t->tex);
    ((sgl_DrawBitmapRect_fn)sgl_DrawBitmapRect)(sx, sy, dx, dy, w, h);
}

/* iso tile height (the +0x514 vertical sub-step; the tall climb uses tile_h+1).
 * .let records have src_h up to ~21 for ground; tile_h base is 21. */
#define TILE_H 21

/* Walk one terrain layer in staggered-iso order and blit each cell (ground
 * pass — FUN_00590f30 pass 1 / FUN_00591440 pass 1). */
static void draw_layer(const uint32_t *grid, int W, int H,
                       int scol, int srow, int vis_cols, int vis_rows,
                       int ox, int oy)
{
    for (int rr = 0; rr < vis_rows; rr++) {
        int row = srow + rr;
        if (row < 0 || row >= H) continue;
        int sy  = oy + rr * HALF_H;
        int par = row & 1;
        for (int cc = 0; cc < vis_cols; cc++) {
            int col = scol + cc;
            if (col < 0 || col >= W) continue;
            uint32_t cell = grid[(size_t)row * W + col];
            uint8_t sub = town_cell_mid(cell);
            if (sub == 0xff) continue;            /* empty cell */
            uint16_t tile = town_cell_tile(cell);
            if (tile == 0) continue;              /* no sprite (tall marker) */
            int sx = ox + cc * TILE_W + (par ? HALF_W : 0);
            blit_cell(tile, sub, sx, sy);
        }
    }
}

/* One pending tall-object draw collected during the depth-sort pass. */
typedef struct { int sx, sy; uint16_t tile; uint8_t sub; } tall_t;

static int tall_cmp(const void *a, const void *b)
{
    int ya = ((const tall_t *)a)->sy, yb = ((const tall_t *)b)->sy;
    return (ya > yb) - (ya < yb);   /* ascending screen-y = painter order */
}

/* Object layer (FUN_00591440): the ground pass PLUS the depth-sort tall pass.
 * Cells with tall_count(cell+3) != 0 root a tall structure whose cells lie
 * `tall_count` steps down-grid (+2 rows, +tile_h+1 screen-y each); those are
 * collected and re-drawn in screen-y (painter) order so tall objects occlude
 * correctly. Mirrors retail drawing the ground inline then flushing the
 * y-sorted scratch list.
 *
 * NOTE (verified 2026-06-03): for the standard iso geometry this pass is a
 * faithful *no-op* — the climb steps +2 grid rows == +(tile_h+1) screen-y ==
 * +2*half_h, and the cell stays in the same column (so same parity → same x),
 * so every collected sprite lands exactly where the ground pass already drew
 * it (0 pixels changed on 0.town, 392 collected). The ground-pass row order
 * already *is* the painter order for iso terrain. Kept for faithfulness to
 * FUN_00591440 (and in case a future map/geometry makes it bite). */
#define MAX_TALL 8192
static void draw_objects(const uint32_t *grid, int W, int H,
                         int scol, int srow, int vis_cols, int vis_rows,
                         int ox, int oy)
{
    static tall_t tall[MAX_TALL];
    int n_tall = 0;

    for (int rr = 0; rr < vis_rows; rr++) {
        int row = srow + rr;
        if (row < 0 || row >= H) continue;
        int sy  = oy + rr * HALF_H;
        int par = row & 1;
        for (int cc = 0; cc < vis_cols; cc++) {
            int col = scol + cc;
            if (col < 0 || col >= W) continue;
            int sx = ox + cc * TILE_W + (par ? HALF_W : 0);
            uint32_t cell = grid[(size_t)row * W + col];
            uint8_t sub  = town_cell_mid(cell);
            uint16_t tile = town_cell_tile(cell);

            /* ground blit (skip empty / tall-marker cells) */
            if (sub != 0xff && tile != 0)
                blit_cell(tile, sub, sx, sy);

            /* tall climb: collect the rooted structure's cells, y-sorted */
            uint8_t tc = town_cell_flags(cell);
            if (tc == 0) continue;
            size_t idx = (size_t)row * W + col;
            int csy = sy;
            for (int k = 0; k < tc; k++) {
                idx += (size_t)2 * W;            /* +2 grid rows */
                csy += TILE_H + 1;               /* +tile_h+1 screen-y */
                if (idx >= (size_t)W * H) break;
                uint32_t c2 = grid[idx];
                uint8_t s2  = town_cell_mid(c2);
                uint16_t t2 = town_cell_tile(c2);
                if (s2 == 0xff || t2 == 0) continue;
                if (n_tall < MAX_TALL)
                    tall[n_tall++] = (tall_t){ sx, csy, t2, s2 };
            }
        }
    }

    qsort(tall, (size_t)n_tall, sizeof(tall_t), tall_cmp);
    for (int i = 0; i < n_tall; i++)
        blit_cell(tall[i].tile, tall[i].sub, tall[i].sx, tall[i].sy);
}

/* Retail in-game framing ground truth — Lübeck (0.town) at 1280×1024, read
 * live off DAT_006e51ac at the INGAME anchor (findings/save-load.md "LIVE
 * GROUND TRUTH"). The scrollmap occupies the viewport rect (VP_X,VP_Y) of size
 * VP_W×VP_H; the right 284px (996+284=1280) and top 42px are the in-game UI
 * frame — a separate milestone, NOT yet drawn, so terrain currently bleeds
 * into those bands (expected; the parity target is the map rect itself). */
#define VP_X 0
#define VP_Y 42
#define VP_W 996
#define VP_H 982

/* Top-left visible cell (scroll origin), measured live for 0.town @ 1280×1024.
 * Used directly so the framing is bit-exact against retail's anchor_INGAME.
 * Deriving it from the town centre (row 67, col 74) via worldcam_place lands
 * at row 44 / col 59 — the col matches, the row is off by 4 (the centre /
 * visible-Y provenance is an open reconciliation item; see save-load.md
 * "World-load camera/scroll tail" + the LIVE GROUND TRUTH back-solve). */
#define SCROLL_ROW 48
#define SCROLL_COL 59

/* Runtime scroll-origin override (--scroll-cell R,C). Defaults to the live-
 * measured cell above; lets trace-studio sessions pin the framing to what a
 * given retail capture actually shows (a fresh new-game may land at the
 * worldcam-DERIVED row 44 — the live 48 may have been a scrolled state; the
 * studio comparison is the experiment that settles it). */
static int g_scroll_row = SCROLL_ROW;
static int g_scroll_col = SCROLL_COL;

void worldrender_set_scroll(int row, int col)
{
    g_scroll_row = row;
    g_scroll_col = col;
}

/* In-game UI frame — the static GAMESCREEN0 chrome (scripts/screenGame.ini).
 * The top bar is 42px (= VP_Y); the right panel is 284px.  The frame is five
 * fixed blits whose retail positions were confirmed by template-matching each
 * bitmap against retail's anchor_INGAME (HauptscreenE1280 matched 0.00, the
 * top/edge bars within the few-px noise of the dynamic text drawn over them):
 *
 *   A  ObenLinks      images/HauptscreenA<W>.bmp  (W-284)x42  @ (0,    0)
 *   B  ObenRechts     images/HauptscreenB800.bmp     284x42   @ (panel,0)
 *   C  VertikalBalken images/HauptscreenC800.bmp      24x558  @ (panel,42)
 *   D  HorizBalken    images/HauptscreenD800.bmp     260x69   @ (panel+24,269)
 *   E  RechtsUnten    images/HauptscreenE<W>.bmp     284xEH   @ (panel,600)
 *   F  DetailSquare   images/sidemenu/HauptscreenE.bmp 260x247 @ (panel+24,353)
 *
 * panel = screen_w-284.  The INI carries the right-anchored bars (B/C/D) at an
 * 800-baseline x; the engine offsets them by (screen_w-800) = (panel-516).
 * A/E pick per-resolution assets (A width = panel; E height EH = 168 @1024,
 * 424 @1280; no E at 800 — the panel is too short).
 *
 * F (the carved "detail square" — the empty/nothing-selected town-detail
 * sub-view) is NOT a GAMESCREEN0 anim; retail draws it once at town-load via
 * the generic widget-bg helper FUN_00440b20 (ret 0x440c3e) — a single opaque
 * 260x247 blit of images/sidemenu/HauptscreenE.bmp, src(0,0), no scale, that
 * persists on the composite surface (live trace: runs/minimap/build-trace,
 * frame 339).  We replicate it as a static chrome blit (asset confirmed by
 * dimension + meanAbs 6.1 vs the retail on-screen crop — the residual is the
 * 565 quant plus the two thin top strips below).  On top of it sit the 260x15
 * rolled-scroll lip @ y338 (menuroll/AniRolleA.bmp, opaque) and the 260x13
 * alpha shadow (sidemenu/SchattenPergamentrolle.tga, sgl_blit_alpha) @ y353 —
 * both drawn by draw_detail_lip below.
 *
 * Still dynamic sub-views (a later milestone): the top-bar money/date text and
 * coin/hourglass buttons — those bands read as the gray clear for now. */
#define PANEL_W 284
#define TOPBAR_H 42

typedef struct { char file[40]; int x, y, w, h; void *tex; } chrome_piece_t;

#define MAX_CHROME 6
static chrome_piece_t g_chrome[MAX_CHROME];
static int            g_n_chrome = -1;   /* -1 = not built; >=0 = piece count */

/* Build the chrome piece list for the given render resolution. */
static void build_chrome(int screen_w, int screen_h)
{
    int panel = screen_w - PANEL_W;
    int n = 0;
#define ADD(X, Y, Wd, Ht, ...) do { \
        snprintf(g_chrome[n].file, sizeof g_chrome[n].file, __VA_ARGS__); \
        g_chrome[n].x = (X); g_chrome[n].y = (Y); \
        g_chrome[n].w = (Wd); g_chrome[n].h = (Ht); \
        g_chrome[n].tex = NULL; n++; } while (0)
    ADD(0,          0,   panel,   TOPBAR_H, "images/HauptscreenA%d.bmp", screen_w);
    ADD(panel,      0,   PANEL_W, TOPBAR_H, "images/HauptscreenB800.bmp");
    ADD(panel,      42,  24,      558,      "images/HauptscreenC800.bmp");
    ADD(panel + 24, 269, 260,     69,       "images/HauptscreenD800.bmp");
    if (screen_h > 600) {     /* RechtsUnten + detail square exist only @1024/1280 */
        int eh = (screen_w >= 1280) ? 424 : 168;
        /* F: carved detail square (empty state), fixed 260x247 @ (panel+24,353) */
        ADD(panel + 24, 353, 260, 247, "images/sidemenu/HauptscreenE.bmp");
        ADD(panel, 600, PANEL_W, eh, "images/HauptscreenE%d.bmp", screen_w);
    }
#undef ADD
    g_n_chrome = n;
}

/* Draw the static in-game UI chrome (called after the terrain, full-screen —
 * the opaque bitmaps overpaint any clear/garbage in their bands).  Textures
 * are loaded once via sgl_LoadTexture from the same archive container as the
 * tiles, into a dedicated slot range. */
static void draw_chrome(int screen_w, int screen_h)
{
    if (!sgl_LoadTexture) return;
    if (g_n_chrome < 0) build_chrome(screen_w, screen_h);

    int prior = 0;
    if (sgl_SetArchive) prior = ((sgl_SetArchive_fn)sgl_SetArchive)(g_container);
    for (int i = 0; i < g_n_chrome; i++) {
        chrome_piece_t *c = &g_chrome[i];
        if (!c->tex)
            c->tex = ((sgl_LoadTexture_fn)sgl_LoadTexture)(c->file, 0x40 + i, 0);
        if (!c->tex) continue;
        ((sgl_SetRenderSource_fn)sgl_SetRenderSource)((int)(intptr_t)c->tex);
        ((sgl_DrawBitmapRect_fn)sgl_DrawBitmapRect)(0, 0, c->x, c->y, c->w, c->h);
    }
    if (sgl_SetArchive) ((sgl_SetArchive_fn)sgl_SetArchive)(prior);
}

/* Tool-button row — 6 neutral icon glyphs from images/menu01.tga (TEX16037,
 * 256×128, 8 cols × 4 state rows of 32×32) composited over chrome D's wood with
 * true source-alpha (sgl_blit_alpha — the SGL DLL's exposed blit can't lerp;
 * quirk #22).  Layout RE'd in pm39 (findings/ingame-ui-frame.md §"Tool-button
 * row"): all neutral (sy=0), dy=269, dx = panel+33 + k·41, with the cells in
 * the live draw order Schiffsliste/Vorlauf/Nachrichten/Bau/StadtVerlassen/
 * Optionen.  Drawn after the chrome so the wood is present underneath. */
#define TOOLBAR_Y      269
#define TOOLBAR_CELL   32
#define TOOLBAR_PITCH  41
#define TOOLBAR_DX0    33   /* panel + 33 = first icon's dx (1029 @1280) */
#define TOOLBAR_SLOT   0x4a /* free slot (chrome 0x40-45, minimap 0x48-49) */

static void *g_toolbar_tex;

static void draw_toolbar(int screen_w)
{
    if (!sgl_LoadTexture) return;
    /* atlas column origin (sx) per icon, in the live draw order. */
    static const int sx_order[6] = { 224, 128, 64, 0, 192, 160 };

    if (!g_toolbar_tex) {
        int prior = 0;
        if (sgl_SetArchive) prior = ((sgl_SetArchive_fn)sgl_SetArchive)(g_container);
        g_toolbar_tex = ((sgl_LoadTexture_fn)sgl_LoadTexture)(
            "images/menu01.tga", TOOLBAR_SLOT, 0);
        if (sgl_SetArchive) ((sgl_SetArchive_fn)sgl_SetArchive)(prior);
    }
    if (!g_toolbar_tex) return;

    int panel = screen_w - PANEL_W;
    for (int k = 0; k < 6; k++)
        sgl_blit_alpha(g_toolbar_tex, sx_order[k], 0,
                       panel + TOOLBAR_DX0 + k * TOOLBAR_PITCH, TOOLBAR_Y,
                       TOOLBAR_CELL, TOOLBAR_CELL);
}

/* Detail-square top border — the "top border missing" the user flagged on the
 * carved detail square (pm38).  From the town-load blit trace (frame 339), it's
 * TWO draws at x = panel+24 (= the detail-square left edge):
 *   - SHADOW 260×13 @ y353, images/sidemenu/SchattenPergamentrolle.tga, 32-bit
 *     RGBA — the true alpha drop-shadow the rolled scroll casts onto the detail
 *     body.  THIS is the alpha-wall piece (panel map marked it "additive"); we
 *     composite it via sgl_blit_alpha.  ✅ VERIFIED 1:1 against retail
 *     (bbfmt-retail-1280 anchor_INGAME) — rows y353..372 match within ±3/channel.
 *   - LIP 260×15 @ y338 (ret 0x4af5e2 = CAnimButton::Draw vtbl+0x9c) — the
 *     sidemenu.ini "menu roll" widget ([AnimButton1] → [TEXCOL1]
 *     FileMask0=images/menuroll/AniRolle*.bmp, ;Pos=540 338 → +480 @1280).
 *     pm40's "runtime-built surface" conclusion was WRONG — the asset sweep
 *     missed images/menuroll/: AniRolleA.bmp is exactly 260×15, 8-bit
 *     palettized, fully opaque (all 256 indices are real colors, no key), and
 *     matches retail's steady-state lip at maxAbs 3/channel.  The residual is
 *     a pure per-value LUT retail applies in its palettized decode
 *     (retail = ((v−1)·254)>>8, quirk #48) — same fidelity class as our
 *     global 565 gap, so we draw the raw asset as a plain opaque blit.
 *     (AniRolleB.bmp is the alternate animation phase of the roll; steady
 *     state shows frame A.)
 * Drawn after the chrome so the detail-square body (piece F) is under the shadow. */
#define DETAIL_DX0   24   /* panel + 24 = detail-square left edge (1020 @1280) */
#define LIP_Y        338
#define LIP_W        260
#define LIP_H        15
#define SHADOW_Y     353
#define SHADOW_W     260
#define SHADOW_H     13
#define SHADOW_SLOT  0x4c

static void *g_shadow_tex;
static void *g_lip_tex;

static void draw_detail_lip(int screen_w)
{
    if (!sgl_LoadTexture) return;

    if (!g_shadow_tex || !g_lip_tex) {
        int prior = 0;
        if (sgl_SetArchive) prior = ((sgl_SetArchive_fn)sgl_SetArchive)(g_container);
        if (!g_shadow_tex)
            g_shadow_tex = ((sgl_LoadTexture_fn)sgl_LoadTexture)(
                "images/sidemenu/SchattenPergamentrolle.tga", SHADOW_SLOT, 0);
        /* Retail loads TEXCOL frames via sgl_LoadMemoryTexture(name, 3) — the
         * [TEXCOL] defaults are UseAlpha=1 → flag bits 3 (FUN_004c58d0 →
         * FUN_004bca00) — so we make the identical call.  (The slot-based
         * sgl_LoadTexture also decodes the palettized BMP, with a slightly
         * different quantization; matching retail's API keeps this path
         * convergent once the global 565 texel gap is solved.) */
        if (!g_lip_tex && sgl_LoadMemoryTexture) {
            g_lip_tex = ((sgl_LoadMemoryTexture_fn)sgl_LoadMemoryTexture)(
                "images/menuroll/AniRolleA.bmp", 3);
            if (g_log) g_log("draw_detail_lip: AniRolleA load → %p", g_lip_tex);
        }
        if (sgl_SetArchive) ((sgl_SetArchive_fn)sgl_SetArchive)(prior);
    }

    int dx = (screen_w - PANEL_W) + DETAIL_DX0;
    if (g_lip_tex) {
        /* CAnimButton::Draw (0x4af4f0) sets the constant color (this+0xe8,
         * default −1 = white passthrough) before the blit and does not
         * restore — alpha-loaded textures modulate by it, so a stale
         * non-white color would tint the lip.  Do the same. */
        if (sgl_SetConstantColor)
            ((sgl_SetConstantColor_fn)sgl_SetConstantColor)(0xffffffffu);
        ((sgl_SetRenderSource_fn)sgl_SetRenderSource)((int)(intptr_t)g_lip_tex);
        ((sgl_DrawBitmapRect_fn)sgl_DrawBitmapRect)(0, 0, dx, LIP_Y, LIP_W, LIP_H);
    }
    if (g_shadow_tex)
        sgl_blit_alpha(g_shadow_tex, 0, 0, dx, SHADOW_Y, SHADOW_W, SHADOW_H);
}

/* Top-bar AnimButtons — the coin/money button and the hourglass, the two
 * screenGame.ini [AnimButton1/2] widgets drawn over chrome B (RGBA TGAs with
 * soft shadows onto the wood → sgl_blit_alpha, like the toolbar):
 *   [AnimButton1] TexCol=1 (buttons.ini) = images/frames_konto/konto00*.tga
 *     (30×47, a 30-frame coin-glint idle anim), Pos=32 0  → (panel+32, 0).
 *   [AnimButton2] TexCol=2 = images/frames_sanduhr/sanduhr00*.tga (35×29,
 *     sand-flow anim), Pos=252 0 → (panel+252, 0).
 * Anim model (pm45, --animbtn-trace on the new-game replay — corrects
 * pm42b's "glints continuously" session-window extrapolation):
 *   - COIN: the GAMESCREEN0 builder queues ONE glint pass at town entry —
 *     PlayAnim(col 0, total 1500ms, start 0, repeat 1) via 0x4af740 (ret
 *     0x4240c9, 2 engine frames / 34 virtual ms before the INGAME anchor
 *     fires) → period = 1500/(30·1) = 50ms.  The stepper (0x4af600) then
 *     advances round(elapsed/period) whenever elapsed > period (strict),
 *     re-anchors to the live vclock (residual DISCARDED), and when the
 *     pass exhausts (frame ≥ 30, repeat 1 → queue {0,0,0}) parks at
 *     frame 0 for good.  No re-glint in an idle town.
 *   - HOURGLASS: never stepper-driven in the idle scene.  The screen tick
 *     (ret 0x423fed) advances it as the GAME CLOCK: PlayAnim(col 0,
 *     total 0, start k, repeat 0) — i.e. static frame k — every ~3740
 *     virtual ms (~220 engine frames), k = 1..31, then a 200ms col-1
 *     turn-over flip (ret 0x423f97) each full cycle (= 7048 engine
 *     frames ≈ 119.8 virtual s, one game day).  See quirk #50.  The
 *     port's static frame 0 is exact for the session window (first step
 *     lands ~160 frames after entry, far past INGAME+23).
 * The port replays the coin pass on its own virtual clock: 17 ms per
 * rendered frame (= the harness --turbo-step-ms default, the studio
 * session cadence; retail real-time at the 50 FPS gate is 20 ms/frame —
 * same every-3-frames cadence for a 50ms period).  COIN_GLINT_PRE_MS
 * pre-elapses the program-anchor→first-capture offset so the captured
 * INGAME+k sequence matches retail's measured transitions (k=2,5,8,…;
 * template-match of runs/trace-studio/ingame-panel retail frames).
 * Both collections load via the TEXCOL call sgl_LoadMemoryTexture(name, 3)
 * (UseAlpha default — see draw_detail_lip). */
#define COIN_X    32   /* panel-relative INI Pos */
#define COIN_W    30
#define COIN_H    47
#define HOURGLASS_X 252
#define HOURGLASS_W 35
#define HOURGLASS_H 29

#define VFRAME_MS          17  /* port virtual tick per rendered frame */
#define COIN_GLINT_FRAMES  30
#define COIN_GLINT_PERIOD  50  /* = 1500ms / (30 frames · repeat 1) */
#define COIN_GLINT_PRE_MS  0   /* anchor→first-captured-frame phase (empirical:
                                * PRE 17 landed transitions at captured k=1,4,7
                                * — one frame early; 0 lands k=2,5,8 = retail) */

static void *g_coin_tex[COIN_GLINT_FRAMES], *g_hourglass_tex;
static int g_coin_loaded;
static int g_coin_frame;                      /* current glint frame */
static int g_coin_elapsed = COIN_GLINT_PRE_MS; /* vclock − program anchor */
static int g_coin_done;                       /* repeat-1 pass exhausted */

/* The CAnimButton stepper (0x4af600), one tick: called once per rendered
 * frame.  Faithful semantics: strict elapsed > period gate, steps =
 * round(elapsed/period), re-anchor discards the residual, exhausted pass
 * parks at frame 0.  (Integer round-half-up: at a 17ms tick the elapsed
 * values 17/34/51 never land on an exact half-period, so this can't
 * diverge from retail's FPU round-to-nearest.) */
static void coin_glint_step(void)
{
    g_coin_elapsed += VFRAME_MS;
    if (g_coin_done || g_coin_elapsed <= COIN_GLINT_PERIOD) return;
    g_coin_frame += (g_coin_elapsed + COIN_GLINT_PERIOD / 2) / COIN_GLINT_PERIOD;
    g_coin_elapsed = 0;
    if (g_coin_frame >= COIN_GLINT_FRAMES) {
        g_coin_frame = 0;
        g_coin_done = 1;
    }
}

static void draw_topbar_buttons(int screen_w)
{
    if (!sgl_LoadMemoryTexture) return;

    if (!g_coin_loaded || !g_hourglass_tex) {
        int prior = 0;
        if (sgl_SetArchive) prior = ((sgl_SetArchive_fn)sgl_SetArchive)(g_container);
        if (!g_coin_loaded) {
            char name[64];
            int ok = 0;
            for (int i = 0; i < COIN_GLINT_FRAMES; i++) {
                snprintf(name, sizeof name,
                         "images/frames_konto/konto%04d.tga", i + 1);
                g_coin_tex[i] = ((sgl_LoadMemoryTexture_fn)sgl_LoadMemoryTexture)(
                    name, 3);
                if (g_coin_tex[i]) ok++;
            }
            g_coin_loaded = 1;
            if (g_log) g_log("draw_topbar_buttons: konto glint frames %d/%d",
                             ok, COIN_GLINT_FRAMES);
        }
        if (!g_hourglass_tex) {
            g_hourglass_tex = ((sgl_LoadMemoryTexture_fn)sgl_LoadMemoryTexture)(
                "images/frames_sanduhr/sanduhr0001.tga", 3);
            if (g_log) g_log("draw_topbar_buttons: sanduhr0001 load → %p", g_hourglass_tex);
        }
        if (sgl_SetArchive) ((sgl_SetArchive_fn)sgl_SetArchive)(prior);
    }

    coin_glint_step();

    int panel = screen_w - PANEL_W;
    void *coin = g_coin_tex[g_coin_frame] ? g_coin_tex[g_coin_frame]
                                          : g_coin_tex[0];
    if (coin)
        sgl_blit_alpha(coin, 0, 0, panel + COIN_X, 0, COIN_W, COIN_H);
    if (g_hourglass_tex)
        sgl_blit_alpha(g_hourglass_tex, 0, 0, panel + HOURGLASS_X, 0,
                       HOURGLASS_W, HOURGLASS_H);
}

/* Top-bar dynamic row — the einwohner/kontor icons + the five text strings
 * (money, date, town name, population, kontor count): the last gap in the
 * top-bar band.
 *
 * RE provenance (pm43, runs/topbar-text/):
 *   - text trace (trace3, --text-trace + rng 0xC0FFEE): every in-game
 *     sgl_DrawText with live render state.  All five strings draw with font
 *     slot 2 ([GAMESCREEN0] TopFontID=2), constant color 0xff000000, y=3
 *     ([GAMESCREEN0] TopBarYSpacing=3), dest -1, via FUN_004c1780 (the
 *     font-slot DrawString: SetRenderDest, SetFont(slot+0x98),
 *     SetTextMode(mode), DrawText(x,y,str), restore dest); per-frame caller
 *     FUN_004285c0 (GAMESCREEN0 draw).
 *   - alignment = sgl_SetTextMode: the SGL DrawText impl (DLL FUN_0500edb0)
 *     does x -= width (mode 2) / x -= width/2 (mode 3), else left-aligns
 *     (modes 0/1 draw identically).
 *   - icons (trace2, --minimap-trace --minimap-panel-x 0): one-time
 *     composite via the chrome channel ret 0x4ad829 — einwohner bust 32×27
 *     at (40,0) from cell (0,0), kontor at (944,0) = (panel−52, 0) from
 *     cell (36,0) of images/einwohner_haus_TP.tga ([TEX16033], 6 cells of
 *     36×28: einwohner/kontor × neutral/pressed/hover; the BUTTON13/14
 *     ANIM49/50 frames use the 32×27 sub-rect).  Retail re-draws the text
 *     every frame into clip-limited dirty rects (the FUN_00428c70..f50
 *     invalidation helpers); the port repaints everything per frame, so
 *     plain paint order gives the same pixels.
 *
 * Text x anchors (live @1280, all derived from widget geometry):
 *   money  left  @ panel+COIN_X+COIN_W−2 = 1056  (2px into the coin's
 *                transparent right fringe — draw after the coin)
 *   date   right @ panel+HOURGLASS_X+2   = 1250
 *   town   center@ panel/2               = 498   (chrome-A width / 2)
 *   pop    left  @ EINW_ICON_X+EINW_ICON_W = 72  (icon right edge)
 *   kontor right @ panel−52              = 944   (icon left edge)
 *
 * Strings: retail formats them from live simulation state (money from
 * GAMESCREEN0+0x7c0, reformatted on a MoneyUpdateMS=60 cadence with
 * German thousands-dots; date from the tick clock; population/kontor per
 * town).  The port has no simulation yet, so we draw the INGAME-entry
 * values of the canonical comparison scenario (traces/new_game.jsonl +
 * rng 0xC0FFEE + turbo + 1280x1024, the studio session config) captured
 * live in trace5 — same fidelity class as the hardcoded minimap viewport
 * box.  Population/town/date/kontor are window-stable.
 *
 * The money READOUT is a rolling ODOMETER (quirk #49), now LIVE (pm46):
 * the engine re-steps a displayed value toward the live balance every
 * MoneyUpdateMS=60 of virtual time, where each step adds the largest
 * (10^k + 7) that still fits the remaining gap (full roll captured in
 * runs/moneyroll/: 10.007 → 20.014 → +1.007×9 → +107×7 → +17×3 → +8×2 =
 * exactly 30.000, the scenario start money; deltas 10007/1007/107/17/8).
 * Timeline bookkeeping (the pm46 capture-stride discovery): under turbo
 * the engine's vclock advances ~8.5 ms per ENGINE frame (timeGetTime is
 * +17 per call, the main loop reads it every other frame: 2856 ms /
 * 337 frames at town entry), and dense --capture-at-anchor windows
 * actually sample engine stride 2 (each grab stalls one frame:
 * label k = engine 339+2k).  Net: one CAPTURED label = one port rendered
 * frame = 2 retail engine frames = 17 virtual ms, money updates every
 * 8 engine frames = every 4 labels (3, 7, 11, …), the 60 ms cadence
 * quantized to the tick grid.  Port: update every 4 draws starting at
 * draw 4 (label k = draw k+1; first two odometer steps 0→10.007 happen
 * pre-window).  German thousands-dots formatter (topbar_fmt_money).
 * The DATE advances once per game day (7048 engine frames, quirk #50) —
 * far outside any single capture window, which is why it was hardcoded
 * to the new-game scenario's start value for M2. Now LIVE (pm80):
 * formatted straight from GAME_WORLD.tick via gameworld_date_from_tick()
 * (src/worldtick.h, FUN_005310d0 — day|month<<8|year<<16, no leap years),
 * which reproduces the exact same "12.Jul 1345" at the new-game tick and
 * correctly advances once M3's tick has run a whole day (see
 * docs/findings/game-world-tick.md §"FUN_005310d0"). */
#define EINW_ICON_X    40   /* live blit dst (trace2); BUTTON13 Align=center */
#define EINW_ICON_W    32
#define EINW_ICON_H    27
#define EINW_CELL_SX   36   /* kontor column origin in einwohner_haus_TP.tga */
#define KONTOR_ICON_DX 52   /* panel−52 (BUTTON14 Pos=-52, panel-relative) */
#define TOPBAR_TEXT_Y  3    /* [GAMESCREEN0] TopBarYSpacing */

#define MONEY_TARGET      30000  /* scenario start balance (the roll's landing) */
#define MONEY_DISPLAY_0   10007  /* displayed value entering the window */
#define MONEY_TICKS_PER_UPDATE 4 /* 60 ms cadence on the 17 ms/draw grid */

/* English month abbreviations — retail DAT_006c0cd4 (a 12-entry pointer
 * table at DAT_006c0d04 indexes these), live-dumped via r2: "Jan\0Feb\0
 * Mar\0Apr\0May\0Jun\0Jul\0Aug\0Sep\0Oct\0Nov\0Dec\0", 4 bytes each. Indexed
 * by gameworld_date_t.month (0=Jan), matching retail's packed-clock byte. */
static const char *const TOPBAR_MONTH_ABBREV[12] = {
    "Jan", "Feb", "Mar", "Apr", "May", "Jun",
    "Jul", "Aug", "Sep", "Oct", "Nov", "Dec",
};

static const char TOPBAR_TOWN[]   = "Luebeck";
static const char TOPBAR_POP[]    = "1831";
static const char TOPBAR_KONTOR[] = "1";

static void *g_einw_tex;     /* images/einwohner_haus_TP.tga ([TEX16033]) */
static void *g_topbar_font;  /* main.c font slot 2 (TopFontID=2) */
static int  g_money_shown = MONEY_DISPLAY_0;
static int  g_money_target = MONEY_TARGET;
static int  g_money_ticks;   /* worldrender_draw calls (1-based via ++) */
static char g_money_str[16] = "10.007";

void worldrender_set_topbar_font(void *font) { g_topbar_font = font; }


/* "%u.%s %u" — retail's live date formatter (day, month abbrev, year); see
 * gameworld_date_from_tick's doc comment for the tick->date derivation. */
static void topbar_fmt_date(char *dst, size_t cap, uint32_t tick)
{
    gameworld_date_t d = gameworld_date_from_tick(tick);
    snprintf(dst, cap, "%u.%s %u", d.day, TOPBAR_MONTH_ABBREV[d.month], d.year);
}

/* German thousands-dots: 30000 → "30.000".  Retail's live formatter is
 * Ghidra-gapped (quirk #49 notes); the dot grouping is fully determined
 * by the observed strings. */
static void topbar_fmt_money(char *dst, size_t cap, int v)
{
    char digits[12];
    int n = snprintf(digits, sizeof digits, "%d", v);
    int lead = n % 3 ? n % 3 : 3;
    size_t o = 0;
    for (int i = 0; i < n && o + 2 < cap; i++) {
        if (i >= lead && (i - lead) % 3 == 0) dst[o++] = '.';
        dst[o++] = digits[i];
    }
    dst[o] = 0;
}
/* Wire the money readout to a LIVE balance (the --load-missav path).
 * A save load snaps the display — the quirk-#49 odometer roll is the
 * NEW-GAME intro animation (0 -> the 30.000 scenario start), not a load
 * behavior; subsequent live changes keep rolling through the odometer
 * toward whatever the latest target is. */
void worldrender_set_money_live(int value)
{
    g_money_target = value;
    g_money_shown  = value;
    topbar_fmt_money(g_money_str, sizeof g_money_str, g_money_shown);
}

/* One odometer step: the largest (10^k + 7) that fits the remaining gap;
 * when not even 8 fits, snap to the target (the captured roll's last
 * delta was exactly 8, landing on 30.000 — a sub-8 tail is unobserved,
 * snapping is the conservative read). */
static void money_odometer_step(void)
{
    g_money_ticks++;
    if (g_money_ticks % MONEY_TICKS_PER_UPDATE) return;
    int rem = g_money_target - g_money_shown;
    if (rem <= 0) return;
    int delta = 0;
    for (int p = 1; p <= rem - 7 && p <= 100000000; p *= 10)
        delta = p + 7;
    g_money_shown += delta ? delta : rem;
    topbar_fmt_money(g_money_str, sizeof g_money_str, g_money_shown);
}

static void draw_topbar_icons(int screen_w)
{
    if (!sgl_LoadMemoryTexture) return;

    if (!g_einw_tex) {
        int prior = 0;
        if (sgl_SetArchive) prior = ((sgl_SetArchive_fn)sgl_SetArchive)(g_container);
        g_einw_tex = ((sgl_LoadMemoryTexture_fn)sgl_LoadMemoryTexture)(
            "images/einwohner_haus_TP.tga", 3);
        if (g_log) g_log("draw_topbar_icons: einwohner_haus_TP load → %p", g_einw_tex);
        if (sgl_SetArchive) ((sgl_SetArchive_fn)sgl_SetArchive)(prior);
    }
    if (!g_einw_tex) return;

    int panel = screen_w - PANEL_W;
    sgl_blit_alpha(g_einw_tex, 0, 0, EINW_ICON_X, 0, EINW_ICON_W, EINW_ICON_H);
    sgl_blit_alpha(g_einw_tex, EINW_CELL_SX, 0, panel - KONTOR_ICON_DX, 0,
                   EINW_ICON_W, EINW_ICON_H);
}

static void draw_topbar_text(int screen_w, uint32_t tick)
{
    if (!g_topbar_font || !sgl_SetFont || !sgl_SetTextMode || !sgl_DrawText ||
        !sgl_SetConstantColor) return;

    money_odometer_step();

    char date_str[16];
    topbar_fmt_date(date_str, sizeof date_str, tick);

    int panel = screen_w - PANEL_W;

    /* Retail: FUN_004285c0 sets black once, then each FUN_004c1780 call
     * sets font + mode before its draw.  Same call order as the live
     * trace: money, date, town, population, kontor. */
    ((sgl_SetConstantColor_fn)sgl_SetConstantColor)(0xff000000u);
    ((sgl_SetFont_fn)sgl_SetFont)(g_topbar_font);

    ((sgl_SetTextMode_fn)sgl_SetTextMode)(1);
    ((sgl_DrawText_fn)sgl_DrawText)(panel + COIN_X + COIN_W - 2,
                                    TOPBAR_TEXT_Y, g_money_str);
    ((sgl_SetTextMode_fn)sgl_SetTextMode)(2);
    ((sgl_DrawText_fn)sgl_DrawText)(panel + HOURGLASS_X + 2,
                                    TOPBAR_TEXT_Y, date_str);
    ((sgl_SetTextMode_fn)sgl_SetTextMode)(3);
    ((sgl_DrawText_fn)sgl_DrawText)(panel / 2, TOPBAR_TEXT_Y, TOPBAR_TOWN);
    ((sgl_SetTextMode_fn)sgl_SetTextMode)(1);
    ((sgl_DrawText_fn)sgl_DrawText)(EINW_ICON_X + EINW_ICON_W,
                                    TOPBAR_TEXT_Y, TOPBAR_POP);
    ((sgl_SetTextMode_fn)sgl_SetTextMode)(2);
    ((sgl_DrawText_fn)sgl_DrawText)(panel - KONTOR_ICON_DX,
                                    TOPBAR_TEXT_Y, TOPBAR_KONTOR);

    /* Leave the constant color white — alpha-loaded textures modulate by
     * it (the draw_detail_lip lesson); don't poison the next widget. */
    ((sgl_SetConstantColor_fn)sgl_SetConstantColor)(0xffffffffu);
}

void worldrender_draw(const world_t *w, int screen_w, int screen_h, uint32_t tick)
{
    if (!g_ready || !w || !w->town.layer[0]) return;
    if (!sgl_SetRenderSource || !sgl_DrawBitmapRect) return;

    const int W = w->width, H = w->height;

    /* Clip the terrain to the map viewport so it never bleeds into the top bar
     * or the right UI panel (the chrome is drawn full-screen after this and is
     * opaque, but the minimap/detail bands inside the panel are not yet drawn,
     * so without the clip the terrain would show through them).  Right edge =
     * screen_w−284 (= VP_W at 1280), bottom = screen_h, top = the 42px bar. */
    g_clip_x0 = VP_X;
    g_clip_y0 = VP_Y;
    g_clip_x1 = screen_w - PANEL_W;
    g_clip_y1 = screen_h;

    /* Exact retail framing: walk from the live scroll cell, screen origin at
     * the viewport. Screen-x of the leftmost column starts at vp_x − half_w
     * (the wide-sprite left-overhang start; save-load.md "Viewport ORIGIN
     * correction"); screen-y at the viewport top. */
    const int scol = g_scroll_col, srow = g_scroll_row;
    const int ox = VP_X - HALF_W;
    const int oy = VP_Y;

    /* Cover the viewport: enough columns for ceil((half_w+vp_w)/tile_w) plus a
     * wide-sprite margin, enough rows to fill vp_h in half_h steps plus slack
     * for tall bottom-anchored sprites drawn upward past the bottom edge. */
    const int vis_cols = (HALF_W + VP_W) / TILE_W + 4;
    const int vis_rows = VP_H / HALF_H + 8;

    /* Layer 0 = ground terrain (grass/water/road/cliff).  Layer 1 = the
     * vegetation/object overlay (trees, bushes) drawn on top, in the same
     * top-to-bottom walk so bottom-anchored sprites occlude in painter order.
     * Buildings/ships/NPCs are NOT in the .town — they are simulation objects
     * (the M3 object pass, replayed from a snapshot just below). */
    draw_layer(w->town.layer[0], W, H, scol, srow, vis_cols, vis_rows, ox, oy);

    /* Terrain runtime overlays (pm68): the coastal cliff flood/water shimmer
     * (klippen_flut) the .town doesn't carry — replayed right after the terrain
     * (it overlays the cliff tiles), the one terrain drawcall draw_layer can't
     * regenerate. */
    worldsim_terrain_overlay_draw(g_container);

    /* Structure/veg shadow pre-pass (pm67): retail draws these (0x551ffb) as an
     * early block on the bare ground, BEFORE the trees/buildings — so they must
     * paint here, between the terrain and the vegetation, or they land on top of
     * the trees (the "shadow over the tree" bug). */
    worldsim_shadow_prepass_draw(g_container);

    if (w->town.layer[1])
        draw_objects(w->town.layer[1], W, H, scol, srow, vis_cols, vis_rows, ox, oy);

    /* M3 first pixels: the in-game object pass (buildings / city wall / docks /
     * warehouses / market / NPCs / animals / ships) — runtime sim objects the
     * port doesn't simulate yet — replayed from a baked retail snapshot
     * (worldsim_snapshot.c), on top of the terrain + under the chrome. */
    worldsim_snapshot_draw(g_container);

    /* In-game UI frame chrome, painted over the clipped map (top bar + right
     * panel).  Static GAMESCREEN0 anims only — dynamic widgets are deferred. */
    draw_chrome(screen_w, screen_h);

    /* Tool-button row — composited over chrome D's wood with true alpha (the
     * first widget off the alpha wall, quirk #22).  The minimap is drawn
     * separately by main.c after this returns. */
    draw_toolbar(screen_w);

    /* Top-bar coin + hourglass AnimButtons (static frame 0 of each). */
    draw_topbar_buttons(screen_w);

    /* Top-bar einwohner/kontor icons + the five text strings (text after
     * the coin: the money string starts 2px into the coin's transparent
     * right fringe). */
    draw_topbar_icons(screen_w);
    draw_topbar_text(screen_w, tick);

    /* Detail-square top border: the parchment-scroll lip (keyed) + its alpha
     * drop-shadow (sgl_blit_alpha).  Drawn after the chrome so the detail-square
     * body (piece F) is under the shadow. */
    draw_detail_lip(screen_w);
}
