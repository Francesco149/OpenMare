/* window.c: a window of a mod: the game's own parchment, the one of its ship overview, with what lua/window.lua puts on it.
 *
 * It is a view of the game like its own windows: derived from their background (ui_dialog_bg_t), in the list of open windows and among the children of the active
 * screen.  So Esc, right click, closing with the others, who gets the mouse, tooltips, dirty rectangles and what lies above what are the game's work.  Buttons are
 * copies of its shared ones, the scroll bar is its own class.  There is one such window at a time.
 *
 * Drawing never runs Lua: window.lua hands over a list of texts, pictures and areas, which is drawn whenever the game asks for it.  A new list is compared with the
 * old one, and only the lines that differ are drawn again.  How the game does it: docs/findings/parchment-windows.md. */
#include "host.h"
#include <stdio.h>
#include <stdlib.h>

#define TC __attribute__((thiscall))
#define V(o, slot, R, ...) (((R (TC *)(void *, ##__VA_ARGS__))(*(void ***)(o))[(slot) / 4]))            /* a virtual method */
#define F(va, R, ...) ((R (TC *)(void *, ##__VA_ARGS__))(va))                                           /* a method */
#define C(va, R, ...) ((R (*)(__VA_ARGS__))(va))
typedef struct { int x, y, z; } v3;

enum { SLOTS = 74, X = 0x14, Y = 0x18, Z = 0x1c, W = 0x2c, H = 0x30, VISIBLE = 0x48, TIP_NEW = 0x90, TILES = 0xa0, BAR_SIZE = 0x3b0, BUTTON_SIZE = 0xe8, BUTTONS = 48 };
enum { INI_FILES = 0x6dd524, G_SCREENS = 0x6da5f0, G_TOWN_VIEW = 0x6e51ac, G_TILE = 0x6cbb00, G_LAST_WINDOW = 0x6cc3bc, G_BORDER = 0x6cbb08 };
enum { TEXT, FILL, PICTURE, CLIP, CLIP_END };

typedef struct { int op, x, y, a, b, c, d; uint32_t color; int s; } cmd;        /* s: where its text begins in the list's letters */
typedef struct { cmd *at; int n, cap; char *str; int len, room; } list;
typedef struct { int dx, dy, fired; const void *from; uint8_t *b; char text[64]; int shown; } button;

static void *g_vt[SLOTS];
static uint8_t g_win[0x200] __attribute__((aligned(8)));
static uint8_t *g_bar;
static button g_btn[BUTTONS];
static int g_open, g_mod, g_ref = LUA_NOREF, g_registered;
static list g_now, g_next;
static char g_tip[512];
static int g_click;                                     /* 1 a click has come, with the place below */
static v3 g_at;
static int g_wheel, g_wheel_mine;                      /* turned since the last frame, in 1/120 of a notch; what is under the pointer takes it */
static int g_bar_on, g_bar_x, g_bar_y0, g_bar_y1, g_bar_len, g_bar_step;

static void *screen(void) { return F(0x4b9730, void *)((void *)G_SCREENS); }
static void add_child(void *w) { void *s = screen(); if (s) F(0x4b4e30, int, void *)(s, w); }
static void remove_child(void *w) { void *s = screen(); if (s && w) F(0x4b4eb0, void, void *)(s, w); }
static void dirty(int x0, int y0, int x1, int y1)       /* in the window */
{
    int x = AT(int, g_win + X), y = AT(int, g_win + Y);
    RECT r = { x + x0, y + y0, x + x1, y + y1 };
    ((void (__stdcall *)(RECT *))0x4b9650)(&r);
}
static void dirty_all(void) { dirty(0, 0, AT(int, g_win + W), AT(int, g_win + H)); }

/* ---- the scroll bar and the buttons ---- */
static void bar_off(void) { if (g_bar && g_bar_on) F(0x461480, void)(g_bar); g_bar_on = 0; }
static void bar_place(int pos)
{
    bar_off();
    if (!g_bar || g_bar_len <= g_bar_y1 - g_bar_y0) return;
    int x = AT(int, g_win + X), y = AT(int, g_win + Y);
    RECT r = { x + 40, y + g_bar_y0, x + g_bar_x, y + g_bar_y1 };       /* it stands inside the right edge; the wheel works over the whole rectangle */
    F(0x460ef0, int, RECT *, int, int, void *)(g_bar, &r, g_bar_len, g_bar_step, NULL);
    F(0x461ca0, int, int)(g_bar, g_bar_len);
    F(0x461dd0, int, int)(g_bar, pos);
    g_bar_on = 1;
}
static int bar_pos(void) { return g_bar_on ? AT(int, g_bar + 876) : 0; }
static void button_place(button *b)
{
    v3 p = { AT(int, g_win + X) + b->dx, AT(int, g_win + Y) + b->dy, 0 };
    remove_child(b->b);
    V(b->b, 0x68, void, v3 *)(b->b, &p);
    add_child(b->b);
}

/* ---- the window's own methods ---- */
static int TC w_delete(uint8_t *w, int how) { (void)how; return (int)w; }
static int TC w_on_mouse(uint8_t *w, int *at, int kind)
{
    (void)w;
    if (kind == -2) g_click = 1, g_at.x = at[0], g_at.y = at[1];
    return 0;
}
static void TC w_close(uint8_t *w)
{
    if (!g_open) return;
    g_open = 0;
    F(0x41ccf0, void)(w);
    remove_child(w);
    for (int i = 0; i < BUTTONS; i++) if (g_btn[i].shown) remove_child(g_btn[i].b), g_btn[i].shown = 0;
    bar_off();
    w[VISIBLE] = 0;
    *g_tip = 0;
}
static int TC w_can_close(uint8_t *w) { (void)w; return 1; }
static int TC w_nothing(uint8_t *w) { (void)w; return 0; }
static int TC w_nothing_1(uint8_t *w, int a) { (void)w; (void)a; return 0; }
static void TC w_sub_clip(uint8_t *w)                    /* what lies below is not drawn; the torn edge lets it through */
{
    int b = AT(int, G_BORDER);
    C(0x4bbaa0, int, int, int, int, int)(AT(int, w + X) + b, AT(int, w + Y) + b, AT(int, w + X) + AT(int, w + W) - b, AT(int, w + Y) + AT(int, w + H) - b);
}
static void *TC w_tooltip(uint8_t *w, void *out) { (void)w; return F(0x64f2c1, void *, const char *)(out, g_tip); }

static void TC w_draw(uint8_t *w, int dest, int x, int y, int z)
{
    (void)z;
    x += AT(int, w + X); y += AT(int, w + Y);
    RECT all = { x, y, x + AT(int, w + W), y + AT(int, w + H) };
    if (!g_open || !AT(void *, w + TILES) || !C(0x4bb7c0, int, RECT *)(&all)) return;
    int back = C(0x4bb9b0, int, int)(dest), color = C(0x4bb870, int, int)(-1), clip = 0, mode = 0;
    F(0x41caa0, int, RECT *)(w, &all);
    for (int i = 0; i < g_now.n; i++) {
        const cmd *c = &g_now.at[i]; int cx = x + c->x, cy = y + c->y;
        C(0x4bb870, int, int)(c->color);
        switch (c->op) {
        case TEXT:
            C(0x4bb8f0, int, int)(F(0x4c1b90, int)((void *)(0x6dcd28 + 0xa8 * c->b)));
            C(0x4bba10, int, int)(c->a);
            C(0x4bb3e0, int, int, int, const char *)(cx, cy, g_now.str + c->s);
            break;
        case FILL: C(0x4bb430, int, int, int, int, int)(cx, cy, c->a, c->b); break;
        case PICTURE:
            C(0x4bb9c0, int, int)(c->s);
            C(0x4bb330, int, int, int, int, int, int, int)(c->a, c->b, cx, cy, c->c, c->d);
            break;
        case CLIP: {
            RECT r = { cx, cy, cx + c->a, cy + c->b };
            if (!clip) mode = C(0x4bb760, int, int)(3);
            clip = 1;
            C(0x4bb820, int, RECT *)(&r);
            break;
        }
        case CLIP_END: if (clip) C(0x4bb760, int, int)(mode); clip = 0; break;
        }
    }
    if (clip) C(0x4bb760, int, int)(mode);
    C(0x4bb870, int, int)(color);
    C(0x4bb9b0, int, int)(back);
}

/* ---- the wheel: the game gives it to the scroll bar whose rectangle has the pointer; a cell that wants it comes first ---- */
static void (TC *real_wheel)(uint8_t *s, int keys, int delta);
static void TC my_wheel(uint8_t *s, int keys, int delta)
{
    if (g_open && g_wheel_mine && s == screen()) g_wheel += (short)delta;
    else real_wheel(s, keys, delta);
}

/* ---- opening ---- */
static void make(void)
{
    static int done;
    if (done) return;
    done = 1;
    F(0x41c320, void *)(g_win);
    memcpy(g_vt, *(void **)g_win, sizeof g_vt);
    g_vt[0] = (void *)w_delete;
    g_vt[0x18 / 4] = (void *)w_on_mouse;
    g_vt[0x9c / 4] = (void *)w_draw;
    g_vt[0xd8 / 4] = (void *)w_nothing_1;               /* children mark their own places */
    g_vt[0xf4 / 4] = (void *)w_nothing;
    g_vt[0x100 / 4] = (void *)w_tooltip;
    g_vt[0x118 / 4] = (void *)w_close;
    g_vt[0x11c / 4] = (void *)w_can_close;
    g_vt[0x124 / 4] = (void *)w_sub_clip;
    *(void **)g_win = g_vt;
    for (int i = 0; i < 4; i++) AT(int, g_win + 0x80 + 4 * i) = AT(int, g_win + 0x70 + 4 * i) = -1;     /* no text, no sound of its own */
    om_hook(0x4b6a90, (void *)my_wheel, (void **)&real_wheel);
    char *ini, *copy;                                   /* the scroll bar of the ship overview: its number stands in that window's section */
    F(0x64f2c1, void *, const char *)(&ini, "./scripts/parchment.ini");
    int id = F(0x4be0b0, int, const char *, const char *, int, const char *)((void *)INI_FILES, "ShipList0", "ScrollbarID", 0, ini);
    g_bar = calloc(1, BAR_SIZE);
    F(0x460870, void *)(g_bar);
    F(0x64f2c1, void *, const char *)(&copy, ini);      /* who gets a CString as an argument destroys it */
    V(g_bar, 8, char, char *, int)(g_bar, copy, id);
    F(0x64f253, void)(&ini);
}
static void place(int w, int h)
{
    v3 p, s; void *town = AT(void *, G_TOWN_VIEW); int t = AT(int, G_TILE);
    V(town, 0x60, void, v3 *)(town, &p);
    V(town, 0x40, void, v3 *)(town, &s);
    int sw = V(screen(), 0x44, int)(screen());
    w = (w + t - 1) / t * t; h = (h + t - 1) / t * t;
    if (w > sw) w = sw / t * t;
    if (h > s.y) h = s.y / t * t;
    int x = p.x + (s.x - w) / 2, y = (s.y - h) / 2;     /* in the middle, but not lower than half a tile, as the ship overview */
    AT(int, g_win + X) = x < 0 ? 0 : x & ~3;
    AT(int, g_win + Y) = p.y + (y < 0 ? 0 : y > t / 2 ? t / 2 : y);
    AT(int, g_win + Z) = 0;
    AT(int, g_win + W) = w; AT(int, g_win + H) = h;
    if (AT(void *, g_win + TILES)) g_win[0x94] = 1;     /* so it chooses all tiles anew: its own way to a bigger size (0x41c420) leaves wrong ones at the right */
    F(0x41c5a0, void, int, int, char)(g_win, w, h, 0);
}

/* ---- once a frame ---- */
static void frame(void *u)
{
    (void)u;
    if (!g_open) return;
    if (host_mods[g_mod].off) { w_close(g_win); return; }
    void *last = AT(void *, G_LAST_WINDOW);
    if (!last || AT(void *, (uint8_t *)last + 8) != (void *)g_win) { w_close(g_win); return; }        /* a window of the game has opened above it: it goes */
    lua_State *L = host_L(); v3 m = { -1, -1, 0 }; uint8_t *s = screen();
    m.x = AT(int, s + 0xa0) - AT(int, g_win + X); m.y = AT(int, s + 0xa4) - AT(int, g_win + Y);
    int hit = 0;
    for (int i = 0; i < BUTTONS && !hit; i++) if (g_btn[i].shown && F(0x4c78b0, char)(g_btn[i].b)) hit = i + 1;
    lua_rawgeti(L, LUA_REGISTRYINDEX, g_ref);
    lua_pushinteger(L, m.x); lua_pushinteger(L, m.y);
    lua_pushinteger(L, bar_pos());
    lua_pushinteger(L, hit);
    lua_pushinteger(L, g_wheel / 120);
    g_wheel %= 120;
    if (g_click) { lua_pushinteger(L, g_at.x - AT(int, g_win + X)); lua_pushinteger(L, g_at.y - AT(int, g_win + Y)); }
    int args = 5 + 2 * g_click;
    g_click = 0;
    host_call(L, g_mod, args, 0, "its window");
}

/* ---- what window.lua gets ---- */
static int l_open(lua_State *L)                         /* mod, width, height, function(mouse x, y, scrolled, button, notches, click x, y) -> its real width and height */
{
    int m = luaL_checkint(L, 1), w = luaL_checkint(L, 2), h = luaL_checkint(L, 3);
    luaL_checktype(L, 4, LUA_TFUNCTION);
    if (!AT(void *, G_TOWN_VIEW) || !screen()) return 0;
    make();
    if (g_open) w_close(g_win);
    ((void (*)(int))0x462280)(0);
    if (AT(void *, G_LAST_WINDOW)) return 0;            /* one that must be answered first */
    lua_settop(L, 4);
    luaL_unref(L, LUA_REGISTRYINDEX, g_ref);
    g_ref = luaL_ref(L, LUA_REGISTRYINDEX); g_mod = m;
    if (!g_registered) g_registered = 1, host_on_frame(0, LUA_NOREF, frame, NULL);
    g_now.n = g_next.n = g_next.len = 0; g_click = g_wheel = g_wheel_mine = 0; *g_tip = 0;
    place(w, h);
    g_win[VISIBLE] = 1;
    add_child(g_win);
    g_open = 1;
    F(0x462390, char)(g_win);
    dirty_all();
    lua_pushinteger(L, AT(int, g_win + W)); lua_pushinteger(L, AT(int, g_win + H));
    return 2;
}
static int l_size(lua_State *L)                         /* width, height; takes the buttons and the scroll bar off -> the real size */
{
    if (!g_open) return 0;
    dirty_all();
    for (int i = 0; i < BUTTONS; i++) if (g_btn[i].shown) remove_child(g_btn[i].b), g_btn[i].shown = 0;
    bar_off();
    place(luaL_checkint(L, 1), luaL_checkint(L, 2));
    dirty_all();
    lua_pushinteger(L, AT(int, g_win + W)); lua_pushinteger(L, AT(int, g_win + H));
    return 2;
}
static int l_close(lua_State *L) { (void)L; if (g_open) w_close(g_win); return 0; }
static int l_is_open(lua_State *L) { lua_pushboolean(L, g_open); return 1; }
static int l_button(lua_State *L)                       /* number, template, text or nil, x, y, enabled, colour of the text when it is not; x = nil: hides it */
{
    int i = luaL_checkint(L, 1) - 1;
    if (i < 0 || i >= BUTTONS || !g_open) return 0;
    button *b = &g_btn[i];
    if (lua_isnoneornil(L, 4)) { if (b->shown) remove_child(b->b); b->shown = 0; return 0; }
    const void *from = (const void *)(uintptr_t)luaL_checkint(L, 2); const char *text = luaL_optstring(L, 3, "");
    int x = luaL_checkint(L, 4), y = luaL_checkint(L, 5), on = lua_toboolean(L, 6);
    if (b->shown && (b->from != from || b->dx != x || b->dy != y)) remove_child(b->b), b->shown = 0;
    if (b->from != from) {
        if (b->b) V(b->b, 0, void, int)(b->b, 0);       /* its destructor, the memory stays */
        else b->b = calloc(1, BUTTON_SIZE);
        memset(b->b, 0, BUTTON_SIZE);
        F(0x4c6910, void *)(b->b);
        F(0x4c7a90, int, void *)((void *)from, b->b);
        for (int k = 0; k < 4; k++) AT(int, b->b + 0x80 + 4 * k) = -1;
        b->from = from; *b->text = 0;
    }
    if (*text && strcmp(text, b->text)) { snprintf(b->text, sizeof b->text, "%s", text); F(0x4c7780, int, const char *)(b->b, b->text); }
    AT(uint32_t, b->b + 0xc8) = (uint32_t)(int64_t)luaL_optnumber(L, 7, 4286611584.0);
    if (b->b[0x41] != on || (AT(int, b->b + 4) != 0) != on) V(b->b, 0x34, void, int)(b->b, on), V(b->b, 0x2c, void, int)(b->b, on), V(b->b, 0xd4, int)(b->b);
    if (!b->shown) {
        b->dx = x; b->dy = y; b->shown = 1;
        F(0x4c78b0, char)(b->b);                        /* a press from before */
        button_place(b);
        V(b->b, 0xcc, char, int)(b->b, 1);
    }
    return 0;
}
static int l_bar(lua_State *L)                          /* right edge, top, bottom, length of all, step, position */
{
    if (!g_open) return 0;
    g_bar_x = luaL_checkint(L, 1); g_bar_y0 = luaL_checkint(L, 2); g_bar_y1 = luaL_checkint(L, 3); g_bar_len = luaL_checkint(L, 4); g_bar_step = luaL_checkint(L, 5);
    bar_place(luaL_optint(L, 6, 0));
    return 0;
}
static cmd *put(int op, int x, int y, uint32_t color)
{
    list *l = &g_next;
    if (l->n == l->cap) l->at = realloc(l->at, (l->cap = l->cap * 2 + 64) * sizeof *l->at);
    cmd *c = &l->at[l->n++];
    memset(c, 0, sizeof *c);
    c->op = op; c->x = x; c->y = y; c->color = color;
    return c;
}
static uint32_t color_at(lua_State *L, int i) { return (uint32_t)(int64_t)luaL_optnumber(L, i, 4278190080.0); }
static int l_text(lua_State *L)                         /* x, y, text, font 0..5, anchor 1 left 2 right 3 middle, colour */
{
    size_t n; const char *s = luaL_checklstring(L, 3, &n); list *l = &g_next;
    cmd *c = put(TEXT, luaL_checkint(L, 1), luaL_checkint(L, 2), color_at(L, 6));
    c->b = luaL_optint(L, 4, 1); c->a = luaL_optint(L, 5, 1);
    if (c->b < 0 || c->b > 5) c->b = 1;
    if (l->len + (int)n + 1 > l->room) l->str = realloc(l->str, l->room = l->room * 2 + n + 1024);
    c->s = l->len;
    memcpy(l->str + l->len, s, n + 1);
    l->len += n + 1;
    return 0;
}
static int l_fill(lua_State *L)                         /* x, y, width, height, colour */
{
    cmd *c = put(FILL, luaL_checkint(L, 1), luaL_checkint(L, 2), color_at(L, 5));
    c->a = luaL_checkint(L, 3); c->b = luaL_checkint(L, 4);
    return 0;
}
static int l_picture(lua_State *L)                      /* x, y, texture, x, y, width, height in it, colour */
{
    cmd *c = put(PICTURE, luaL_checkint(L, 1), luaL_checkint(L, 2), lua_isnoneornil(L, 8) ? 0xffffffff : color_at(L, 8));
    c->s = (int)(uint32_t)luaL_checknumber(L, 3); c->a = luaL_checkint(L, 4); c->b = luaL_checkint(L, 5); c->c = luaL_checkint(L, 6); c->d = luaL_checkint(L, 7);
    return 0;
}
static int l_clip(lua_State *L)                         /* x, y, width, height; nothing: no longer */
{
    if (lua_isnoneornil(L, 1)) { put(CLIP_END, 0, 0, 0xffffffff); return 0; }
    cmd *c = put(CLIP, luaL_checkint(L, 1), luaL_checkint(L, 2), 0xffffffff);
    c->a = luaL_checkint(L, 3); c->b = luaL_checkint(L, 4);
    return 0;
}
static int same(const cmd *a, const cmd *b)
{
    if (a->op != TEXT || b->op != TEXT) return !memcmp(a, b, sizeof *a);
    return !memcmp(a, b, offsetof(cmd, s)) && !strcmp(g_now.str + a->s, g_next.str + b->s);
}
static int l_show(lua_State *L)                         /* what has been put since the last time is the window's content now */
{
    static uint8_t band[512];                           /* of 4 lines */
    int n = g_now.n > g_next.n ? g_now.n : g_next.n, h = AT(int, g_win + H), w = AT(int, g_win + W), bands = 0;
    (void)L;
    memset(band, 0, sizeof band);
    for (int i = 0; i < n; i++) {
        const cmd *c[2] = { i < g_now.n ? &g_now.at[i] : NULL, i < g_next.n ? &g_next.at[i] : NULL };
        if (c[0] && c[1] && same(c[0], c[1])) continue;
        for (int k = 0; k < 2; k++) if (c[k] && c[k]->op != CLIP_END) {
            int y0 = c[k]->y, y1 = y0 + (c[k]->op == TEXT ? c[k]->b < 2 ? 20 : 90 : c[k]->op == PICTURE ? c[k]->d : c[k]->b);
            if (c[k]->op == TEXT && c[k]->b >= 2 && c[k]->b < 5) y1 = y0 + 28;
            for (int j = y0 < 0 ? 0 : y0 / 4; j <= y1 / 4 && j < 512; j++) band[j] = 1, bands = 1;
        }
    }
    list t = g_now; g_now = g_next; g_next = t;
    g_next.n = g_next.len = 0;
    if (g_open && bands) for (int i = 0; i * 4 < h && i < 512; i++) if (band[i]) {
        int j = i;
        while (j < 512 && band[j]) j++;
        dirty(0, i * 4, w, j * 4 < h ? j * 4 : h);
        i = j;
    }
    return 0;
}
static int l_tip(lua_State *L)                          /* the tooltip of what the mouse is on */
{
    const char *s = luaL_optstring(L, 1, "");
    if (!strcmp(s, g_tip)) return 0;
    snprintf(g_tip, sizeof g_tip, "%s", s);
    uint8_t *a = screen();
    if (g_open && a && a[0x120]) F(0x4b8380, char, char)(a, 0);        /* the old one goes at once, the new one comes after the usual time */
    return 0;
}
static int l_wheel(lua_State *L) { int on = lua_toboolean(L, 1); if (!on) g_wheel = 0; g_wheel_mine = on; return 0; }      /* the wheel is for what is under the pointer, not for the scroll bar */
static int l_room(lua_State *L)                         /* width and height of the biggest window */
{
    int t = AT(int, G_TILE); void *town = AT(void *, G_TOWN_VIEW);
    if (!screen() || !town || !t) return 0;
    lua_pushinteger(L, V(screen(), 0x44, int)(screen()) / t * t);
    lua_pushinteger(L, V(town, 0x48, int)(town) / t * t);
    return 2;
}
static int l_class(lua_State *L) { lua_pushnumber(L, (uint32_t)(uintptr_t)g_vt); return 1; }                                      /* the address of the window's vtable: what the view of such a window begins with */
static int l_width(lua_State *L) { lua_pushinteger(L, F(0x4c1b20, int, const char *)((void *)(0x6dcd28 + 0xa8 * luaL_checkint(L, 1)), luaL_checkstring(L, 2))); return 1; }

void window_lua(lua_State *L)
{
    static const luaL_Reg fn[] = { { "open", l_open }, { "size", l_size }, { "close", l_close }, { "is_open", l_is_open }, { "button", l_button }, { "bar", l_bar }, { "text", l_text }, { "fill", l_fill },
        { "picture", l_picture }, { "clip", l_clip }, { "show", l_show }, { "tip", l_tip }, { "wheel", l_wheel }, { "width", l_width }, { "room", l_room }, { "class", l_class }, { NULL, NULL } };
    lua_newtable(L);
    luaL_register(L, NULL, fn);
}
