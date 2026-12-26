/* zoom.c: the wheel zooms the town.  [display] zoom = on | off.  How it hangs together: loader/docs/display.md "Zoom".
 *
 * The view of a town draws whatever size it is told, so a zoom is a view that is 1 / zoom times as large as its place on the screen.  While it is in force
 *   - the view's calls go to a target of their own on the graphics card (mirror.c), and one step of the shader puts it into its place, enlarged or reduced;
 *   - everything is drawn anew in every turn (one dirty rectangle over everything), because the interface is blended over what lies below it;
 *   - the CPU draws nothing of the view.  It could not: its surface has the size of the screen;
 *   - the code of the view gets the mouse in the view's pixels, the code of the interface gets the size the view has on the screen.
 * At zoom 1 none of that is in force: the game draws as ever, and one turn that draws everything brings the CPU's surfaces up to date again. */
#include "display.h"
#include <math.h>
#include <stdlib.h>

#define THIS __attribute__((thiscall))
#define CLIENT_W AT(int, 0x6dcce0)
#define CLIENT_H AT(int, 0x6dcce4)
enum { X = 5, Y = 6, W = 11, H = 12, HALF_W = 308, HALF_H = 309, CELL_W = 324, CELL_H = 325, BUFFER = 332, MAP_W = 12485, MAP_H = 12486, TOWN = 12489,
       ROW = 12688, COL = 12689, WAS_ROW = 12690, WAS_COL = 12691, LEFT = 12692, TOP = 12693 };       /* town_view_t in ints, as in scroll.c */
enum { GLIDE = 130 };                                   /* ms from one step to the next */

dp_zoom_state dp_zoom = { .z = 1 };
static int g_blind;                                     /* a host: no card, nothing of the town is drawn, but the game does all it does at this zoom */
static int g_enabled, g_hooked, g_test;                 /* test: zoom 1, the view in its own target, the CPU draws as well: the same picture, and `renderer = check` proves it */
static double g_want = 1;                               /* what the player has chosen; stays when he looks at something else */
static double g_from, g_ms;                             /* the glide: where it began, how long it has gone on; g_ms < 0: none */
static double g_px, g_py;                               /* the corner of what is seen, in the view's pixels from the map's origin (as LEFT, TOP) */
static double g_ax, g_ay; static int g_mx, g_my;        /* this point of the map stays below this pixel of the view's place */
static int g_bottom;                                    /* the lower edge for town_view_on_mouse and for what makes ripples */

int dp_zoom_blind(void) { return g_blind; }
static int *town(void) { return AT(int *, 0x6e51ac); }
static int may(const int *v)                            /* a town, seen, and no battle */
{
    return v && v[MAP_W] > 0 && v[CELL_W] > 0 && ((const uint8_t *)v)[72] && (uint32_t)v[TOWN] < AT(uint32_t, 0x6de4b0) && AT(uint8_t, 0x6e59cc) == 0xff;
}

/* ---- size and place of the view ---- */
static double least(const int *v)                       /* never more than the map, nor than the card has room for */
{
    const double w = v[CELL_W] * (v[MAP_W] - 2) - v[HALF_W], h = (v[CELL_H] + 1) * (v[MAP_H] / 2 - 2) - v[HALF_H];
    double z = max((dp_zoom.on ? dp_zoom.w : v[W]) / w, (dp_zoom.on ? dp_zoom.h : v[H]) / h);
    return max(z, 0.5);
}
static void anew(int *v)                                /* the ground too */
{
    v[WAS_COL] = v[COL]; v[WAS_ROW] = v[ROW]; ((uint8_t *)v)[0xc5f4] = 0;
    int **buffer = (int **)v[BUFFER];
    ((void (THIS *)(void *))(uintptr_t)(*buffer)[13])(buffer);
}
int dp_zoom_anew(void)                                  /* mirror.c: the ground of the town in view, please; 1 = there is one */
{
    int *v = town();
    if (!v || v[MAP_W] <= 0 || !v[BUFFER]) return 0;
    anew(v);
    return 1;
}
/* The ripples' field of heights has the size of the screen and forgets everything with another size.  A larger view needs a larger one; what moves in it stays.  Smaller again only in the next
 * turn (turn()): until then the game has not yet moved it along with the ground */
enum { WAVES = 360, FIELD_W = 1, FIELD_H = 2, NOW = 6, BEFORE = 7, BLOCKS = 11, FIRST = 26 };      /* of the view, then of the field, in ints; FIRST: in int16, x and y of a block, 8 bytes each */
static void field(int *v, int w, int h)
{
    int *r = v + WAVES; const int was = r[FIELD_W], n = min(r[BLOCKS], 4000);
    if (!((const uint8_t *)v)[1316] || !was || (r[FIELD_W] == w && r[FIELD_H] == h)) return;
    struct { int16_t x, y; uint8_t now[8][8], before[8][8]; } *k = malloc((n + 1) * sizeof *k);
    if (!k) return;
    for (int i = 0; i < n; i++) {
        k[i].x = ((int16_t *)r)[FIRST + 4 * i]; k[i].y = ((int16_t *)r)[FIRST + 1 + 4 * i];
        for (int y = 0; y < 8; y++) for (int b = 0; b < 2; b++) memcpy(b ? k[i].before[y] : k[i].now[y], (void *)(uintptr_t)(r[b ? BEFORE : NOW] + (8 * k[i].y + y) * (was + 2) + 8 * k[i].x), 8);
    }
    ((void (THIS *)(int *, int, int))(uintptr_t)0x59da40)(r, w, h);
    for (int i = 0; i < n; i++) {
        if (k[i].x < 0 || k[i].y < 0 || k[i].x >= w / 8 || k[i].y >= h / 8) continue;
        ((void (THIS *)(int *, int, int))(uintptr_t)0x59e290)(r, k[i].x, k[i].y);
        for (int y = 0; y < 8; y++) for (int b = 0; b < 2; b++) memcpy((void *)(uintptr_t)(r[b ? BEFORE : NOW] + (8 * k[i].y + y) * (w + 2) + 8 * k[i].x), b ? k[i].before[y] : k[i].now[y], 8);
    }
    free(k);
}
static void size(int *v, int w, int h)
{
    if (h % 11 == 1) h++;                               /* a height with holes along the lower edge: size.c */
    if (v[W] == w && v[H] == h) return;
    int **buffer = (int **)v[BUFFER];
    v[W] = w; v[H] = h;
    field(v, max(v[X] + w, v[WAVES + FIELD_W]), max(v[Y] + h, v[WAVES + FIELD_H]));
    ((void (THIS *)(void *, int, int, int, int))(uintptr_t)(*buffer)[3])(buffer, w, h, v[X], v[Y]);
    anew(v);
    int *mini = AT(int *, 0x6e51c0);                    /* its frame looks at the cell only */
    if (mini) mini[44]++, ((int (THIS *)(int *))(uintptr_t)0x59d400)(mini);
}
static void fit(int *v, double z)                       /* the view large enough for this zoom */
{
    size(v, dp_zoom.test ? dp_zoom.w : (int)ceil(dp_zoom.w / z) + 1, dp_zoom.test ? dp_zoom.h : (int)ceil(dp_zoom.h / z) + 1);
}
static void look(int *v)                                /* the view to g_px, g_py, as near as the map allows */
{
    dp_scroll_place(v, g_px, g_py);
    const double w = max(v[W] - dp_zoom.w / dp_zoom.z, 0), h = max(v[H] - dp_zoom.h / dp_zoom.z, 0);
    dp_zoom.cx = max(0, min(g_px - v[LEFT], w)); dp_zoom.cy = max(0, min(g_py - v[TOP], h));
    g_px = v[LEFT] + dp_zoom.cx; g_py = v[TOP] + dp_zoom.cy;
}
void dp_zoom_moved(int *v, double x, double y)          /* scroll.c: the view stands there now, with the fraction */
{
    const double w = max(v[W] - dp_zoom.w / dp_zoom.z, 0), h = max(v[H] - dp_zoom.h / dp_zoom.z, 0);
    dp_zoom.cx = max(0, min(x - v[LEFT], w)); dp_zoom.cy = max(0, min(y - v[TOP], h));
    g_px = v[LEFT] + dp_zoom.cx; g_py = v[TOP] + dp_zoom.cy;
}

/* ---- from turn to turn ---- */
static void glide(void)                                 /* the point of the map below g_mx, g_my stays there */
{
    g_from = dp_zoom.z; g_ms = 0;
    g_ax = g_px + g_mx / dp_zoom.z; g_ay = g_py + g_my / dp_zoom.z;
}
/* On the way back from the options the game puts the view on the cell in its middle, which it noted while the view was zoomed: up to a cell beside it, and each visit went on from there */
static struct { int town; double x, y; } g_left = { .town = -1 };      /* where the town was left, as a place at zoom 1 */
static void enter(int *v)
{
    dp_zoom.x = v[X]; dp_zoom.y = v[Y]; dp_zoom.w = v[W]; dp_zoom.h = v[H];
    dp_zoom.z = 1; dp_zoom.cx = dp_zoom.cy = 0; dp_zoom.test = g_test && g_want == 1;
    g_px = v[LEFT]; g_py = v[TOP];
    if (v[TOWN] == g_left.town && fabs(g_px - g_left.x) <= v[CELL_W] + 1 && fabs(g_py - g_left.y) <= 2 * (v[CELL_H] + 1) + 1) g_px = g_left.x, g_py = g_left.y;
    g_left.town = -1;
    dp_zoom.on = 1;
    anew(v);
}
static void leave(int *v, int gone)                     /* gone: the picture jumps, so the middle of the map has to stay */
{
    if (!dp_zoom.on) return;
    dp_zoom.on = dp_zoom.test = 0;
    if (v && v[MAP_W] > 0 && v[X] == dp_zoom.x && v[Y] == dp_zoom.y) {
        const double z = dp_zoom.z;
        if (gone) g_px += (dp_zoom.w / z - dp_zoom.w) / 2, g_py += (dp_zoom.h / z - dp_zoom.h) / 2, g_left.town = v[TOWN], g_left.x = g_px, g_left.y = g_py;
        size(v, dp_zoom.w, dp_zoom.h);
        dp_scroll_place(v, floor(g_px + 0.5), floor(g_py + 0.5));
        anew(v);
    }
    dp_zoom.z = 1; dp_zoom.cx = dp_zoom.cy = 0; g_ms = -1;
    dp_mirror_back();
}
static int g_seen;                                      /* the last turn has shown the town zoomed: no glide on the way back from a window or the sea map */
static void turn(void)
{
    int *v = town();
    static DWORD asked; static unsigned before;         /* troubles of the card until now */
    const int can = g_enabled && may(v) && om_town_smooth;
    g_bottom = CLIENT_H;
    dp_zoom.need = can && (g_want != 1 || g_test);
    if (can && g_hooked > 0) field(v, max(CLIENT_W, v[X] + v[W]), max(CLIENT_H, v[Y] + v[H]));
    if (dp_zoom.on && (!can || !(g_blind || dp_mirror_alive()))) {
        static DWORD at[3]; static int n;       /* it comes back by itself once the card is trusted again; but not after three failures within two minutes */
        if (can && dp_mirror_troubles() != before) {
            const DWORD now = GetTickCount();
            om_log("zoom: the graphics card's picture is gone: at 1 until it is back");
            if (n >= 3 - 1 && now - at[(n + 1) % 3] < 120000) dp_zoom_gives_up("the graphics card has failed three times"), g_want = 1, n = 0; else at[n++ % 3] = now;
        }
        leave(v, 1);
        g_seen = can;
        return;
    }
    before = dp_mirror_troubles();
    if (!dp_zoom.on) {
        if (!dp_zoom.need) { asked = 0; g_seen = can; if (can) g_left.town = -1; return; }
        if (!asked) asked = GetTickCount() | 1;
        if (!g_blind && !dp_mirror_trusted()) {
            if ((int)(GetTickCount() - asked) > (dp_mirror_off ? 0 : 5000)) dp_zoom_gives_up("the graphics card does not take part"), g_want = 1, asked = 0;
            return;
        }
        asked = 0;
        const int jump = !g_seen;
        enter(v);
        if (g_want < least(v)) g_want = least(v);
        if (jump) {                                     /* the same middle as it had at zoom 1 */
            dp_zoom.z = g_want; g_ms = -1;
            g_px += (dp_zoom.w - dp_zoom.w / g_want) / 2; g_py += (dp_zoom.h - dp_zoom.h / g_want) / 2;
            fit(v, g_want); look(v);
        } else glide();
        g_seen = 1;
    }
    if (g_ms >= 0) {
        g_ms += min(om_turn_ms(), 50);
        const double u = min(g_ms / GLIDE, 1), s = 1 - (1 - u) * (1 - u) * (1 - u);
        dp_zoom.z = u < 1 ? g_from * pow(g_want / g_from, s) : g_want;
        g_px = g_ax - g_mx / dp_zoom.z; g_py = g_ay - g_my / dp_zoom.z;
        const int there = u >= 1;
        if (there) g_ms = -1;
        if (there && g_want == 1 && !g_test) { leave(v, 0); dp_mouse_again(); return; }
        if (g_want < dp_zoom.z || there) fit(v, g_want);            /* at once as large as it will be, smaller only at the end */
        look(v);
        if (there) dp_mouse_again();                    /* its tooltip belongs to what was there before */
    }
    g_bottom = v[Y] + v[H];
    dp_mirror_redraw();
}
int dp_zoom_gliding(void) { return dp_zoom.on && g_ms >= 0; }
int dp_zoom_hide(void)                                  /* the town has just come into view and is not zoomed yet: this one picture is not shown */
{
    static int n;
    if (!dp_zoom.need && !(g_enabled && g_want != 1 && !g_seen && may(town()) && dp_mirror_trusted())) return n = 0;
    return dp_zoom.on || g_seen || n++ >= 8 ? 0 : 1;
}

/* ---- the player ---- */
static int over(POINT p, const int *v)                  /* the mouse is above the town, and nothing else wants it */
{
    const int w = dp_zoom.on ? dp_zoom.w : v[W], h = dp_zoom.on ? dp_zoom.h : v[H];
    return !AT(int, 0x6cc3bc) && p.x >= v[X] && p.y >= v[Y] && p.x < v[X] + w && p.y < v[Y] + h;       /* 6cc3bc: open parchment windows */
}
void dp_zoom_tell(double want)                          /* .. and how to get back */
{
    char t[60];
    wsprintfA(t, want == 1 ? "Zoom 100%%" : "Zoom %d%%   (Home: 100%%)", (int)(want * 100 + 0.5));
    om_notice(t);
}
void dp_zoom_gives_up(const char *why)                  /* else the player would turn the wheel and nothing would happen */
{
    char t[100];
    wsprintfA(t, "No zoom: %s", why);
    om_log("%s", t); om_notice(t);
}
static void step(int way, POINT p)
{
    static const double steps[] = { 0.5, 0.65, 0.8, 1, 1.25, 1.5, 2, 2.5, 3 };
    int *v = town(); const double lo = least(v); double to = g_want;
    if (way > 0) { for (int i = 0; i < 9; i++) if (steps[i] > g_want * 1.01) { to = steps[i]; break; } }
    else if (way < 0) { to = lo; for (int i = 8; i >= 0; i--) if (steps[i] < g_want * 0.99) { to = max(steps[i], lo); break; } }
    else to = 1;
    const int same = to == g_want;
    g_want = to;
    dp_zoom_tell(g_want);
    if (same) return;
    g_mx = p.x - v[X]; g_my = p.y - v[Y];
    g_seen = 1;
    if (dp_zoom.on) glide();
}
int dp_zoom_wheel(POINT p, int delta)                   /* 1 = it was for the zoom */
{
    static int sum;
    int *v = town();
    if (dp_sea_wheel(p, delta)) return 1;
    if (!g_enabled || !om_town_smooth || !dp.renderer || !may(v) || !over(p, v)) return sum = 0;
    if (GetKeyState(VK_MBUTTON) < 0) return 1;          /* the map is being dragged */
    if (sum * delta < 0) sum = 0;
    sum += delta;
    for (; sum >= 120; sum -= 120) step(1, p);
    for (; sum <= -120; sum += 120) step(-1, p);
    return 1;
}
int dp_zoom_click(POINT p)                              /* the middle button, pressed and released without moving: back to 1 */
{
    const int *v = town();
    if (dp_sea_click(p)) return 1;
    if (!g_enabled || !om_town_smooth || !may(v) || !over(p, v) || g_want == 1) return 0;
    step(0, p);
    return 1;
}
int dp_zoom_key(int key)                                /* Home, Ctrl+0: back to 1 */
{
    int *v = town();
    const int home = key == VK_HOME && !AT(uint8_t, 0x6dd5de), zero = (key == '0' || key == VK_NUMPAD0) && GetKeyState(VK_CONTROL) < 0;        /* 6dd5de: a field for text has the keyboard */
    if (!(home || zero)) return 0;
    if (dp_sea_key()) return 1;
    if (!g_enabled || !om_town_smooth || !may(v)) return 0;
    step(0, (POINT){ v[X] + (dp_zoom.on ? dp_zoom.w : v[W]) / 2, v[Y] + (dp_zoom.on ? dp_zoom.h : v[H]) / 2 });
    return 1;
}

/* ---- the mouse in the view's pixels ---- */
void dp_zoom_point(int *x, int *y)
{
    if (!dp_zoom.on) return;
    const int dx = *x - dp_zoom.x, dy = *y - dp_zoom.y; const int *v = town();
    if (dx >= 0) *x = dx < dp_zoom.w ? v[X] + min((int)floor(dp_zoom.cx + (dx + 0.5) / dp_zoom.z), v[W] - 1) : v[X] + v[W] + dx - dp_zoom.w;
    if (dy > 0) *y = v[Y] + max(1, min((int)floor(dp_zoom.cy + (dy + 0.5) / dp_zoom.z), v[H] - 1));
}
static void (THIS *real_mouse)(int *, int *, int);
static void THIS my_mouse(int *v, int *at, int what)
{
    int p[2] = { at[0], at[1] };
    if (v == town()) dp_zoom_point(&p[0], &p[1]);
    real_mouse(v, p, what);
}

/* ---- the size, for who asks from outside of the town's own code (0x540000 .. 0x5a0000): what the view has on the screen ---- */
#define OUTSIDE(v) (dp_zoom.on && (v) == town() && (uint32_t)(uintptr_t)__builtin_return_address(0) - 0x540000 >= 0x60000)
static int *THIS my_get_size(int *v, int *to) { const int o = OUTSIDE(v); to[0] = o ? dp_zoom.w : v[W]; to[1] = o ? dp_zoom.h : v[H]; to[2] = v[13]; return to; }
static int THIS my_get_w(int *v) { return OUTSIDE(v) ? dp_zoom.w : v[W]; }
static int THIS my_get_h(int *v) { return OUTSIDE(v) ? dp_zoom.h : v[H]; }
static char (THIS *real_set_size)(int *, int, int, int);
static char THIS my_set_size(int *v, int w, int h, int d)       /* the game: another screen, a battle */
{
    if (dp_zoom.on && v == town()) leave(v, 1);
    return real_set_size(v, w, h, d);
}

/* ---- drawing ---- */
static char (THIS *real_draw)(int *, int, int, int, int);
static char THIS my_draw(int *v, int a, int b, int c, int d)
{
    if (!dp_zoom.on || v != town()) { dp_zoom.drawing = v == town(); const char r = real_draw(v, a, b, c, d); dp_zoom.drawing = 0; return r; }
    dp_mirror_world(1);                                 /* from here on: clip to the view's own size, into its own target */
    const char r = real_draw(v, a, b, c, d);
    dp_mirror_world(0);
    return r;
}
/* What is written on the town keeps its size: icons and names of ships, and the tooltips (known by their rectangles) */
static int (THIS *real_overlays)(void *); static int (THIS *real_name)(void *);
static int g_labels;
static int THIS my_overlays(void *s) { dp_zoom.label = 5 + (++g_labels & 0xffff); const int r = real_overlays(s); dp_zoom.label = 0; return r; }
static int THIS my_name(void *s) { dp_zoom.label = 5 + (++g_labels & 0xffff); const int r = real_name(s); dp_zoom.label = 0; return r; }
int dp_zoom_tooltip(int x, int y, int w, int h)         /* which of the four this lies in, 1..4 */
{
    const int *v = town();
    for (int i = 0; i < 4; i++) {
        const int *t = v + 264 + 9 * i, l = t[-1] - v[LEFT], o = t[0] - v[TOP];
        if (*(const uint16_t *)(t + 6) && x >= l - 1 && y >= o - 1 && x + w <= l + t[1] + 1 && y + h <= o + t[2] + 1) return i + 1;
    }
    return 0;
}

static int (THIS *real_begin)(int *);                    /* the ground is drawn into its buffer, clipped by what is new there and by the rectangle, which is the view's at the moment */
static int THIS my_begin(int *b)
{
    const int r = real_begin(b);
    if (r && dp_zoom.world && !dp_zoom.test) ((void (__cdecl *)(int, int, int, int))(uintptr_t)0x4bb800)(0, 0, b[3], b[4]);       /* put back by the game: scroll_buffer_end_draw */
    return r;
}

static int (THIS *real_mark)(int *, int, int, int, int *);     /* the ripples' dirty rectangles: all is drawn anyway, and places beyond the screen are nothing for the clipper */
static int THIS my_mark(int *r, int region, int x, int y, int *clip) { return dp_zoom.on && town() && r == town() + WAVES ? 0 : real_mark(r, region, x, y, clip); }

static int hooks(void)
{
    static const struct { uint32_t va; uint8_t code[6]; } below[] = {           /* compare with the screen's height, and the view may be higher now: */
        { 0x587ada, { 0x8b, 0x15, 0xe4, 0xcc, 0x6d, 0x00 } },                      /* the mouse: mov edx, [client_h] */
        { 0x5986e1, { 0x3b, 0x05, 0xe4, 0xcc, 0x6d, 0x00 } }, { 0x58c240, { 0x3b, 0x05, 0xe4, 0xcc, 0x6d, 0x00 } }, { 0x58c2a3, { 0x3b, 0x0d, 0xe4, 0xcc, 0x6d, 0x00 } } };      /* what makes ripples: cmp eax / ecx, [client_h] */
    static const struct { uint32_t slot, was; void *fn; } slot[] = { { 0x40, 0x402470, my_get_size }, { 0x44, 0x4bdac0, my_get_w }, { 0x48, 0x4bdae0, my_get_h } };
    const uint32_t bottom = (uint32_t)(uintptr_t)&g_bottom;
    g_bottom = CLIENT_H;
    for (int i = 0; i < 4; i++) { uint8_t now[6]; memcpy(now, below[i].code, 6); memcpy(now + 2, &bottom, 4); if (!om_patch(below[i].va, below[i].code, now, 6)) return 0; }
    for (int i = 0; i < 3; i++) { const uint32_t fn = (uint32_t)(uintptr_t)slot[i].fn; if (!om_patch(0x677998 + slot[i].slot, &slot[i].was, &fn, 4)) return 0; }
    return om_hook(0x587aa0, (void *)my_mouse, (void **)&real_mouse) && om_hook(0x598700, (void *)my_set_size, (void **)&real_set_size) && om_hook(0x588880, (void *)my_draw, (void **)&real_draw) &&
           om_hook(0x56c370, (void *)my_overlays, (void **)&real_overlays) && om_hook(0x56c010, (void *)my_name, (void **)&real_name) && om_hook(0x5864a0, (void *)my_begin, (void **)&real_begin) && om_hook(0x59eb00, (void *)my_mark, (void **)&real_mark);
}
int dp_zoom_set(int on)                                 /* any time between two frames; 1 = done */
{
    if (on && dp.gdi) return 0;
    if (on && !g_hooked) {
        om_hooks_begin();
        g_hooked = hooks() ? 1 : -1;
        dp_sea_set(1);
        om_hooks_end();
        if (g_hooked < 0) om_log("zoom: the game is not the one it knows: off");
        else if (!g_blind) om_on_frame(turn);
    }
    if (!on) g_want = 1;                                /* turn() brings it back */
    g_enabled = dp_zoom.enabled = on && g_hooked > 0;
    if (!on || g_hooked) dp_sea_set(on);
    g_test = g_enabled && om_get_int("dev", "zoom-test", 0);
    return 1;
}
/* A recorded game at another zoom (docs/findings/town-scrolling.md "Zoom and the random numbers"): only the CPU's side of it, so at full speed and on any machine */
static void blind(void)
{
    static int done;
    if (done++) return;
    const HMODULE m = GetModuleHandleA("ddraw_Dll.dll");
    dp_mirror_sgl(m ? m : (HMODULE)0x5000000);
    dp_mirror_hook();
}
static int (__cdecl *real_end)(void);                   /* rhost turns the game's loop itself, so om_on_frame hears of a few turns only */
static double g_later; static int g_after;              /* [dev] host-zoom-from = TURN: until then at 1, for a game whose clicks have to meet something in the town first */
static int __cdecl my_end(void)
{
    static int n; const int r = real_end();
    blind();
    if (++n == g_after) g_want = g_later;
    turn();
    dp_sea_turn(g_want);
    return r;
}
void om_zoom_host(int percent)
{
    if (!percent || !dp_scroll_set("smooth")) return;
    dp.renderer = MIRROR; g_blind = 1;
    dp_zoom_set(1);
    om_hook(0x4b8ff0, (void *)my_end, (void **)&real_end);
    g_later = percent / 100.0; g_after = max(om_get_int("dev", "host-zoom-from", 0), 1);
}
static int town_zoom(double *z, int set);
__declspec(dllexport) int OpenMareZoom(int percent)      /* for tests, from the dev server: the middle stays; 0 only asks */
{
    double z = percent / 100.0;
    return dp_sea_zoom(&z, percent != 0) || town_zoom(&z, percent != 0) ? (int)(z * 100 + 0.5) : 0;
}
static int town_zoom(double *z, int set)
{
    int *v = town();
    if (!g_enabled || !may(v)) return 0;
    if (set) {
        g_want = max(least(v), min(*z, 3)); g_seen = 1;
        g_mx = (dp_zoom.on ? dp_zoom.w : v[W]) / 2; g_my = (dp_zoom.on ? dp_zoom.h : v[H]) / 2;
        if (dp_zoom.on) glide();
    }
    *z = dp_zoom.z;
    return 1;
}
