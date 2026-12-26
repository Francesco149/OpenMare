/* places.c: what a player can click in the town, in a sea battle and on the sea map, as points of the screen, for a pointer that jumps from thing to thing (host/lua/places.lua gives them
 * names).  How the game decides what is below the mouse: docs/findings/map-targets.md.
 *
 * Every point that is given has been asked for in this very call: it goes through the loader's own conversion of the mouse (zoom, rest of the scrolling) and then to the game's own tests, so it
 * is right at every zoom and while the view glides.  Reading only: nothing here draws a random number or changes the world. */
#include "display.h"
#include <math.h>

#define THIS __attribute__((thiscall))
#define FN(va, type) ((type)(uintptr_t)(va))
enum { X = 5, Y = 6, W = 11, H = 12, HALF_W = 308, HALF_H = 309, CELL_W = 324, CELL_H = 325, TILES = 38, CREATURES = 255, GROUND = 12482, OBJECTS, WHO, MAP_W, MAP_H, TOWN = 12489, ROW = 12688, COL, LEFT = 12692, TOP };    /* town_view_t in ints */
enum { SHIP = 384, SHIP_CREATURE = 13, BELOW = 40, MOST = 256 };     /* BELOW: so many rows of cells below the view may hold something that is high enough to be seen in it */
#define PLAYER AT(uint32_t, 0x6dfc14)
#define SHIPS AT(uint8_t *, 0x6dd7a4)
#define SHIP_COUNT AT(uint16_t, 0x6dd894)
#define CONVOY_COUNT AT(uint16_t, 0x6dd896)
#define TOWNS AT(uint32_t, 0x6de4b0)

typedef struct { int left, top, right, bottom; } box;    /* in pixels of the map */
typedef struct { int what, id, own; uint32_t key; box b; } thing;
static thing g_thing[MOST]; static int g_things;
/* where on a thing the point was, and how far around it in pixels of the map, last time, from the corner of the map (a ship: from its own corner): asked first.  area: how much of it was in view then; with more of it there is a better point */
static struct memo { uint32_t key; int x, y; double r; int area; DWORD failed; } g_memo[1024];
static int g_town = -1;

static int virt(void *o, int slot) { return ((int (THIS *)(void *))(uintptr_t)(*(uint32_t **)o)[slot / 4])(o); }
static void *top_screen(void) { const uint32_t node = AT(uint32_t, 0x6da5f0 + 0xc); return AT(int, 0x6da5f0 + 0x10) > 0 && node ? AT(void *, node + 8) : NULL; }
static int on_top(void *view, int x, int y)             /* the mouse there would be the view's: no window, no button above it */
{
    int *screen = top_screen(), at[2] = { x, y };
    if (!screen) return 0;
    const int i = FN(0x4b7240, int (THIS *)(int *, int *))(screen, at);
    return i >= 0 && AT(void *, screen[37] + 16 * i) == view;
}

/* ---- the town ---- */
typedef struct { double z, cx, cy; int x, y, w, h; } window_;     /* what is seen of the view, and where on the screen */
static window_ seen(const int *v)
{
    if (dp_zoom.on) return (window_){ dp_zoom.z, dp_zoom.cx, dp_zoom.cy, dp_zoom.x, dp_zoom.y, dp_zoom.w, dp_zoom.h };
    return (window_){ 1, 0, 0, v[X], v[Y], v[W], v[H] };
}
static void origin(int *v, int *c, int *r) { FN(0x590960, void (THIS *)(int *, int *, int *, int))(v, c, r, 1); }
static int g_kind;                                      /* 1 a building, 2 a creature */
static uint32_t at_point(int *v, int sx, int sy)        /* what the game finds below this pixel of the screen, as in town_view_on_mouse */
{
    POINT p = { sx, sy }; int cell[2], whose[2]; uint16_t id = 0;
    dp_zoom_point((int *)&p.x, (int *)&p.y);
    g_kind = 0;
    if (p.x < 0 || p.x >= v[W] || p.y <= v[Y] || p.y >= v[Y] + v[H]) return 0;
    const int layer = FN(0x58d500, int (THIS *)(int *, POINT, int *))(v, p, cell);
    if ((uint32_t)cell[0] >= (uint32_t)v[MAP_W] || (uint32_t)cell[1] >= (uint32_t)v[MAP_H]) return 0;
    if ((uint8_t)FN(0x58d250, char (THIS *)(int *, POINT, int *, uint16_t *))(v, p, whose, &id) && (uint32_t)whose[1] >= (uint32_t)cell[1]) { g_kind = 2; return 0x80000000u | id; }
    if (layer != 1) return 0;
    origin(v, &cell[0], &cell[1]);
    g_kind = 1;
    return cell[0] + cell[1] * v[MAP_W] + 1;
}
static void to_screen(const int *v, const window_ *s, double mx, double my, int *x, int *y)     /* a point of the map */
{
    *x = s->x + (int)floor((mx + 0.5 - v[LEFT] - s->cx) * s->z); *y = s->y + (int)floor((my + 0.5 - v[TOP] - s->cy) * s->z);
}
static int inside(const window_ *s, int x, int y) { return x > s->x + 1 && y > s->y + 1 && x < s->x + s->w - 2 && y < s->y + s->h - 2; }
static int reach(int *v, const window_ *s, uint32_t key, int x, int y)      /* how far around it is still the same thing: 0 = not even there */
{
    static const int8_t way[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } }; int r = 2;
    if (!inside(s, x, y) || at_point(v, x, y) != key) return 0;
    for (int d = 5; d <= 20; d += 5) {
        for (int i = 0; i < 4; i++) if (at_point(v, x + way[i][0] * d, y + way[i][1] * d) != key) return r;
        r = d;
    }
    return r;
}
static thing *note(int what, int id, int own, uint32_t key, int l, int t, int w, int h)
{
    int i;
    for (i = g_things - 1; i >= 0 && g_thing[i].key != key; i--) {}
    if (i < 0) {
        if (g_things == MOST) return NULL;
        g_thing[i = g_things++] = (thing){ what, id, own, key, { l, t, l + w, t + h } };
    }
    box *b = &g_thing[i].b;
    b->left = min(b->left, l); b->top = min(b->top, t); b->right = max(b->right, l + w); b->bottom = max(b->bottom, t + h);
    return &g_thing[i];
}
static int clickable(int type)                          /* town_view_command@594dd0 */
{
    return (type >= 0 && type <= 11) || type == 21 || type == 22 || type == 27 || type == 42 || type == 44 || type == 45 || type == 47 || type == 51 || type == 55 ||
           (type >= 80 && type <= 105 && type != 95);
}
static int person(int type) { return (type >= 0 && type <= 6) || type == 24; }        /* town_view_creature_command@5956b0: those who say something */
static int type_of(void *tile, int id)                  /* most cells hold trees and walls: known without a call */
{
    static struct { void *tile; int type; } known[2048];
    if (id >= 2048) return virt(tile, 0x50);
    if (known[id].tile != tile) known[id].tile = tile, known[id].type = virt(tile, 0x50);
    return known[id].type;
}
static void look(int *v, const window_ *s, int battle, int people)   /* everything in view, with the rectangle its picture has on the map */
{
    const int cw = v[CELL_W], ch = v[CELL_H] + 1, w = v[MAP_W], fx = v[LEFT] + (int)s->cx, fy = v[TOP] + (int)s->cy;
    const int c0 = max(fx / cw - 4, 0), c1 = min((int)(fx + s->w / s->z) / cw + 4, w - 1), r0 = max(2 * (fy / ch) - 2, 0), r1 = min(2 * ((int)(fy + s->h / s->z) / ch) + 4 + BELOW, v[MAP_H] - 1);
    void **tiles = AT(void **, (uintptr_t)&v[TILES]), **creatures = AT(void **, (uintptr_t)&v[CREATURES]);
    g_things = 0;
    for (int r = r0; r <= r1; r++) for (int c = c0; c <= c1; c++) {
        const uint8_t *o = (uint8_t *)(uintptr_t)v[OBJECTS] + 4 * (c + r * w), *q = (uint8_t *)(uintptr_t)v[WHO] + 4 * (c + r * w);
        const uint16_t tile = *(const uint16_t *)o, first = *(const uint16_t *)q;
        if (tile && o[2] != 0xff && !battle && tiles[tile]) {
            void *t = tiles[tile]; const int type = type_of(t, tile);
            if (clickable(type) && virt(t, 0x64) <= 1) {
                int oc = c, or = r;
                const uint16_t *f = (const uint16_t *)(uintptr_t)virt(t, 0x54) + 4 * o[2];
                const int x = cw * c + (r & 1 ? cw - v[HALF_W] : 0), y = ch * (r >> 1) + (r & 1 ? ch + v[CELL_H] - v[HALF_H] : v[CELL_H]);
                origin(v, &oc, &or);
                note(type, 0, q[3] == PLAYER ? 1 : q[3] < AT(uint16_t, 0x6de4aa) ? 2 : 0, oc + or * w + 1, o[2] >= virt(t, 0x48) ? x + cw - f[2] : x, y - f[3], f[2], f[3]);
            }
        }
        if (first && creatures[first]) {
            uint8_t part = q[2]; void *a = creatures[first];
            for (int n = 0; a && n < 32; n++, a = FN(0x559970, void *(THIS *)(void *, uint8_t *))(a, &part)) {
                const int type = virt(a, 0x20) & 0xff; int at[2], id = -1, own = 0;
                if (!(virt(a, 0x3c) & 0xff) || (type != SHIP_CREATURE && (!people || !person(type)))) continue;
                if (type == SHIP_CREATURE) {
                    id = *(uint16_t *)((uint8_t *)a + 52);
                    if (id >= SHIP_COUNT || !SHIPS) continue;
                    const uint8_t *ship = SHIPS + SHIP * id; const int status = *(const uint16_t *)(ship + 308);
                    if (!battle && status >= 12 && status <= 19 && (status <= 14 || status == 19)) continue;        /* auction, being built: no answer to a click */
                    own = ship[0] == PLAYER;
                }
                const int16_t *f = FN((*(uint32_t **)a)[0x28 / 4], int16_t *(THIS *)(void *, uint8_t *))(a, &part);
                FN((*(uint32_t **)a)[0x2c / 4], void (THIS *)(void *, int *))(a, at);
                if (f) note(1000 + type, id, own, 0x80000000u | *(uint16_t *)((uint8_t *)a + 22), at[0] + f[4], at[1] + f[5], (uint16_t)f[2], (uint16_t)f[3]);
            }
        }
    }
}
static LARGE_INTEGER g_until;                           /* a town seen for the first time: after a third of a millisecond the first point that hits will do, the next call looks for better ones */
static int late(void) { LARGE_INTEGER t; QueryPerformanceCounter(&t); return t.QuadPart > g_until.QuadPart; }
static int find(int *v, const window_ *s, const thing *t, struct memo *m, om_place *to)       /* a point of it that a click surely hits, the best of some */
{
    static const struct { uint8_t x, y; } grid[] = { { 50, 40 }, { 50, 55 }, { 35, 45 }, { 65, 45 }, { 50, 25 }, { 50, 70 }, { 30, 65 }, { 70, 65 }, { 20, 50 }, { 80, 50 }, { 35, 25 }, { 65, 25 }, { 50, 85 }, { 50, 10 }, { 30, 82 }, { 70, 82 },
        { 12, 65 }, { 88, 65 }, { 20, 30 }, { 80, 30 } };
    const int rx = t->key >> 31 ? t->b.left : 0, ry = t->key >> 31 ? t->b.top : 0; int x, y, r;
    const box b = { max(t->b.left, v[LEFT] + (int)s->cx), max(t->b.top, v[TOP] + (int)s->cy), min(t->b.right, v[LEFT] + (int)(s->cx + s->w / s->z)), min(t->b.bottom, v[TOP] + (int)(s->cy + s->h / s->z)) };
    if (b.right <= b.left || b.bottom <= b.top) return 0;
    const int area = (b.right - b.left) * (b.bottom - b.top);
    if (m->key == t->key && m->r && area <= m->area + m->area / 8) {
        to_screen(v, s, m->x + rx, m->y + ry, &x, &y);
        if (inside(s, x, y) && at_point(v, x, y) == t->key && on_top(v, x, y)) { to->x = x; to->y = y; to->r = (int)(m->r * s->z); return 1; }
    }
    const DWORD now = GetTickCount();
    if (m->key == t->key && m->failed && now - m->failed < 300) return 0;     /* behind others: not asked again in every turn */
    *m = (struct memo){ .key = t->key, .failed = now | 1 };
    const int people = t->what >= 1000 && t->what != 1000 + SHIP_CREATURE;
    for (int i = 0; i < (people ? 3 : (int)(sizeof grid / sizeof *grid)); i++) {
        const int mx = b.left + (b.right - b.left) * grid[i].x / 100, my = b.top + (b.bottom - b.top) * grid[i].y / 100;
        to_screen(v, s, mx, my, &x, &y);
        if (!m->r && late()) {
            if (!inside(s, x, y) || at_point(v, x, y) != t->key || !on_top(v, x, y)) continue;
            m->key = 0; to->x = x; to->y = y; to->r = 2;
            return 1;
        }
        if ((r = reach(v, s, t->key, x, y)) <= m->r * s->z || !on_top(v, x, y)) continue;
        *m = (struct memo){ t->key, mx - rx, my - ry, (r + 0.01) / s->z, area, 0 };
        to->x = x; to->y = y; to->r = r;
        if (r >= 10) break;
    }
    return m->r > 0;
}
int om_town_places(om_place *to, int most, int battle, int people)
{
    int *v = AT(int *, 0x6e51ac), n = 0;
    const int fight = AT(uint8_t, 0x6e59cc) != 0xff;
    if (!v || !((const uint8_t *)v)[72] || v[MAP_W] <= 0 || v[CELL_W] <= 0 || !v[OBJECTS] || !v[GROUND] || !v[WHO] || !v[TILES] || !v[CREATURES] || fight != battle || top_screen() != AT(void *, 0x6cbb40)) return 0;
    if (!battle && (uint32_t)v[TOWN] >= TOWNS) return 0;
    if ((FN(0x462310, int (__cdecl *)(void))() & 0xff) || ((const uint8_t *)v)[50864]) return 0;        /* a parchment is open: the town does not listen.  Or a building hangs on the mouse */
    if (v[TOWN] != g_town) g_town = v[TOWN], memset(g_memo, 0, sizeof g_memo);
    const window_ s = seen(v);
    LARGE_INTEGER second;
    QueryPerformanceFrequency(&second); QueryPerformanceCounter(&g_until);
    g_until.QuadPart += second.QuadPart / 3000;
    look(v, &s, battle, people && !battle);
    for (int i = 0; i < g_things && n < most; i++) {
        const thing *t = &g_thing[i];
        om_place *p = &to[n];
        int twin = 0;
        if (t->what == 6 || t->what == 47)              /* the stalls of the market, the three parts of a gate: one is enough */
            for (int k = 0; k < n; k++) if (to[k].what == t->what) { int x, y; to_screen(v, &s, (t->b.left + t->b.right) / 2, (t->b.top + t->b.bottom) / 2, &x, &y); twin |= abs(x - to[k].x) < 260 * s.z && abs(y - to[k].y) < 200 * s.z; }
        if (twin) continue;
        *p = (om_place){ .what = t->what, .id = t->id, .own = t->own };
        n += find(v, &s, t, &g_memo[(t->key ^ t->key >> 21) % 1024], p);
    }
    return n;
}

/* ---- the sea map ---- */
typedef struct { uint32_t at, clut; int pitch, more[4]; } locked;
enum { SEEN = 10404 / 4, SEEN_COUNT = 10504 / 4, PLACE_X = 10724 / 2, BATTLES = 10716 / 4, BATTLE_X = 10420 / 4, BATTLE_Y = 10424 / 4, SITE = 13, LABEL = 6 };
typedef struct { int id, x, y, w, h, heading, type; } sail;
static int sail_at(const uint32_t *mask[4], const sail *s, int mx, int my)     /* ui_nav_map_click@44fb40: a texel that is not 0, of a sheet 256 wide with cells of 52 x 56 */
{
    const int x = mx - (s->x - s->w / 2), y = my - (s->y - s->h / 2);
    if (x <= 0 || y <= 0 || x >= s->w || y >= s->h || x >= 52 || y >= 56 || !mask[s->type]) return 0;
    return mask[s->type][(y + 56 * (s->heading / 4)) * 256 + x + 52 * (s->heading % 4)] != 0;
}
static const int32_t *site(int town) { return (const int32_t *)(uintptr_t)0x6ddb90 + SITE * AT(uint8_t, 0x6de4b8 + town); }
static sail g_sail[200]; static int g_sails;
static int only(const uint32_t *mask[4], int k, int sx, int sy)               /* a click there means this ship and nothing else */
{
    int x = sx, y = sy; const int *v = AT(int *, 0x6cbdd8);
    dp_sea_point(&x, &y);
    x += ((const int16_t *)v)[PLACE_X] ; y += ((const int16_t *)v)[PLACE_X + 1] - v[Y];
    if (!sail_at(mask, &g_sail[k], x, y)) return 0;
    for (int i = 0; i < g_sails; i++) if (i != k && sail_at(mask, &g_sail[i], x, y)) return 0;         /* two: the game asks which */
    for (uint32_t i = 0; i < min(TOWNS, 40u); i++) { const int32_t *t = site(i); if (x > t[0] && y > t[1] && x < t[0] + 22 && y < t[1] + 22) return 0; }
    return 1;
}
int om_sea_places(om_place *to, int most)
{
    int *v = AT(int *, 0x6cbdd8), n = 0, x, y;
    if (!v || !((const uint8_t *)v)[72] || v[W] <= 0 || (FN(0x462310, int (__cdecl *)(void))() & 0xff) || top_screen() != AT(void *, 0x6cbb40) || !SHIPS || PLAYER >= AT(uint16_t, 0x6de4aa)) return 0;
    const window_ s = dp_sea.on ? (window_){ .x = dp_sea.x, .y = dp_sea.y, .w = dp_sea.w, .h = dp_sea.h } : (window_){ .x = v[X], .y = v[Y], .w = v[W], .h = v[H] };
    const uint8_t *me = FN(0x5303c0, uint8_t *(THIS *)(void *, int))((void *)0x6de4a0, PLAYER);
#define PUT(mx, my, dx, dy, r_, what_, id_, own_) do { dp_sea_screen(mx, my, &x, &y); x += dx; y += dy; \
        if (n < most && inside(&s, x, y) && on_top(v, x, y)) to[n++] = (om_place){ x, y, r_, what_, id_, own_ }; } while (0)
    static uint8_t port[40];                            /* towns with ships of his in the harbour: the label beside the town chooses them */
    memset(port, 0, sizeof port);
    for (int i = *(const uint16_t *)(me + 14), k = 0; i < SHIP_COUNT && k < 5000; i = *(uint16_t *)(SHIPS + SHIP * i + 4), k++) { const uint8_t *q = SHIPS + SHIP * i; if (q[57] < 40 && *(const uint16_t *)(q + 308) < 4) port[q[57]] = 1; }
    for (uint32_t i = 0; i < min(TOWNS, 40u); i++) {
        const int32_t *t = site(i);
        PUT(t[0] + 13, t[1] + 13, -2, -2, 10, PLACE_TOWN, i, port[i]);
        if (port[i]) PUT(t[0] + 13, t[1] + 13, t[LABEL] - t[0] - 13 + 27, t[LABEL + 1] - t[1] - 13 + 12, 11, PLACE_PORT, i, 1);
    }
    if (me[225] < 40) { const int32_t *t = (const int32_t *)(uintptr_t)0x6ddb90 + SITE * me[225]; PUT(t[0] + 13, t[1] + 13, -2, -2, 10, PLACE_HIDEOUT, me[225], 0); }
    PUT(93, 1610, 0, 0, 15, PLACE_WEST, 0, 0);           /* the arrow to the Mediterranean: the right button sends a convoy there (ui_nav_map_right_click@455b50) */
    for (int i = 0; i < min(v[BATTLES], 8); i++) PUT(AT(int, v[BATTLE_X] + 4 * i), AT(int, v[BATTLE_Y] + 4 * i), 0, 0, 16, PLACE_BATTLE, i, 0);

    const uint32_t *mask[4] = { 0 }; static const int sheet[4] = { 180 / 4, 176 / 4, 172 / 4, 184 / 4 }; const int *cache[4];
    for (int i = 0; i < 4; i++) cache[i] = (const int *)(uintptr_t)v[sheet[i]];
    g_sails = 0;
    for (int i = 0; i < v[SEEN_COUNT] && g_sails < 200 && v[SEEN]; i++) {
        const int id = AT(int, v[SEEN] + 4 * i); int k;
        for (k = 0; k < g_sails && g_sail[k].id != id; k++) {}
        if (k < g_sails || (uint32_t)id >= SHIP_COUNT) continue;
        const uint8_t *q = SHIPS + SHIP * id; const int type = q[14], heading = q[1];
        if (type > 3 || !cache[type] || !cache[type][1] || heading >= cache[type][5]) continue;
        const int *f = (const int *)(uintptr_t)(cache[type][3] + 16 * heading);
        g_sail[g_sails++] = (sail){ id, *(const int16_t *)(q + 30), *(const int16_t *)(q + 34), f[2], f[3], heading, type };
    }
    for (int i = 0; i < g_sails; i++) if (!mask[g_sail[i].type]) { locked l = { 0 }; FN(0x4bbb00, int (__cdecl *)(int, locked *, int))(cache[g_sail[i].type][1], &l, 1); mask[g_sail[i].type] = (const uint32_t *)(uintptr_t)l.at; }
    for (int i = 0; i < g_sails; i++) {
        static const int8_t near_[][2] = { { 0, 0 }, { 0, 6 }, { 0, -6 }, { 6, 0 }, { -6, 0 }, { 6, 8 }, { -6, 8 }, { 0, -13 }, { 12, 0 }, { -12, 0 }, { 0, 14 }, { 12, 10 }, { -12, 10 },
            { 0, -20 }, { 8, -12 }, { -8, -12 }, { 16, 6 }, { -16, 6 }, { 18, 14 }, { -18, 14 }, { 8, 19 }, { -8, 19 }, { 12, -20 }, { -12, -20 } };
        const sail *a = &g_sail[i]; const uint8_t *q = SHIPS + SHIP * a->id; int best = 0, bx = 0, by = 0;
        for (int k = 0; k < (int)(sizeof near_ / sizeof *near_) && best < (k < 13 ? 8 : 1); k++) {
            int r = 0;
            dp_sea_screen(a->x + near_[k][0], a->y + near_[k][1], &x, &y);
            if (!inside(&s, x, y) || !only(mask, i, x, y) || !on_top(v, x, y)) continue;
            for (r = 2; r < 12 && only(mask, i, x + r + 2, y) && only(mask, i, x - r - 2, y) && only(mask, i, x, y + r + 2) && only(mask, i, x, y - r - 2); r += 2) {}
            if (r > best) best = r, bx = x, by = y;
        }
        const int convoy = *(const uint16_t *)(q + 8) < CONVOY_COUNT, own = q[0] == PLAYER;
        const int enemy = !own && (q[0] >= AT(uint16_t, 0x6de4aa) || q[348] || *(const uint16_t *)(q + 308) == 18);
        if (best && n < most) to[n++] = (om_place){ bx, by, best, enemy ? PLACE_ENEMY : convoy ? PLACE_CONVOY : PLACE_SHIP, a->id, own };
    }
    for (int i = 0; i < 4; i++) if (mask[i]) FN(0x4bbb10, int (__cdecl *)(int))(cache[i][1]);
    return n;
}
