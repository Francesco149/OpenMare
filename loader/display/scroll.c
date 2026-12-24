/* scroll.c: the town glides by single pixels.  [display] scroll = smooth | original.  The study: docs/findings/town-scrolling.md.
 *
 * The view of a town (harbour, sea battle, siege) stands on a cell: a column and a row, 34 x 22 pixels for one column and two rows, and beside them the same place in
 * pixels, the origin.  The original always writes both together.  Here the origin may lie up to 33 and 21 pixels further: the REST is origin minus place of the cell,
 * never stored, so whatever in the game puts the view on a cell sets it to 0 by itself.  Code that goes by the origin is right as it is.  The rest of the code:
 *   - what walks over the cells of the view begins at its corner: for as long as it runs, the view begins a rest earlier and is as much larger;
 *   - what asks for the place of one cell of the view, or for the cell under the mouse, asks a function of ours (seven calls in the game's code are led there);
 *   - what moves the finished picture by "cells since the last turn" moves it by pixels.
 * original: nothing of this is hooked. */
#include "display.h"
#include <math.h>

#define THIS __attribute__((thiscall))
#define TOTAL AT(uint32_t, 0x6dccf8)
#define MOUSE_X AT(int, 0x6dab50)
#define MOUSE_Y AT(int, 0x6dab48)
#define CLIENT_H AT(int, 0x6dcce4)
enum { X = 5, Y = 6, W = 11, H = 12, HALF_W = 308, HALF_H = 309, DUE = 313, DELAY = 314, CELL_W = 324, CELL_H = 325, BUFFER = 332, TILES = 38, LAYERS = 12482, MAP_W = 12485, MAP_H = 12486, TOWN = 12489,     /* town_view_t in ints; */
       ROW = 12688, COL = 12689, WAS_ROW = 12690, WAS_COL = 12691, LEFT = 12692, TOP = 12693,                                                                       /* a cell is CELL_W x CELL_H + 1 */
       GHOST_COL = 12717, GHOST_ROW = 12718, GHOST_X = 12719, GHOST_Y = 12720, GHOST_COLOUR = 12723 };                                                             /* the building at the mouse */
#define SHIFTED(v)    ((uint8_t *)(v))[0xc5f4]          /* 0: the finished picture is drawn anew, not moved */
#define GHOST(v)      ((uint8_t *)(v))[0xc6b0]
#define GHOST_TILE(v) *(uint16_t *)((uint8_t *)(v) + 0xc6b2)
#define FRAMING(v)    ((uint8_t *)(v))[0x554]           /* a frame is pulled around ships */

static int g_on, g_hooked;
static int g_inside;                                    /* the view begins a rest earlier at the moment, so the rest is in its corner already */
static int g_add_x;

static int cell_x(const int *v, int col) { return v[CELL_W] * (col + 1) - v[HALF_W]; }
static int cell_y(const int *v, int row) { return v[CELL_H] + (v[CELL_H] + 1) * (row >> 1) - v[HALF_H]; }
static int rest_x(const int *v) { return g_on && !g_inside ? v[LEFT] - cell_x(v, v[COL]) : 0; }
static int rest_y(const int *v) { return g_on && !g_inside ? v[TOP] - cell_y(v, v[ROW]) : 0; }
static int up(int a, int b) { return (a + b - 1) / b; }

/* ---- the place ---- */
static void dirty(const int *v)
{
    int all[4] = { v[X], v[Y], v[X] + v[W], v[Y] + v[H] };
    ((void (__stdcall *)(int *))(uintptr_t)0x4b9650)(all);
}
static int put(int *v, int x, int y)                    /* the view to this origin, or as near as the map allows; 1 = it has moved */
{
    int cw = v[CELL_W], ch = v[CELL_H] + 1;
    if (cw <= 0 || ch <= 1 || v[MAP_W] <= 0) return 0;
    int cols = v[MAP_W] - up(v[W] + v[HALF_W], cw), rows = (v[MAP_H] - up(2 * (v[H] + v[HALF_H]), ch)) & ~1;       /* the last ones the original lets the view stand on */
    int x0 = cell_x(v, 0), y0 = cell_y(v, 0);
    x = max(x0, min(x, cell_x(v, max(cols, 0)))); y = max(y0, min(y, cell_y(v, max(rows, 0))));
    if (x == v[LEFT] && y == v[TOP]) return 0;
    v[COL] = (x - x0) / cw; v[ROW] = 2 * ((y - y0) / ch);
    v[LEFT] = x; v[TOP] = y;
    dirty(v);
    return 1;
}

/* ---- walking over the cells ---- */
typedef int (THIS *member)(int *);
typedef struct { int x, y, w, h, left, top, add; } corner;
static corner begin(int *v, int split)
{
    corner c = { v[X], v[Y], v[W], v[H], v[LEFT], v[TOP], g_add_x };
    int x = rest_x(v), y = rest_y(v);
    v[X] -= x; v[Y] -= y; v[W] += x; v[H] += y;
    if (y && v[H] % 11 == 1) v[H]++;                    /* a height with holes along the lower edge: size.c */
    v[TOP] -= y;
    /* Some of the code called from there takes the view's left edge for 0, as it is, and some asks the view for it.  Both are right with the true origin and the true
     * edge; the loops themselves read the other one */
    if (split) g_add_x = x; else v[LEFT] -= x;
    g_inside++;
    return c;
}
static void end(int *v, corner c) { v[X] = c.x; v[Y] = c.y; v[W] = c.w; v[H] = c.h; v[LEFT] = c.left; v[TOP] = c.top; g_add_x = c.add; g_inside--; }
static int THIS my_get_x(int *v) { return v[X] + g_add_x; }
#define CELLS(name, split) \
    static member real_##name; \
    static int THIS my_##name(int *v) { if (!g_on) return real_##name(v); corner c = begin(v, split); int r = real_##name(v); end(v, c); return r; }
CELLS(terrain, 0) CELLS(grid, 0) CELLS(weather, 0) CELLS(shadows, 1) CELLS(objects, 1) CELLS(animate, 1)

static char (THIS *real_creature_at)(int *, POINT, int *, uint16_t *);
static char THIS my_creature_at(int *v, POINT p, int *cell, uint16_t *id)
{
    if (!g_on) return real_creature_at(v, p, cell, id);
    corner c = begin(v, 0); char r = real_creature_at(v, p, cell, id); end(v, c);
    return r;
}
static int (THIS *real_building_at)(int *, POINT, int *);
static int THIS my_building_at(int *v, POINT p, int *cell)
{
    if (!g_on) return real_building_at(v, p, cell);
    corner c = begin(v, 0); int r = real_building_at(v, p, cell); end(v, c);
    return r;
}

/* The shadows of ships, people and animals: the one function that reads the view's left edge itself instead of asking for it.  Without this they ran away from their owners
 * by the rest, and jumped back at every cell */
static char (__cdecl *real_shadow)(void *, void *);
static char __cdecl my_shadow(void *def, void *what)
{
    int *v = AT(int *, 0x6e51ac); const int add = v ? g_add_x : 0;
    if (add) v[X] += add;
    const char r = real_shadow(def, what);
    if (add) v[X] -= add;
    return r;
}
/* Which tooltip belongs to what is below the mouse (town_view_get_current_tooltip_id).  The original takes the mouse as it is on the screen and does not look whether the
 * cell is on the map: in a zoomed town that was another building, and at the lower or right end of the map a crash.  Written anew because it reads the mouse by itself */
enum { NO_TOOLTIP = 40000, TOOLTIPS = 30000 };
static int (THIS *real_tooltip)(int *);
static int THIS my_tooltip(int *v)
{
    if (!g_on) return real_tooltip(v);
    const uint32_t top = AT(uint32_t, 0x6da5f0 + 0xc); const int *screen = AT(int, 0x6da5f0 + 0x10) > 0 && top ? AT(int *, top + 8) : NULL;
    if (!screen) return NO_TOOLTIP;
    POINT p = { screen[40], screen[41] }; int cell[2];
    dp_zoom_point((int *)&p.x, (int *)&p.y);
    const int layer = ((int (THIS *)(int *, POINT, int *))(uintptr_t)0x58d500)(v, p, cell);
    if ((uint32_t)cell[0] >= (uint32_t)v[MAP_W] || (uint32_t)cell[1] >= (uint32_t)v[MAP_H]) return NO_TOOLTIP;
    const uint32_t cells = v[LAYERS + layer]; void ***tile = AT(void ***, v[TILES] + 4 * AT(uint16_t, cells + 4 * (cell[0] + cell[1] * v[MAP_W])));
    if (!tile || ((int (THIS *)(void *))(*tile)[0x64 / 4])(tile) > 1) return NO_TOOLTIP;
    return ((int (THIS *)(void *))(*tile)[0x50 / 4])(tile) + TOOLTIPS;
}

/* ---- one cell of the view.  Not hooks: half of the callers give these functions cells and places of the map ---- */
static int *THIS cell_to_screen(int *v, int *cell, int *at)
{
    ((int *(THIS *)(int *, int *, int *))(uintptr_t)0x58dac0)(v, cell, at);
    at[0] -= rest_x(v); at[1] -= rest_y(v);
    return at;
}
static char THIS mouse_to_cell(int *v, int x, int y, int *cell) { return ((char (THIS *)(int *, int, int, int *))(uintptr_t)0x58d030)(v, x + rest_x(v), y + rest_y(v), cell); }

/* ---- what hangs on the mouse while the ground moves below it ---- */
static void ghost(int *v)
{
    int mx = MOUSE_X, my = MOUSE_Y;
    if (!GHOST(v)) return;
    dp_zoom_point(&mx, &my);
    if (my > v[Y] && MOUSE_Y < CLIENT_H && mx >= 0 && mx < v[W])
        mouse_to_cell(v, v[CELL_W] - v[HALF_W] - v[X] + mx, v[CELL_H] - v[HALF_H] - v[Y] + my, v + GHOST_COL);
    cell_to_screen(v, v + GHOST_COL, v + GHOST_X);
    if (!GHOST_TILE(v)) return;
    int may = (uint8_t)((char (THIS *)(void *, int, int, int))(uintptr_t)0x47b8c0)(AT(void *, 0x6cc95c), v[TOWN], v[COL] + v[GHOST_COL], v[ROW] + v[GHOST_ROW]);
    v[GHOST_COLOUR] = may ? -0x4b000001 : -0x7f7f80;
}

/* ---- moving: once in every turn, by time ---- */
enum { SOFT = 80 };                                     /* ms until full speed, and to a stop */
static unsigned g_want;                                 /* the ways asked for in this turn: 1 up, 2 right, 4 down, 8 left */
static struct { double x, y, vx, vy; } g_at;            /* the origin with its fraction; speed, -1 .. 1 */

static uint32_t (THIS *real_step)(int *, int);
static uint32_t THIS my_step(int *v, int way) { if (!g_on) return real_step(v, way); g_want |= 1u << ((uint8_t)way >> 6); return 0; }

static void (THIS *real_tick)(int *);
static void THIS my_tick(int *v)
{
    g_want = 0;
    if (g_on && (uint32_t)v[DUE] > TOTAL) v[DUE] = TOTAL;                       /* the original asks keys and edges every 25 ms */
    real_tick(v);
}
void dp_scroll_place(int *v, double x, double y) { put(v, (int)floor(x), (int)floor(y)); g_at.x = x; g_at.y = y; g_at.vx = g_at.vy = 0; }
static double toward(double v, int to, double by) { return v < to ? min(to, v + by) : max(to, v - by); }
static member real_sounds;                              /* the first thing in the tick after the keys: it and the next compare the place with the last turn's */
static int THIS my_sounds(int *v)
{
    if (!g_on) return real_sounds(v);
    double ms = min(om_turn_ms(), 100), vx = g_at.vx, vy = g_at.vy, k = ms / max(v[DELAY], 1) / dp_zoom.z;     /* on the screen the ground glides at the same speed at every zoom */
    g_at.vx = toward(vx, !!(g_want & 2) - !!(g_want & 8), ms / SOFT); g_at.vy = toward(vy, !!(g_want & 4) - !!(g_want & 1), ms / SOFT);
    const double slack = dp_zoom.on ? 3 : 1;            /* zoomed, the view is up to so many pixels larger than what is seen of it */
    const int still = dp_zoom_gliding() || (dp_zoom.on && !vx && !vy && !g_at.vx && !g_at.vy && g_at.x - v[LEFT] >= 0 && g_at.x - v[LEFT] < slack && g_at.y - v[TOP] >= 0 && g_at.y - v[TOP] < slack);
    int moved = 0;
    if (!still) {
        if (g_at.x < v[LEFT] || g_at.x >= v[LEFT] + slack) g_at.x = v[LEFT];
        if (g_at.y < v[TOP] || g_at.y >= v[TOP] + slack) g_at.y = v[TOP];
        g_at.x += (vx + g_at.vx) * v[CELL_W] * k;           /* the original: two cells every DELAY ms */
        g_at.y += (vy + g_at.vy) * (v[CELL_H] + 1) * k;
        int x = (int)floor(g_at.x), y = (int)floor(g_at.y);
        moved = put(v, x, y);
        if (x != v[LEFT]) g_at.vx = 0;
        if (y != v[TOP]) g_at.vy = 0;
        if (dp_zoom.on) dp_zoom_moved(v, g_at.x, g_at.y);
    }
    static int left, top;
    if (moved || left != v[LEFT] || top != v[TOP]) {
        left = v[LEFT]; top = v[TOP];
        ghost(v);
        int mx = MOUSE_X, my = MOUSE_Y;
        dp_zoom_point(&mx, &my);
        if (FRAMING(v)) ((int (THIS *)(int *, int, int))(uintptr_t)0x598ae0)(v, mx, my);
    }
    return real_sounds(v);
}

/* town_view_handle_mouse moves the finished picture, the scroll buffer and the ripples by the cells since the last turn times the size of a cell, and marks what does not
 * move with the ground.  For this one call a cell is one pixel and its place is the origin */
static member real_shift;
static int THIS my_shift(int *v)
{
    static int *of, left, top;
    if (!g_on) { of = NULL; return real_shift(v); }
    if (of != v || (!dp_zoom.on && !SHIFTED(v) && v[WAS_ROW] == v[ROW] && v[WAS_COL] == v[COL])) left = v[LEFT], top = v[TOP];     /* all is drawn anew: nothing to move */
    if (dp_zoom.on) SHIFTED(v) = 0;                     /* the screen is drawn anew in every turn, and the CPU's has nothing to move */
    int row = v[ROW], col = v[COL], was_row = v[WAS_ROW], was_col = v[WAS_COL], w = v[CELL_W], h = v[HALF_H];
    v[CELL_W] = v[HALF_H] = 1; v[ROW] = v[TOP]; v[COL] = v[LEFT]; v[WAS_ROW] = top; v[WAS_COL] = left;
    g_inside++;
    int r = real_shift(v);
    g_inside--;
    v[CELL_W] = w; v[HALF_H] = h; v[ROW] = row; v[COL] = col; v[WAS_ROW] = was_row; v[WAS_COL] = was_col;
    of = v; left = v[LEFT]; top = v[TOP];
    return r;
}

/* ---- for the mods: the place in pixels from the upper left corner of the map ---- */
int om_town_place(int *x, int *y, int set)
{
    int *v = AT(int *, 0x6e51ac);
    if (!v || v[MAP_W] <= 0 || v[CELL_W] <= 0) return 0;
    int x0 = cell_x(v, 0), y0 = cell_y(v, 0), cw = v[CELL_W], ch = v[CELL_H] + 1;
    if (dp_zoom.on) {
        if (set) dp_scroll_place(v, x0 + *x / dp_zoom.z, y0 + *y / dp_zoom.z), dp_zoom_moved(v, g_at.x, g_at.y);
        *x = (int)floor((v[LEFT] + dp_zoom.cx - x0) * dp_zoom.z + 0.5); *y = (int)floor((v[TOP] + dp_zoom.cy - y0) * dp_zoom.z + 0.5);
        return 1;
    }
    if (set && g_on) { put(v, *x + x0, *y + y0); g_at.vx = g_at.vy = 0; }
    else if (set) ((char (THIS *)(int *, int, int))(uintptr_t)0x590ae0)(v, (int)floor((double)*x / cw + 0.5), 2 * (int)floor((double)*y / ch + 0.5));
    *x = cell_x(v, v[COL]) - x0 + rest_x(v); *y = cell_y(v, v[ROW]) - y0 + rest_y(v);
    return 1;
}

static int hooks(void)
{
    static const struct { uint32_t va; void *fn, **real; } H_[] = {
#define H1(va, n) { va, (void *)my_##n, (void **)&real_##n }
        H1(0x590f30, terrain), H1(0x591440, objects), H1(0x591c50, shadows), H1(0x590e20, grid), H1(0x592000, animate), H1(0x58ff40, weather), H1(0x58d250, creature_at),
        H1(0x58d500, building_at), H1(0x58e440, step), H1(0x58b7f0, tick), H1(0x5948d0, sounds), H1(0x592e60, shift),
        H1(0x559520, shadow), H1(0x593cd0, tooltip) };
    /* who asks for the place of a cell of the view: progress of a town gate and of buildings, the building at the mouse, taking a tile away (2) and setting one, highlights */
    static const uint32_t places[] = { 0x5829a6, 0x589298, 0x587ba4, 0x58dde9, 0x58dec4, 0x58e1ca, 0x5938ca }, mouse = 0x587b3d, get_x = 0x677998 + 0x6c, was = 0x402570;
    uint32_t to[8][2];
    for (int i = 0; i < 8; i++) {
        uint32_t at = i < 7 ? places[i] : mouse;
        to[i][0] = (i < 7 ? 0x58dac0 : 0x58d030) - (at + 5); to[i][1] = (uint32_t)(uintptr_t)(i < 7 ? (void *)cell_to_screen : (void *)mouse_to_cell) - (at + 5);
        if (AT(uint8_t, at) != 0xe8 || memcmp((void *)(uintptr_t)(at + 1), &to[i][0], 4)) { om_log("scroll: %08x is not the game's", at); return 0; }
    }
    uint32_t mine = (uint32_t)(uintptr_t)my_get_x;
    if (!om_patch(get_x, &was, &mine, 4)) return 0;
    for (int i = 0; i < 8; i++) om_patch((i < 7 ? places[i] : mouse) + 1, &to[i][0], &to[i][1], 4);
    for (unsigned i = 0; i < sizeof H_ / sizeof *H_; i++) if (!om_hook(H_[i].va, H_[i].fn, H_[i].real)) return 0;
    return 1;
}

int dp_scroll_set(const char *value)                    /* any time between two frames; 1 = done */
{
    int on = _stricmp(value, "original") != 0;
    if (on == g_on) return 1;
    if (on && !g_hooked && !(g_hooked = hooks())) return 0;
    int *v = AT(int *, 0x6e51ac);
    if (!on && v && v[MAP_W] > 0 && (rest_x(v) || rest_y(v))) {                 /* back onto the cell, and all of it drawn anew, as the original does after a change of the season */
        v[LEFT] = cell_x(v, v[COL]); v[TOP] = cell_y(v, v[ROW]);
        v[WAS_COL] = v[COL]; v[WAS_ROW] = v[ROW]; SHIFTED(v) = 0;
        dirty(v);
        int **buffer = (int **)v[BUFFER];
        ((void (THIS *)(void *))(uintptr_t)(*buffer)[13])(buffer);
        ghost(v);
    }
    g_on = om_town_smooth = on;
    g_at.vx = g_at.vy = 0;
    om_log("scroll: the town moves by %s", on ? "pixels" : "cells, as in the original");
    return 1;
}
