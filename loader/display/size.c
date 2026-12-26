/* size.c: the game at the size of the player's screen.  The study behind it: docs/findings/screen-modes.md.
 *
 * The game knows three sizes for a running game, options 0..2 of its options screen, and 800x600 for its menus.  The third one, "1280 x 1024", becomes the player's:
 * as large as the monitor (or the client area of the window), or smaller by the factor `interface`, by which present.cpp enlarges it again.  Everything in the game
 * follows the size it is given but for the frame around the map: that comes in pictures for the three sizes.  Here it is put together anew for any size, out of
 * pieces of the same pictures: a layer of an anim2d_t is a place in the frame and a rectangle in a texture (texture_entry_t), and both lists can be longer.
 *
 * [display] size = original: nothing of this acts, the third size is 1280x1024 again. */
#include "display.h"
#include "../ui/ui.h"
#include <stdio.h>
#include <stdlib.h>
#include <math.h>

#define THIS __attribute__((thiscall))
#define CLIENT_W AT(int, 0x6dcce0)
#define TOWN AT(uint8_t *, 0x6e51ac)
#define SEA  AT(uint8_t *, 0x6cbdd8)
#define V(o, slot, ...) (*(void (THIS **)(void *, ##__VA_ARGS__))(*(uint8_t **)(o) + (slot)))
enum { PANEL = 284, BAR = 42, MIN_W = 800, MIN_H = 600, MAX_W = 2684, MAX_H = 1842 };      /* the largest: the sea map is 2400 x 1800 and starts again beyond */

static int g_w = 1280, g_h = 1024;                      /* what the third size is at the moment */
static int g_mw, g_mh;                                  /* the area to be filled, in real pixels */

/* ---- which size ---- */
/* With a map height of 11 k + 1 the town has black holes along its lower edge: tall things reaching in from below are not drawn.  One row more or less helps (one row
 * more in the view alone does not: the map scrolls in a buffer of the view's height, and the row that is never seen turns up in the middle) */
static int holes(int h) { return (h - BAR) % 11 == 1; }
/* mw x mh divided by k, so that the picture enlarged again misses the area by as little as possible; w even */
static double divide(int mw, int mh, double k, int *w, int *h)
{
    double best = 1e9;
    int w0 = (int)(mw / k + 0.5) & ~1, h0 = (int)(mh / k + 0.5);
    for (int x = w0 - 2; x <= w0 + 2; x += 2) for (int y = h0 - 1; y <= h0 + 1; y++) {
        double miss = mw * (double)y > mh * (double)x ? mw - (double)mh * x / y : mh - (double)mw * y / x;
        miss += (abs(x - w0) + abs(y - h0)) * 1e-3;
        if (x >= MIN_W && y >= MIN_H && x <= MAX_W && y <= MAX_H && !holes(y) && miss < best) best = miss, *w = x, *h = y;
    }
    return best;
}
static double k_max(int mw, int mh) { return min((double)mw / MIN_W, (double)mh / MIN_H); }
static double k_min(int mw, int mh) { return max((double)mw / MAX_W, (double)mh / MAX_H); }
static int small_panel(int mw, int mh)                  /* the Steam Deck's own screen, 7 inches: at 1 its small letters are 1 mm high.  Docked, it is a monitor like any other */
{
    char v[4];
    return mw <= 1280 && mh <= 800 && GetEnvironmentVariableA("SteamDeck", v, sizeof v) == 1 && *v == '1';
}
static double automatic(int mw, int mh)                 /* the smallest step at which the game is at most about 1200 high and fits into its limits */
{
    if (small_panel(mw, mh) && dp.filter != INTEGER) return k_max(mw, mh);
    static const double step[] = { 1, 1.25, 1.5, 1.75, 2, 2.5, 3, 4, 5, 6, 8 };
    for (unsigned i = 0; i < sizeof step / sizeof *step; i++) {
        if (dp.filter == INTEGER && step[i] != (int)step[i]) continue;
        if (mh / step[i] <= 1216 && step[i] >= k_min(mw, mh)) return step[i];
    }
    return 8;
}
static double scale(int mw, int mh)
{
    const char *v = om_get("display", "interface", "auto");
    double k = atof(v);
    if (k < 0.5 || k > 8) k = automatic(mw, mh);
    return max(k_min(mw, mh), min(k, k_max(mw, mh)));
}
static int original(void) { return !_stricmp(om_get("display", "size", "auto"), "original"); }
static int by_hand(int *w, int *h)
{
    if (sscanf(om_get("display", "size", "auto"), "%d%*[ xX]%d", w, h) != 2) return 0;
    *w = max(MIN_W, min(*w & ~1, MAX_W)); *h = max(MIN_H, min(*h, MAX_H)); *h -= holes(*h);
    return 1;
}
static void want(int *w, int *h)
{
    *w = 1280; *h = 1024;
    if (original() || by_hand(w, h) || g_mw < 1 || g_mh < 1) return;
    if (divide(g_mw, g_mh, scale(g_mw, g_mh), w, h) > 1e8) {     /* an area so long or so high that no size fills it */
        *w = max(MIN_W, min(g_mw, MAX_W)) & ~1; *h = max(MIN_H, min(g_mh, MAX_H)); *h -= holes(*h);
    }
}

/* ---- the frame ---- */
typedef struct { int tex, sx, sy, w, h, x, y; } piece;
static piece g_piece[64]; static int g_pieces;
static void put(int tex, int sx, int sy, int w, int h, int x, int y)
{
    if (w > 0 && h > 0 && g_pieces < 64) g_piece[g_pieces++] = (piece){ tex, sx, sy, w, h, x, y };
}
enum { TOP = 11, COLUMN = 3, LOW = 8, HIGH = 9, WOOD = 20004 };         /* textures.ini: HauptscreenA1280 (996x42), C800, E1024 (284x168), E1280 (284x424), sidemenu\HauptscreenE (260x247) */

static void bar(int len)
{
    static const int plank[] = { 200, 463, 737, 984 };  /* where the planks of the picture begin; at 984 comes the edge of the column over the panel */
    int end = len - 12;
    put(TOP, 0, 0, min(end, 984), 27, 0, 0);
    put(TOP, 0, 27, min(end, 984), 15, 0, 27);
    for (int x = 984, i = 0; x < end; i++) {            /* whole planks; the last one not too short */
        int n = plank[i % 3 + 1] - plank[i % 3], rest = end - x;
        if (n > rest) n = rest; else if (rest - n && rest - n < 80) n -= 80;
        put(TOP, plank[i % 3], 0, n, 27, x, 0);
        x += n;
    }
    for (int x = 984; x < end; x += 742) put(TOP, 242, 27, min(742, end - x), 15, x, 27);        /* 19 of the small beam heads, which are 39.05 pixels apart */
    put(TOP, 984, 0, 12, BAR, end, 0);
}
static void moulding(int y) { put(HIGH, 0, 0, PANEL, 24, 0, y); }
/* The panel of nested frames as in the empty detail area above, at any height up to its own: its upper and its lower part meet in the middle */
static void wood(int y, int h) { put(WOOD, 0, 0, 260, h / 2, 24, y); put(WOOD, 0, 247 - (h - h / 2), 260, h - h / 2, 24, y + h / 2); }
static void panel(int y, int h)
{
    wood(y, h);
    put(HIGH, 0, 24, 24, h / 2, 0, y);
    put(COLUMN, 0, 558 - (h - h / 2), 24, h - h / 2, 0, y + h / 2);
}
static void fill(int y, int h)                          /* what the pictures leave open */
{
    int n = h < 40 ? 0 : (h + 270) / 271;
    if (h > 0 && !n) panel(y, h);
    for (int i = 0; i < n; i++) { int a = y + h * i / n, b = y + h * (i + 1) / n; moulding(a); panel(a + 24, b - a - 24); }
}
static void relief(int h)                               /* below the panel, h = 0.. */
{
    if (h >= 424) {                                     /* the great ship below, over it the fleet if there is room, and wood */
        int e = h - 424;
        put(HIGH, 0, 0, PANEL, 424, 0, e);
        if (e == 168 || e >= 208) e -= 168, put(LOW, 0, 0, PANEL, 168, 0, e);
        fill(0, e);
    } else if (h >= 168) { put(LOW, 0, 0, PANEL, 168, 0, h - 168); fill(0, h - 168); }
    else if (h >= 70) {
        moulding(0);
        wood(24, h - 24 - 29);
        put(LOW, 0, 24, 24, h - 24 - 29, 0, 24);
        put(LOW, 0, 139, PANEL, 29, 0, h - 29);
    } else if (h > 0) panel(0, h);
    else put(HIGH, 0, 0, PANEL, 1, 0, 0);
}

static void *game_new(int n) { return ((void *(__cdecl *)(uint32_t))(uintptr_t)0x64f7b9)(n); }
static void game_delete(void *p) { ((void (__cdecl *)(void *))(uintptr_t)0x64f7e2)(p); }
static int picture(const piece *p)                      /* the number of the piece's rectangle in its texture's list; the game deletes the list with the texture */
{
    void *cache = (void *)(uintptr_t)0x6da820;
    uint8_t *(THIS *find)(void *, int) = (void *)(uintptr_t)0x4b3dd0, *e = find(cache, p->tex);
    if (!e) {                                           /* the wood: the panel above has a copy of its own */
        void *ini;                                      /* a CString by value: the callee frees it */
        ((void *(THIS *)(void **, const char *))(uintptr_t)0x64f2c1)(&ini, "./scripts/textures.ini");
        ((char (THIS *)(void *, void *, int))(uintptr_t)0x4b3c30)(cache, ini, p->tex);
        if (!(e = find(cache, p->tex))) return -1;
    }
    int n = *(int *)(e + 0x14), (*r)[4] = *(int (**)[4])(e + 0xc);
    for (int i = 0; i < n; i++) if (r[i][0] == p->sx && r[i][1] == p->sy && r[i][2] == p->w && r[i][3] == p->h) return i;
    ((int (THIS *)(void *, int))(uintptr_t)0x4b3710)(e, n + 1);
    r = *(int (**)[4])(e + 0xc);
    r[n][0] = p->sx; r[n][1] = p->sy; r[n][2] = p->w; r[n][3] = p->h;
    return n;
}
static void layers(uint8_t *anim)                       /* the pieces become the layers of the picture's only frame */
{
    int n = 0, *tex, *pic, (*at)[4], ***list = (int ***)(anim + 0x98), *count = *(int **)(anim + 0xa4);
    if (!count || *(int *)(anim + 0x94) != 1) return;
    tex = game_new(g_pieces * 4); pic = game_new(g_pieces * 4); at = game_new(g_pieces * 16);
    for (int i = 0; i < g_pieces; i++) {
        const piece *p = g_piece + i;
        if ((pic[n] = picture(p)) < 0) { om_log("size: texture %d is not there", p->tex); continue; }
        tex[n] = p->tex;
        memcpy(at[n++], (int[4]){ p->x, p->y, p->w, p->h }, 16);
    }
    game_delete(list[0][0]); game_delete(list[1][0]); game_delete(list[2][0]);
    list[0][0] = tex; list[1][0] = pic; list[2][0] = (int *)at;
    *count = n;
}

/* ---- entering the game screen: after every change of the size, before the first picture ---- */
static int cells(const uint8_t *town, int down)         /* how many of them the view shows, as town_view_get_visible_cols / _rows count */
{
    return down ? (int)ceil(2.0 * (AT(int, town + 0x30) + AT(int, town + 0x4d4)) / (AT(int, town + 0x514) + 1)) : (int)ceil((double)(AT(int, town + 0x2c) + AT(int, town + 0x4d0)) / AT(int, town + 0x510));
}
static int (THIS *real_enter)(uint8_t *);
static int THIS my_enter(uint8_t *screen)
{
    uint8_t *town = TOWN, *sea = SEA;
    int player = CLIENT_W == g_w, map = town && AT(int, town + 0xc314) > 0 && AT(int, town + 0x510) > 0 && AT(int, town + 0x2c) > 0;
    int x = 0, y = 0, tw = 0, th = 0, sw = 0, sh = 0, sx = 0, sy = 0;
    /* the views keep their upper left corner: what the player had in the middle has to be there again */
    if (map) { tw = AT(int, town + 0x2c); th = AT(int, town + 0x30); x = AT(int, town + 0xc644) + cells(town, 0) / 2; y = AT(int, town + 0xc640) + cells(town, 1) / 2; }
    if (sea) { sw = AT(int, sea + 0x2c); sh = AT(int, sea + 0x30); sx = AT(int16_t, sea + 0x29e4) + sw / 2; sy = AT(int16_t, sea + 0x29e6) + sh / 2; }
    if (player) {
        g_pieces = 0;
        if (g_w == 1280) put(TOP, 0, 0, 996, BAR, 0, 0); else bar(g_w - PANEL);
        layers(screen + 0xa90);
        g_pieces = 0; relief(g_h - 600);
        layers(screen + 0xdf0);
        AT(int, screen + 0xdf0 + 0x20) = g_w - PANEL;   /* view_t.off_x: becomes its place when the original adds it to the screen */
    }
    int r = real_enter(screen);
    if (original()) return r;
    if (map && (tw != AT(int, town + 0x2c) || th != AT(int, town + 0x30))) {
        ((char (THIS *)(void *, int, int))(uintptr_t)0x593a70)(town, x, y);
        ((char (THIS *)(void *, char))(uintptr_t)0x593910)(town, 1);
    }
    if (sea && sw > 0 && (sw != AT(int, sea + 0x2c) || sh != AT(int, sea + 0x30))) ((int (THIS *)(void *, int, int))(uintptr_t)0x44f490)(sea, sx, sy);
    return r;
}

/* ---- the map that is shown while the time runs fast (ui_player_list_t) ----
 * It comes in the three sizes too, scripts\accelMap.ini.  The largest that fits lies in the middle of the screen; but only its picture goes there by itself: towns,
 * ships, date and what they mark for redrawing are reckoned from the corner of the screen. */
static POINT map_at(void) { uint8_t *m = AT(uint8_t *, 0x6cba64); return m ? (POINT){ AT(int, m + 0x14), AT(int, m + 0x18) } : (POINT){ 0, 0 }; }
static int __cdecl map_blit(int sx, int sy, int x, int y, int w, int h) { POINT o = map_at(); return ((int (__cdecl *)(int, int, int, int, int, int))(uintptr_t)0x4bb330)(sx, sy, x + o.x, y + o.y, w, h); }
static int THIS map_text(void *font, int dest, int x, int y, const char *t, int mode)
{
    POINT o = map_at();
    return ((int (THIS *)(void *, int, int, int, const char *, int))(uintptr_t)0x4c1780)(font, dest, x + o.x, y + o.y, t, mode);
}
static int THIS map_dirty(void *list, const RECT *r) { RECT q = *r; POINT o = map_at(); OffsetRect(&q, o.x, o.y); return ((int (THIS *)(void *, RECT *))(uintptr_t)0x4b9650)(list, &q); }
static void map_init(void)
{
    static const struct { uint32_t to; void *fn; uint32_t at[5]; } c[] = { { 0x4bb330, (void *)map_blit, { 0x40160e, 0x401685, 0x4016eb, 0x401824, 0x401a51 } },
        { 0x4c1780, (void *)map_text, { 0x401736, 0x401780, 0x40186f, 0x4018b9 } }, { 0x4b9650, (void *)map_dirty, { 0x401cd1, 0x402078, 0x4020d9, 0x40216a } } };
    for (int i = 0; i < 3; i++) for (int k = 0; k < 5 && c[i].at[k]; k++) {
        uint32_t next = c[i].at[k] + 5, old = c[i].to - next, now = (uint32_t)(uintptr_t)c[i].fn - next;
        if (!om_patch(next - 4, &old, &now, 4)) om_log("size: %08x is not the game's", c[i].at[k]);
    }
}

/* ---- the size itself ---- */
static void number(uint32_t va, int v)
{
    int old = AT(int, va);
    if (old != v) om_patch(va, &old, &v, 4);
}
static int (__cdecl *real_mode)(HWND, int *);
static int __cdecl my_mode(HWND h, int *m)              /* set_display_mode@0x4bccc0: every way from an option to a size leads here, and the callers read the size from the same record afterwards */
{
    if (m[2] == 1280 && m[3] == 1024) {
        int w = g_w, h = g_h; static int said;
        dp_area(&g_mw, &g_mh);
        want(&g_w, &g_h);
        m[2] = g_w; m[3] = g_h;
        /* "is it 1280?" in ui_game_screen_enter_game, ui_game_screen_layout and ui_player_list_draw; a player's size can be 800 or 1024 wide too */
        uint8_t map = g_w >= 1280 && g_h >= 1024 ? 2 : g_w >= 1024 && g_h >= 768 ? 1 : 0, was = AT(uint8_t, 0x429b78);
        number(0x429adc, g_w); number(0x429ffd, g_w); number(0x401472, map == 2 ? g_w : -1);
        if (map != was) om_patch(0x429b78, &was, &map, 1);                  /* the section of accelMap.ini; large marks for the towns belong to the large map */
        number(0x429ac6, g_w == 800 ? -1 : 800); number(0x429fe9, g_w == 800 ? -1 : 800);
        number(0x429ad1, g_w == 1024 ? -1 : 1024); number(0x429ff6, g_w == 1024 ? -1 : 1024);
        if (!said++ || w != g_w || h != g_h) om_log("size: %d x %d for %d x %d", g_w, g_h, g_mw, g_mh);
    } else {
        number(0x429ac6, 800); number(0x429fe9, 800); number(0x429ad1, 1024); number(0x429ff6, 1024);
    }
    return real_mode(h, m);
}

/* ---- what the screens say ---- */
static char g_name[3][40], g_custom[24], g_names[10][24];
om_choice dp_sizes[4] = { { "auto", g_name[0] }, { "original", "as in the original" } };
om_choice dp_interfaces[10] = { { "auto", g_name[1] } };
int dp_size_fixed(const om_row *r) { (void)r; const char *v = om_ui_value("display", "size"); return v && _stricmp(v, "auto"); }

static void words(void)                                 /* for the monitor of the moment: the game's own row "1280 x 1024" and ours */
{
    static const char *const k[] = { "1", "1.25", "1.5", "1.75", "2", "2.5", "3" };
    static char was[24]; char b[24]; int w, h, n = 1;
    if (original()) w = 1280, h = 1024; else if (!by_hand(&w, &h)) w = g_mw, h = g_mh;
    snprintf(b, sizeof b, "%d x %d", w, h);
    if (strlen(b) < 12) lstrcpynA((char *)(uintptr_t)0x69ad98, b, 12);
    snprintf(g_name[0], sizeof *g_name, "%d x %d (this %s)", g_mw, g_mh, dp.mode == WINDOW ? "window" : "monitor");
    if (by_hand(&w, &h)) {
        lstrcpynA(g_custom, om_get("display", "size", ""), sizeof g_custom);
        snprintf(g_name[2], sizeof *g_name, "%d x %d", w, h);
        dp_sizes[2] = (om_choice){ g_custom, g_name[2] };
    }
    snprintf(b, sizeof b, "%d %d %d", g_mw, g_mh, dp.filter);
    if (!strcmp(b, was)) return;
    strcpy(was, b);
    snprintf(g_name[1], sizeof *g_name, "automatic (%.3g x)", max(k_min(g_mw, g_mh), min(automatic(g_mw, g_mh), k_max(g_mw, g_mh))));
    for (unsigned i = 0; i < sizeof k / sizeof *k; i++) if (atof(k[i]) >= k_min(g_mw, g_mh) && atof(k[i]) <= k_max(g_mw, g_mh)) {
        snprintf(g_names[n], sizeof *g_names, "%s x", k[i]);
        dp_interfaces[n] = (om_choice){ k[i], g_names[n] }; n++;
    }
    dp_interfaces[n] = (om_choice){ 0 };
}
static void watch(void)
{
    static DWORD last;
    if (!dp.hwnd || (last && GetTickCount() - last < 250)) return;
    last = GetTickCount() | 1;
    dp_area(&g_mw, &g_mh);
    words();
}

/* A player who starts with the loader for the first time gets the third size, also when he has written one into settings.ini before; after that the row of the options
 * screen is his (Steam's copy comes with the second row chosen) */
static char (THIS *real_load)(int *, char *, int);
static char THIS my_load(int *o, char *ini, int section)
{
    char r = real_load(o, ini, section);
    if (om_get("display", "size_row", NULL) || original()) return r;
    om_set("display", "size_row", "taken");
    if (!om_get("display", "size", NULL)) om_set("display", "size", "auto");
    o[90] = ((int (THIS *)(void *, int))(uintptr_t)0x402980)((void *)(uintptr_t)o[115], 2);
    WritePrivateProfileStringA("OPTIONS", "AUFLOESUNG", "2", ".\\P2.CFG");
    return r;
}

void dp_size_init(void)
{
    static const int w = 1280, old[2] = { 800, 1024 };
    static const uint32_t third[] = { 0x429adc, 0x429ffd, 0x401472 }, two[] = { 0x429ac6, 0x429ad1, 0x429fe9, 0x429ff6 };
    for (int i = 0; i < 3; i++) if (AT(int, third[i]) != w) { om_log("size: %08x is not the game's", third[i]); return; }
    for (int i = 0; i < 4; i++) if (AT(int, two[i]) != old[i & 1]) { om_log("size: %08x is not the game's", two[i]); return; }
    if (!om_hook(0x4bccc0, (void *)my_mode, (void **)&real_mode) || !om_hook(0x429a40, (void *)my_enter, (void **)&real_enter)) return;
    map_init();
    om_hook(0x45ce70, (void *)my_load, (void **)&real_load);
    om_on_frame(watch);
}
