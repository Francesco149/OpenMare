/* sea.c: the wheel zooms the sea map too.  [display] zoom = on | off.  How it hangs together: loader/docs/display.md "Zoom on the sea map".
 *
 * As in zoom.c the view is told to be 1 / zoom times as large as its place on the screen, and the graphics card puts what it draws into that place.  What is different here:
 *   - marks, names and routes keep their size.  They hang on their town (or point), not on a pixel of the picture;
 *   - so there are three layers: map, animals and waves below; the marks; ships, storms and clouds above them, as in the original;
 *   - who points at a mark means it: the mouse is moved to where the mark would be without zoom, and the game's own code finds it there.
 * Only drawing and the mouse: nothing in here is known to the world, so a network game stays in step. */
#include "display.h"
#include <math.h>

#define THIS __attribute__((thiscall))
#define CLIENT_W AT(int, 0x6dcce0)
#define CLIENT_H AT(int, 0x6dcce4)
#define NOW AT(uint32_t, 0x6dccf0)
enum { X = 5, Y = 6, W = 11, H = 12, SPRITES = 172 / 4, FLAG = 204 / 4, WAY_COUNT = 10524 / 4, WRECK_X = 10420 / 4, WRECK_Y = 10424 / 4, WRECKS = 10716 / 4, LAST = 10508 / 4, DELAY = 10520 / 4 };    /* ui_nav_map_t in ints */
enum { PLACE_X = 10724 / 2, PLACE_Y, WAY = 10452 / 2, BOB = 11020 / 2 };             /* .. in int16: the corner of what is seen, in pixels of the map; the numbered points of a route */
enum { BANDED = 11044, SHIFTED = 11051 };               /* .. in bytes: a rectangle is being drawn around ships; 0: the next scrolling draws all anew instead of moving the finished picture */
enum { MAP_W = 2400, MAP_H = 1800, SITES = 40, SITE = 13, DOT = 26, ICON = 20, GLIDE = 130 };
#define TABLE ((int32_t *)(uintptr_t)0x6ddb90)          /* for each site of a town the places of its dot, name, marks and ships' label, all in pixels of the map */

dp_zoom_state dp_sea = { .z = 1 };
static int g_enabled, g_hooked;
static double g_want = 1, g_from, g_ms = -1;            /* as in zoom.c */
static double g_px, g_py;                               /* the corner of what is seen, in pixels of the map */
static double g_ax, g_ay; static int g_mx, g_my;        /* this point of the map stays below this pixel of the view's place */
static int g_x, g_y, g_w, g_h;                          /* place and size this file has given the view: another one is the game's */
static int g_edge_w, g_edge_h;                          /* the screen's size for the tick, which scrolls when the mouse is at its edge */

static int *sea(void) { return AT(int *, 0x6cbdd8); }
static int16_t *place(int *v) { return (int16_t *)v + PLACE_X; }
static int may(const int *v) { return v && ((const uint8_t *)v)[72] && v[W] > 0 && v[H] > 0 && v[W] <= MAP_W && v[H] <= MAP_H && AT(uint8_t, 0x6e59cc) == 0xff; }

/* ---- size and place ---- */
static double least(const int *v) { const double w = dp_sea.on ? dp_sea.w : v[W], h = dp_sea.on ? dp_sea.h : v[H]; return max(max(w / MAP_W, h / MAP_H), 0.5); }
static void frame(const int *v)                         /* what the small map shows of it, as in ui_nav_map_center_on */
{
    int *small = AT(int *, 0x6cc940); const double fx = 2400 / 260.0, fy = 1800 / 227.0;
    const int x = (int)(place((int *)v)[0] / fx), y = (int)(place((int *)v)[1] / fy);
    if (small) ((int (THIS *)(int *, int, int, int, int))(uintptr_t)0x46ebf0)(small, x, y, (int)(v[W] / fx + x), (int)(v[H] / fy + y));
}
static void look(int *v)                                /* the view to g_px, g_py, as near as the map allows */
{
    const double z = dp_sea.z;
    g_px = max(0, min(g_px, MAP_W - dp_sea.w / z)); g_py = max(0, min(g_py, MAP_H - dp_sea.h / z));
    const double x = floor(g_px * z + 0.5) / z, y = floor(g_py * z + 0.5) / z;         /* a whole pixel of the screen: map and marks move together */
    g_x = max(0, min((int)floor(x), MAP_W - v[W])); g_y = max(0, min((int)floor(y), MAP_H - v[H]));
    dp_sea.cx = x - g_x; dp_sea.cy = y - g_y;
    if (place(v)[0] != g_x || place(v)[1] != g_y) place(v)[0] = g_x, place(v)[1] = g_y, frame(v);
}
static void fit(int *v, double z)
{
    v[W] = g_w = min((int)ceil(dp_sea.w / z) + 1, MAP_W); v[H] = g_h = min((int)ceil(dp_sea.h / z) + 1, MAP_H);
    frame(v);
}
static void follow(int *v)                              /* the game has put it somewhere: the small map, a town, a ship */
{
    if (place(v)[0] != g_x) g_px = place(v)[0];
    if (place(v)[1] != g_y) g_py = place(v)[1];
    if (place(v)[0] != g_x || place(v)[1] != g_y) look(v);
}

/* ---- from turn to turn ---- */
static void anew(int *v) { ((uint8_t *)v)[SHIFTED] = 0; }        /* what is on the screen is no picture at zoom 1: ui_nav_map scrolling (4538e0) would move it, up to 128 pixels a turn, and take that part out of the dirty rectangles */
static void glide(void) { g_from = dp_sea.z; g_ms = 0; g_ax = g_px + g_mx / dp_sea.z; g_ay = g_py + g_my / dp_sea.z; }
static void enter(int *v)
{
    dp_sea.x = v[X]; dp_sea.y = v[Y]; dp_sea.w = v[W]; dp_sea.h = v[H]; dp_sea.z = 1; dp_sea.cx = dp_sea.cy = 0;
    g_px = g_x = place(v)[0]; g_py = g_y = place(v)[1]; g_w = v[W]; g_h = v[H];
    dp_sea.on = 1;
}
static void leave(int *v, int gone)                     /* gone: the picture jumps, so the middle of the map has to stay */
{
    if (!dp_sea.on) return;
    dp_sea.on = 0;
    if (v && v[W] == g_w && v[H] == g_h) {              /* else the game has given it another size: that one is right */
        follow(v);
        const double z = dp_sea.z;
        if (gone) g_px += (dp_sea.w / z - dp_sea.w) / 2, g_py += (dp_sea.h / z - dp_sea.h) / 2;
        v[W] = dp_sea.w; v[H] = dp_sea.h;
        place(v)[0] = max(0, min((int)floor(g_px + 0.5), MAP_W - v[W])); place(v)[1] = max(0, min((int)floor(g_py + 0.5), MAP_H - v[H]));
        frame(v);
    }
    dp_sea.z = 1; dp_sea.cx = dp_sea.cy = 0; g_ms = -1;
    if (v) anew(v);
    dp_mirror_back();
}
static int g_seen;                                      /* the last turn has shown the map zoomed: else no glide */
static void turn(void)
{
    static DWORD asked; static unsigned before;
    int *v = sea(); const int can = g_enabled && may(v);
    g_edge_w = CLIENT_W; g_edge_h = CLIENT_H;
    dp_sea.need = can && g_want != 1;
    if (dp_sea.on && v && (v[W] != g_w || v[H] != g_h)) leave(v, 1);        /* another size of the screen */
    if (dp_sea.on && (!can || !(dp_zoom_blind() || dp_mirror_alive()))) {
        static DWORD at[3]; static int n;
        if (can && dp_mirror_troubles() != before) {
            const DWORD now = GetTickCount();
            om_log("zoom: the graphics card's picture is gone: the sea map at 1 until it is back");
            if (n >= 3 - 1 && now - at[(n + 1) % 3] < 120000) dp_zoom_gives_up("the graphics card has failed three times"), g_want = 1, n = 0; else at[n++ % 3] = now;
        }
        leave(v, 1);
        g_seen = can;
        return;
    }
    before = dp_mirror_troubles();
    if (!dp_sea.on) {
        if (!dp_sea.need) { asked = 0; g_seen = can; return; }
        if (!asked) asked = GetTickCount() | 1;
        if (!dp_zoom_blind() && !dp_mirror_trusted()) {
            if ((int)(GetTickCount() - asked) > (dp_mirror_off ? 0 : 5000)) dp_zoom_gives_up("the graphics card does not take part"), g_want = 1, asked = 0;
            return;
        }
        asked = 0;
        enter(v);
        g_want = max(g_want, least(v));
        if (!g_seen) {                                  /* the same middle as it had at zoom 1 */
            g_px += (dp_sea.w - dp_sea.w / g_want) / 2; g_py += (dp_sea.h - dp_sea.h / g_want) / 2;
            dp_sea.z = g_want; g_ms = -1;
            fit(v, g_want); look(v);
        } else glide();
        g_seen = 1;
    }
    follow(v);
    if (g_ms >= 0) {
        g_ms += min(om_turn_ms(), 50);
        const double u = min(g_ms / GLIDE, 1), s = 1 - (1 - u) * (1 - u) * (1 - u);
        dp_sea.z = u < 1 ? g_from * pow(g_want / g_from, s) : g_want;
        g_px = g_ax - g_mx / dp_sea.z; g_py = g_ay - g_my / dp_sea.z;
        if (u >= 1) g_ms = -1;
        if (u >= 1 && g_want == 1) { leave(v, 0); dp_mouse_again(); return; }
        fit(v, dp_sea.z); look(v);
        if (u >= 1) dp_mouse_again();
    }
    g_edge_w += v[W] - dp_sea.w; g_edge_h += v[H] - dp_sea.h;
    anew(v);
    dp_mirror_redraw();
}
int dp_sea_hide(void)                                   /* as dp_zoom_hide */
{
    static int n;
    if (!dp_sea.need && !(g_enabled && g_want != 1 && !g_seen && may(sea()) && dp_mirror_trusted())) return n = 0;
    return dp_sea.on || g_seen || n++ >= 8 ? 0 : 1;
}

/* ---- the player ---- */
static void step(int way, POINT p)
{
    static const double steps[] = { 0.5, 0.65, 0.8, 1, 1.25, 1.5, 2, 2.5, 3 };
    int *v = sea(); const double lo = least(v); double to = g_want;
    if (way > 0) { for (int i = 0; i < 9; i++) if (steps[i] > g_want * 1.01) { to = steps[i]; break; } }
    else if (way < 0) { to = min(lo, g_want); for (int i = 8; i >= 0; i--) if (steps[i] < g_want * 0.99) { to = max(steps[i], lo); break; } }
    else to = 1;
    const int same = to == g_want;
    g_want = to;
    dp_zoom_tell(to);
    if (same) return;
    g_mx = p.x - v[X]; g_my = p.y - v[Y]; g_seen = 1;
    if (dp_sea.on) follow(v), glide();
}
static POINT middle(const int *v) { return (POINT){ v[X] + (dp_sea.on ? dp_sea.w : v[W]) / 2, v[Y] + (dp_sea.on ? dp_sea.h : v[H]) / 2 }; }
static int over(POINT p)                                /* the mouse is above the map, and nothing else wants it */
{
    const int *v = sea();
    return g_enabled && dp.renderer && may(v) && !AT(int, 0x6cc3bc) && p.x >= v[X] && p.y >= v[Y] && p.x < v[X] + (dp_sea.on ? dp_sea.w : v[W]) && p.y < v[Y] + (dp_sea.on ? dp_sea.h : v[H]);
}
int dp_sea_wheel(POINT p, int delta)                    /* 1 = it was for the zoom */
{
    static int sum;
    if (!over(p)) return sum = 0;
    if (GetKeyState(VK_MBUTTON) < 0) return 1;          /* the map is being dragged */
    if (sum * delta < 0) sum = 0;
    sum += delta;
    for (; sum >= 120; sum -= 120) step(1, p);
    for (; sum <= -120; sum += 120) step(-1, p);
    return 1;
}
int dp_sea_click(POINT p) { if (!over(p) || g_want == 1) return 0; step(0, p); return 1; }
int dp_sea_key(void) { if (!g_enabled || !may(sea())) return 0; step(0, middle(sea())); return 1; }
int dp_sea_zoom(double *z, int set)                     /* for tests: the middle stays */
{
    int *v = sea();
    if (!g_enabled || !may(v)) return 0;
    if (set) {
        const POINT p = middle(v);
        g_want = max(least(v), min(*z, 3)); g_seen = 1; g_mx = p.x - v[X]; g_my = p.y - v[Y];
        if (dp_sea.on) follow(v), glide();
    }
    *z = dp_sea.z;
    return 1;
}
int om_sea_place(int *x, int *y, int set)               /* for the mods, as om_town_place */
{
    int *v = sea();
    if (!may(v)) return 0;
    if (!dp_sea.on) {
        if (set) ((int (THIS *)(int *, int, int))(uintptr_t)0x44f490)(v, *x + v[W] / 2, *y + v[H] / 2);
        *x = place(v)[0]; *y = place(v)[1];
        return 1;
    }
    follow(v);
    if (set) g_px = *x / dp_sea.z, g_py = *y / dp_sea.z, look(v);
    *x = (int)floor(g_px * dp_sea.z + 0.5); *y = (int)floor(g_py * dp_sea.z + 0.5);
    return 1;
}

/* ---- scrolling: the tick finds out which way, how far is a matter of time and zoom ---- */
static struct { int on, x, y; double by; } g_tick;
static void (THIS *real_tick)(int *);
static void THIS my_tick(int *v)
{
    if (!dp_sea.on || v != sea()) { real_tick(v); return; }
    follow(v);
    const int delay = max(v[DELAY], 1);
    g_tick.on = 1; g_tick.x = g_x; g_tick.y = g_y; g_tick.by = min(om_turn_ms(), 100) / delay / dp_sea.z;
    v[LAST] = NOW - (delay / MAP_H + 1);                /* it goes at least one pixel then */
    real_tick(v);
    g_tick.on = 0;
}
static void (THIS *real_preview)(int *, int, int);      /* the first thing after the scrolling; all that follows in the tick reckons with the new place */
static void THIS my_preview(int *v, int x, int y)
{
    if (g_tick.on && v == sea()) {
        const int dx = place(v)[0] - g_tick.x, dy = place(v)[1] - g_tick.y;
        g_tick.on = 0;
        if (dx) g_px += (dx > 0 ? MAP_W : -MAP_W) * g_tick.by;
        if (dy) g_py += (dy > 0 ? MAP_H : -MAP_H) * g_tick.by;
        if (dx || dy) {
            look(v);
            if (dx > 0 && g_x == MAP_W - v[W]) g_px = MAP_W;         /* the view is up to two pixels larger than what is seen: the game thinks it has arrived */
            if (dy > 0 && g_y == MAP_H - v[H]) g_py = MAP_H;
            if (dx < 0 && !g_x) g_px = 0;
            if (dy < 0 && !g_y) g_py = 0;
            look(v);
        }
    }
    real_preview(v, x, y);
}

/* ---- the mouse ---- */
static int on_screen(double map, double corner, int at) { return at + (int)floor(map * dp_sea.z + 0.5) - (int)floor(corner * dp_sea.z + 0.5); }        /* a point of the map */
static int hangs(int px, int py, int mx, int my, int x, int y, int w, int h, int *to)        /* something of w x h, x, y from the point mx, my it hangs on: is the mouse on it? */
{
    const int dx = px - on_screen(mx, dp_sea.cx + g_x, dp_sea.x) - x, dy = py - on_screen(my, dp_sea.cy + g_y, dp_sea.y) - y;
    if (dx < 0 || dy < 0 || dx >= w || dy >= h) return 0;
    to[0] = mx - g_x + x + dx; to[1] = dp_sea.y + my - g_y + y + dy;
    return 1;
}
static void point(int *x, int *y)                       /* of the screen -> of the view */
{
    int *v = sea(), to[2]; const int px = *x, py = *y, dx = px - dp_sea.x, dy = py - dp_sea.y;
    if (dx > 1) *x = dx < dp_sea.w ? max(2, min((int)floor(dp_sea.cx + (dx + 0.5) / dp_sea.z), v[W] - 1)) : v[W] + dx - dp_sea.w;
    if (dy > 0) *y = dy < dp_sea.h ? v[Y] + max(1, min((int)floor(dp_sea.cy + (dy + 0.5) / dp_sea.z), v[H] - 2)) : v[Y] + v[H] + dy - dp_sea.h;
    if (dy > 0 && dy < dp_sea.h && py == CLIENT_H - 1) *y = v[Y] + v[H] - 1;           /* the edge of the screen, at which the map scrolls: this row and no other */
    if (dx < 0 || dy < 0 || dx >= dp_sea.w || dy >= dp_sea.h || ((const uint8_t *)v)[BANDED]) return;
    for (int i = 0; i < min(v[WAY_COUNT], 8); i++) { const int16_t *p = (int16_t *)v + WAY + 2 * i; if (hangs(px, py, p[0], p[1], -9, -9, 18, 18, to)) goto found; }
    if (dp_mirror_mark_at(px, py)) {
        static const struct { int8_t of, dx, dy, w, h; } part[] = { { 0, 0, 0, DOT, DOT }, { 4, 0, 0, ICON, ICON }, { 4, ICON, 0, ICON, ICON }, { 4, 0, ICON, ICON, ICON }, { 4, ICON, ICON, ICON, ICON }, { 6, 0, 0, 55, 25 } };
        for (int k = 0; k < 6; k++) for (int i = 0; i < SITES; i++) {
            const int32_t *t = TABLE + SITE * i, mx = t[0] + DOT / 2, my = t[1] + DOT / 2;
            if (hangs(px, py, mx, my, t[part[k].of] - mx + part[k].dx, t[part[k].of + 1] - my + part[k].dy, part[k].w, part[k].h, to)) goto found;
        }
        for (int i = 0; i < v[WRECKS]; i++) if (hangs(px, py, ((int *)(uintptr_t)v[WRECK_X])[i], ((int *)(uintptr_t)v[WRECK_Y])[i], -19, -19, 38, 38, to)) goto found;
    }
    return;
found:                                                  /* a mark at the edge may hang out of the unzoomed view, where the game does not look */
    if (to[0] > 1 && to[1] > v[Y] && to[0] < v[X] + v[W] && to[1] < v[Y] + v[H]) *x = to[0], *y = to[1];
}
void dp_sea_point(int *x, int *y) { if (dp_sea.on) point(x, y); }
void dp_sea_screen(int mx, int my, int *x, int *y)
{
    int *v = sea();
    if (dp_sea.on) *x = on_screen(mx, g_x + dp_sea.cx, dp_sea.x), *y = on_screen(my, g_y + dp_sea.cy, dp_sea.y);
    else *x = v[X] + mx - place(v)[0], *y = v[Y] + my - place(v)[1];
}
static void (THIS *real_mouse)(int *, int *, int);
static void THIS my_mouse(int *v, int *at, int what)
{
    int p[2] = { at[0], at[1] };
    if (dp_sea.on && v == sea()) follow(v), point(&p[0], &p[1]);
    real_mouse(v, p, what);
}
#define FROM_SEA ((uint32_t)(uintptr_t)__builtin_return_address(0) - 0x448c70 < 0x45c030 - 0x448c70)        /* the code of the sea map */
static int *(THIS *real_get_mouse)(int *, int *);
static int *THIS my_get_mouse(int *screen, int *to)
{
    const int mine = dp_sea.on && FROM_SEA;
    real_get_mouse(screen, to);
    if (mine) point(&to[0], &to[1]);
    return to;
}
#define OUTSIDE(v) (dp_sea.on && (v) == sea() && !FROM_SEA)
static int *THIS my_get_size(int *v, int *to) { const int o = OUTSIDE(v); to[0] = o ? dp_sea.w : v[W]; to[1] = o ? dp_sea.h : v[H]; to[2] = v[13]; return to; }
static int THIS my_get_w(int *v) { return OUTSIDE(v) ? dp_sea.w : v[W]; }
static int THIS my_get_h(int *v) { return OUTSIDE(v) ? dp_sea.h : v[H]; }

/* ---- drawing ---- */
typedef int (THIS *member)(int *);
static void (THIS *real_draw)(int *, int, int, int, int);
static void THIS my_draw(int *v, int a, int b, int c, int d)
{
    if (!dp_sea.on || v != sea()) { real_draw(v, a, b, c, d); return; }
    dp_mirror_sea(SEA_GROUND);
    real_draw(v, a, b, c, d);
    dp_mirror_sea(SEA_END);
}
/* What hangs on a town: the game draws it at zoom 1, straight onto the screen, on a map on which only the towns are zoom times as far from each other */
static int flat(int *v, member fn)
{
    int32_t was[SITES * SITE]; const int w = v[W], h = v[H];
    memcpy(was, TABLE, sizeof was);
    for (int32_t *t = TABLE; t < TABLE + SITES * SITE; t += SITE) {
        const int mx = t[0] + DOT / 2, my = t[1] + DOT / 2, dx = (int)floor(mx * dp_sea.z + 0.5) - mx, dy = (int)floor(my * dp_sea.z + 0.5) - my;
        for (int i = 0; i < 8; i += 2) t[i] += dx, t[i + 1] += dy;
    }
    place(v)[0] = (int)floor((g_x + dp_sea.cx) * dp_sea.z + 0.5); place(v)[1] = (int)floor((g_y + dp_sea.cy) * dp_sea.z + 0.5);
    v[W] = dp_sea.w; v[H] = dp_sea.h;
    dp_mirror_flat(1);
    const int r = fn(v);
    dp_mirror_flat(0);
    v[W] = w; v[H] = h; place(v)[0] = g_x; place(v)[1] = g_y;
    memcpy(TABLE, was, sizeof was);
    return r;
}
#define DRAWING(v) (dp_sea.world && (v) == sea())
#define FLAT(name) static member real_##name; static int THIS my_##name(int *v) { return DRAWING(v) ? flat(v, real_##name) : real_##name(v); }
FLAT(towns) FLAT(names) FLAT(states) FLAT(labels)
static member real_waves; static int THIS my_waves(int *v) { if (DRAWING(v)) dp_mirror_sea(SEA_ABOVE); return real_waves(v); }        /* the first of what is drawn over the marks */
static uint32_t picture(uint32_t entry) { return entry ? AT(uint32_t, entry + 4) : 0; }
static int ships(int *v, member fn)                     /* the ships are zoomed; their flags with the number of a convoy, and the arrows above them, keep their size */
{
    if (!DRAWING(v)) return fn(v);
    for (int i = 0; i < 4; i++) dp_sea.sprite[i] = picture(v[SPRITES + i]);
    dp_sea.arrow = picture(((uint32_t (THIS *)(void *, int))(uintptr_t)0x4b3dd0)((void *)0x6da820, 30039)); dp_sea.bob = ((uint16_t *)v)[BOB];
    dp_sea.label = 1;
    const int r = fn(v);
    dp_sea.label = 0;
    return r;
}
static member real_marks, real_ships;
static int THIS my_marks(int *v) { return ships(v, real_marks); }
static int THIS my_ships(int *v) { return ships(v, real_ships); }
/* Lines keep their width: only their ends move.  A piece of a route is three lines side by side, the first of them in the middle */
static int g_route;
static int (THIS *real_routes)(int *, int *);
static int THIS my_routes(int *v, int *at)
{
    if (!DRAWING(v)) return real_routes(v, at);
    dp_mirror_sea(SEA_MARKS);
    g_route = 1;
    const int r = real_routes(v, at);
    g_route = 0;
    return r;
}
static int (__cdecl *real_line)(int, int, int, int);
static int __cdecl my_line(int x0, int y0, int x1, int y1)
{
    static int m[4];
    if (!dp_sea.world) return real_line(x0, y0, x1, y1);
    int p[4] = { x0, y0, x1, y1 };
    if (!g_route || g_route == 1) memcpy(m, p, sizeof m);
    for (int i = 0; i < 4; i++) p[i] += i & 1 ? on_screen(m[i] - dp_sea.y + g_y, g_y + dp_sea.cy, dp_sea.y) - m[i] : on_screen(m[i] + g_x, g_x + dp_sea.cx, dp_sea.x) - m[i];
    if (g_route) g_route = g_route % 3 + 1;
    dp_mirror_flat(1);
    const int r = real_line(p[0], p[1], p[2], p[3]);
    dp_mirror_flat(0);
    return r;
}

static int hooks(void)
{
    static const struct { uint32_t slot, was; void *fn; } slot[] = { { 0x40, 0x402470, my_get_size }, { 0x44, 0x4bdac0, my_get_w }, { 0x48, 0x4bdae0, my_get_h } };
    static const struct { uint32_t va; uint8_t code[6]; int *now; } edge[] = { { 0x44de13, { 0x8b, 0x0d, 0xe0, 0xcc, 0x6d, 0x00 }, &g_edge_w }, { 0x44de1f, { 0x8b, 0x15, 0xe4, 0xcc, 0x6d, 0x00 }, &g_edge_h } };        /* mov ecx, [client_w]; mov edx, [client_h] */
    static const struct { uint32_t va; void *fn, **real; } H_[] = {
#define H1(va, n) { va, (void *)my_##n, (void **)&real_##n }
        H1(0x4499d0, mouse), H1(0x44ab70, draw), H1(0x44b330, routes), H1(0x44b630, waves), H1(0x44bcc0, towns), H1(0x44bfd0, states), H1(0x44c3b0, labels), H1(0x452600, names), H1(0x44cbf0, ships),
        H1(0x4530b0, marks), H1(0x44dce0, tick), H1(0x451230, preview), H1(0x4b77f0, get_mouse), H1(0x4bd680, line) };
    g_edge_w = CLIENT_W; g_edge_h = CLIENT_H;
    for (int i = 0; i < 2; i++) { uint8_t now[6]; const uint32_t to = (uint32_t)(uintptr_t)edge[i].now; memcpy(now, edge[i].code, 6); memcpy(now + 2, &to, 4); if (!om_patch(edge[i].va, edge[i].code, now, 6)) return 0; }
    for (int i = 0; i < 3; i++) { const uint32_t fn = (uint32_t)(uintptr_t)slot[i].fn; if (!om_patch(0x66da48 + slot[i].slot, &slot[i].was, &fn, 4)) return 0; }
    for (unsigned i = 0; i < sizeof H_ / sizeof *H_; i++) if (!om_hook(H_[i].va, H_[i].fn, H_[i].real)) return 0;
    return 1;
}
void dp_sea_set(int on)                                 /* zoom.c, between two frames */
{
    if (on && !g_hooked) {
        g_hooked = hooks() ? 1 : -1;
        if (g_hooked < 0) om_log("zoom: the sea map is not the one it knows: off there");
        else if (!dp_zoom_blind()) om_on_frame(turn);
    }
    if (!on) g_want = 1;                                /* turn() brings it back */
    g_enabled = dp_sea.enabled = on && g_hooked > 0;
}
void dp_sea_turn(double want) { g_want = want; turn(); }        /* a host turns the loop itself */
