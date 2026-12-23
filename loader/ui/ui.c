/* ui.c: our pages in the game's options screen.
 *
 * Nothing here looks like the game, it is the game: the rows are its own buttons and sliders, copied from those of the options screen the way that screen copies
 * them itself, and they hang in the same list of children.  So states, sounds, repeat, dragging and dirty rectangles are the game's work.  While a page of ours is
 * open the original children are hidden, which also makes them deaf; the original frame function still runs then, finds nothing pressed, and keeps
 * the music and the network going.  Only the drawing of the texts is done twice, ours and theirs.  How the screen works: docs/findings/options-screen.md.
 * The screen is always 800x600: in a running game it changes the resolution for as long as it is open. */
#include "ui.h"
#include <stdio.h>
#include <stdlib.h>

#define TC __attribute__((thiscall))
#define V(o, slot, R, ...) (((R (TC *)(void *, ##__VA_ARGS__))(*(void ***)(o))[(slot) / 4]))            /* a virtual method */
#define F(va, R, ...) ((R (TC *)(void *, ##__VA_ARGS__))(va))                                           /* a method */
#define C(va, R, ...) ((R (*)(__VA_ARGS__))(va))
typedef uint8_t u8;
typedef struct { int x, y, z; } v3;

/* ---- the options screen, ui_options_t in kb/ ---- */
enum { SCREEN = 0x6cbdf0, CHILDREN = 0x94, N_CHILDREN = 0xc0, MOUSE_X = 0xa0, MOUSE_Y = 0xa4,
       BACK = 0x1d0, MINUS = 0x2a8, PLUS = 0x390, LEFT = 0x9e8, RIGHT = 0xad0, QUIT = 0x16b0, SAVE = 0x15bc, OK = 0x17a4, CANCEL = 0x1898,
       TRACK = 0x24a0, DOWN = 0x2728, UP = 0x29e0 };
enum { BUTTON_SIZE = 0xe8, TEXT_BUTTON_SIZE = 0xf4, SLIDER_SIZE = 0x3b0, ANIM_SIZE = 0xd8 };
enum { FONT_VALUE = 0x6dce78, FONT_LABEL = 0x6dcfc8, FONT_TITLE = 0x6dd070, FONT_SMALL = 0x6dcdd0 };
#define ESC AT(u8, 0x6dcbdb)            /* Esc went down; the screen that acts on it sets it to 0 */
#define TOWN_VIEW AT(void *, 0x6e51ac)  /* not NULL = a game is running */

enum { ROWS = 11, TOP = 110, PITCH = 32, X_MINUS = 510, X_PLUS = 718, X_LABEL = 494, X_LEFT = 200, X_HELP = 742, Y_HELP = 497, Y_END = 532, WHITE = -1, DIM = 0x80ffffff, GOLD = 0xfff1680c };

/* ---- pages ---- */
typedef struct { const om_row *r; char now[64], open[64], start[64]; } state;           /* the value: on the screen, when the page was opened, when the game started */
static state *g_row; static int g_rows;
static struct { char title[64]; int first, n; } g_page[32]; static int g_pages;         /* a page of the screen: `n` rows of g_row */
static struct { const char *section; int (*fn)(const char *, const char *); } g_listen[16]; static int g_listeners;

void om_ui_add_page(const om_page *p)
{
    g_row = realloc(g_row, (g_rows + p->n) * sizeof *g_row);
    for (int at = 0, k = 1; at < p->n && g_pages < 32; at += ROWS, k++) {
        int n = p->n - at < ROWS ? p->n - at : ROWS;
        snprintf(g_page[g_pages].title, 64, k > 1 ? "%s %d" : "%s", p->title, k);
        g_page[g_pages].first = g_rows; g_page[g_pages++].n = n;
        for (int i = 0; i < n; i++) {
            state *s = &g_row[g_rows++];
            memset(s, 0, sizeof *s);
            s->r = &p->rows[at + i];
            if (s->r->kind != OM_ACTION) snprintf(s->start, 64, "%s", om_get(s->r->section, s->r->key, s->r->def));
        }
    }
}
void om_ui_listen(const char *section, int (*fn)(const char *, const char *))
{
    if (g_listeners < 16) g_listen[g_listeners].section = section, g_listen[g_listeners++].fn = fn;
}
static int is_open;
const char *om_ui_value(const char *section, const char *key)
{
    for (int i = 0; i < g_rows; i++) {
        const om_row *r = g_row[i].r;
        if (r->kind != OM_ACTION && !_stricmp(r->section, section) && !_stricmp(r->key, key)) return is_open ? g_row[i].now : om_get(section, key, r->def);
    }
    return NULL;
}
static void tell(state *s)                              /* the new value goes to the file and to whom it concerns */
{
    const om_row *r = s->r;
    om_set(r->section, r->key, s->now);
    for (int i = 0; i < g_listeners; i++) if (!_stricmp(g_listen[i].section, r->section) && g_listen[i].fn(r->key, s->now)) strcpy(s->start, s->now);
    if (r->changed) r->changed(r, s->now);
}
static int truth(const char *v) { return !_stricmp(v, "on") || !_stricmp(v, "yes") || !_stricmp(v, "true") || atoi(v) != 0; }
static int same(const om_row *r, const char *a, const char *b) { return r->kind == OM_SWITCH ? truth(a) == truth(b) : !_stricmp(a, b); }
static int place(const state *s, int *n)                /* which of its *n values a row has, -1 = one that the player wrote into the file himself */
{
    const om_row *r = s->r;
    if (r->kind == OM_SWITCH) { *n = 2; return truth(s->now); }
    if (r->kind == OM_CHOICE) {
        int at = -1;
        for (*n = 0; r->choices[*n].value; ++*n) if (!_stricmp(r->choices[*n].value, s->now)) at = *n;
        return at;
    }
    if (r->kind == OM_ACTION) return *n = 0;
    *n = (int)((r->max - r->min) / r->step + 1.5);
    double k = (atof(s->now) - r->min) / r->step;
    return k < 0 ? 0 : k > *n - 1 ? *n - 1 : (int)(k + 0.5);
}
static void put(state *s, int k)
{
    const om_row *r = s->r; char b[64];
    if (r->kind == OM_SWITCH) strcpy(b, k ? "on" : "off");
    else if (r->kind == OM_CHOICE) snprintf(b, 64, "%s", r->choices[k].value);
    else snprintf(b, 64, "%g", r->min + k * r->step);
    if (!strcmp(b, s->now)) return;
    strcpy(s->now, b);
    if (r->flags & OM_PREVIEW) tell(s);
}
static const char *shown(const state *s)
{
    static char b[96]; int n, k = place(s, &n);
    const om_row *r = s->r;
    if (r->kind == OM_SWITCH) return AT(char *, 0x69ae24 - 4 * k);      /* the game's own words */
    if (r->kind == OM_CHOICE) return k < 0 ? s->now : r->choices[k].name;
    snprintf(b, sizeof b, "%s%s", s->now, r->unit ? r->unit : "");
    return b;
}
static int is_off(const state *s) { return s->r->off && s->r->off(s->r); }

/* ---- the widgets ---- */
typedef struct { void *minus, *plus, *left, *right, *act, *track, *slider, *down, *up; } slot;
static slot g_slot[ROWS + 1];                           /* from the top; the first one is the chooser of the page */
static void *g_enter, *g_ok, *g_cancel;                 /* Enhancements; OK and Cancel of our pages */
static char g_ini[MAX_PATH];
static int g_built, g_theirs, g_was_visible[128];       /* the children that are not ours come first in the list */
static int g_at, g_hover = -1, g_width;                 /* the page; the row whose help is shown; of a small button */

static u8 *scr(void) { return AT(u8 *, SCREEN); }
static v3 size(void *w) { v3 s = { 0, 0, 0 }; V(w, 0x40, void, v3 *)(w, &s); return s; }
static v3 offset(void *w) { v3 s = { 0, 0, 0 }; V(w, 0x84, void, v3 *)(w, &s); return s; }
static void show(void *w, int on) { if (w) V(w, 0xcc, char, int)(w, on); }
static void able(void *w, int on) { if (w) V(w, 0x34, void, int)(w, on); }
static int fired(void *w) { return w && F(0x4c78b0, char)(w); }
static void dirty(int x0, int y0, int x1, int y1)
{
    u8 *s = scr(); int x = AT(int, s + 0x14), y = AT(int, s + 0x18);
    RECT r = { x + x0, y + y0, x + x1, y + y1 };
    ((void (__stdcall *)(RECT *))0x4b9650)(&r);
}
static void add(void *w, int x, int y, int on)
{
    for (int i = 0; i < 4; i++) AT(int, (u8 *)w + 0x80 + 4 * i) = -1;     /* no tooltips of the original */
    V(w, 0x78, void, int, int)(w, x, y);
    F(0x4b4e30, int, void *)(scr(), w);
    show(w, on);
}
static void *button(int from, int x, int y)
{
    u8 *b = calloc(1, BUTTON_SIZE);
    F(0x4c6910, void *)(b);
    F(0x4c7a90, int, void *)(scr() + from, b);
    b[0xbc] = b[0xbd] = 0;
    add(b, x, y, 0);
    return b;
}
static void *text_button(int from, const char *text, int x, int y)
{
    u8 *b = calloc(1, TEXT_BUTTON_SIZE);
    F(0x464ad0, void *)(b);
    F(0x464f30, int, void *)(scr() + from, b);
    b[0xbc] = b[0xbd] = 0;
    if (text) F(0x4c7780, int, const char *)(b, text);
    add(b, x, y, 0);
    able(b, 1);
    return b;
}
static void *track(int x, int y)
{
    u8 *t = calloc(1, ANIM_SIZE);
    F(0x4acdd0, void *)(t);
    F(0x4ada30, void, void *)(scr() + TRACK, t);
    add(t, x, y, 0);
    return t;
}
static void *slider(int x, int y)
{
    u8 *s = calloc(1, SLIDER_SIZE); char *name;
    F(0x4cf5d0, void *)(s);
    F(0x64f2c1, void *, const char *)(&name, g_ini);    /* a CString; who gets it as an argument destroys it */
    V(s, 8, char, char *, int)(s, name, 1);
    add(s, x, y, 0);
    return s;
}
static int row_y(int i) { return TOP + i * PITCH; }
static int chooser(void) { return g_pages > 1; }        /* it takes the first place; with one page there is none and the rows start there */
static int most(int i, int kind)                        /* does any page have such a row in place i? */
{
    if ((i -= chooser()) < 0) return kind == OM_CHOICE;
    for (int p = 0; p < g_pages; p++) if (i < g_page[p].n && g_row[g_page[p].first + i].r->kind == kind) return 1;
    return 0;
}
static void build(void)                                 /* what the pages need and is not there yet */
{
    for (int i = 0; i <= ROWS; i++) {
        slot *s = &g_slot[i]; int y = row_y(i);
        if (!s->left && (most(i, OM_SWITCH) || most(i, OM_CHOICE))) s->left = button(LEFT, X_MINUS, y), s->right = button(RIGHT, X_PLUS, y);
        if (!s->minus && most(i, OM_NUMBER)) s->minus = button(MINUS, X_MINUS, y), s->plus = button(PLUS, X_PLUS, y);
        if (!s->act && most(i, OM_ACTION)) {
            v3 b = size(scr() + MINUS), a = size(scr() + CANCEL);
            s->act = text_button(CANCEL, NULL, (X_MINUS + X_PLUS + g_width - a.x) / 2, y + (b.y - a.y) / 2);
            AT(int, (u8 *)s->act + 0xc8) = 0xff808080;  /* its text when greyed out */
        }
        if (!s->track && most(i, OM_SLIDER)) {      /* the parts lie to each other as those of the music volume */
            v3 b = size(scr() + MINUS), d = offset(scr() + DOWN), t = offset(scr() + TRACK), u = offset(scr() + UP), k = offset(scr() + 0x1990);
            int by = y + (b.y - size(scr() + DOWN).y) / 2 - d.y;
            s->track = track(t.x, t.y + by); s->slider = slider(k.x, k.y + by); s->down = button(DOWN, d.x, d.y + by); s->up = button(UP, u.x, u.y + by);
        }
    }
}

/* ---- a page ---- */
static state *at_slot(int i) { i -= chooser(); return i >= 0 && i < g_page[g_at].n ? &g_row[g_page[g_at].first + i] : NULL; }
static void refresh(void)                               /* the widgets as the values say */
{
    for (int i = 0; i <= ROWS; i++) {
        slot *w = &g_slot[i]; state *s = is_open ? at_slot(i) : NULL;
        int kind = s ? s->r->kind : -1, n = 0, k = s ? place(s, &n) : 0, off = s && is_off(s);
        if (is_open && !i && chooser()) kind = OM_CHOICE, k = g_at, n = g_pages;
        int arrows = kind == OM_SWITCH || kind == OM_CHOICE;
        able(w->left, !off && k != 0); able(w->right, !off && k < n - 1);
        able(w->minus, !off && k > 0); able(w->plus, !off && k < n - 1);
        able(w->down, !off); able(w->up, !off); able(w->slider, !off); able(w->act, !off);
        show(w->left, arrows); show(w->right, arrows);
        show(w->minus, kind == OM_NUMBER); show(w->plus, kind == OM_NUMBER);
        show(w->track, kind == OM_SLIDER); show(w->slider, kind == OM_SLIDER && !off);  /* a slider has no grey look: it loses its knob */
        show(w->down, kind == OM_SLIDER); show(w->up, kind == OM_SLIDER);
        show(w->act, kind == OM_ACTION);
        if (kind == OM_ACTION) F(0x4c7780, int, const char *)(w->act, s->r->def);
        if (kind == OM_SLIDER && !AT(u8, (u8 *)w->slider + 0x43)) {
            F(0x4d0b60, int, int)(w->slider, 0); F(0x4d0b50, int, int)(w->slider, n - 1);
            F(0x4d0bd0, void, int)(w->slider, k);
        }
    }
}
static void theirs(int on)                              /* the original rows and buttons */
{
    u8 *s = scr(); void **c = AT(void **, s + CHILDREN);
    for (int i = 0; i < g_theirs; i++) {
        void *w = c[4 * i];
        if (!on) g_was_visible[i] = AT(u8, (u8 *)w + 0x48);
        show(w, on && g_was_visible[i]);
    }
}
static void page_open(void)
{
    if (is_open || !g_pages) return;
    build();
    for (int i = 0; i < g_rows; i++) if (g_row[i].r->kind != OM_ACTION) {
        const om_row *r = g_row[i].r;
        snprintf(g_row[i].now, 64, "%s", om_get(r->section, r->key, r->def));
        strcpy(g_row[i].open, g_row[i].now);
    }
    if (g_at >= g_pages) g_at = 0;
    g_hover = -1;
    theirs(0);
    is_open = 1;
    show(g_enter, 0); show(g_ok, 1); show(g_cancel, 1);
    refresh();
    dirty(0, 0, 800, 600);
}
static void page_close(int keep)
{
    if (!is_open) return;
    for (int i = 0; i < g_rows; i++) {
        state *s = &g_row[i];
        if (s->r->kind == OM_ACTION || !strcmp(s->now, s->open)) continue;
        if (keep) { if (!(s->r->flags & OM_PREVIEW)) tell(s); }
        else { strcpy(s->now, s->open); if (s->r->flags & OM_PREVIEW) tell(s); }
    }
    is_open = 0;
    show(g_ok, 0); show(g_cancel, 0);
    refresh();
    theirs(1); show(g_enter, 1);
    dirty(0, 0, 800, 600);
}
static void row_dirty(int i) { dirty(X_LEFT - 20, row_y(i) - 4, 760, row_y(i) + PITCH); }
static void page_frame(void)
{
    if (fired(g_ok)) { V(g_ok, 0x2c, void, int)(g_ok, 1); page_close(1); return; }
    if (fired(g_cancel)) { V(g_cancel, 0x2c, void, int)(g_cancel, 1); page_close(0); return; }
    int turn = chooser() ? fired(g_slot[0].right) - fired(g_slot[0].left) : 0;
    if (turn && g_at + turn >= 0 && g_at + turn < g_pages) { g_at += turn; g_hover = -1; refresh(); dirty(0, 0, 800, 600); return; }
    for (int i = chooser(); i <= ROWS; i++) {
        state *s = at_slot(i); slot *w = &g_slot[i];
        if (!s) break;
        int n, k = place(s, &n), to = k;
        switch (s->r->kind) {
        case OM_ACTION: if (fired(w->act) && s->r->changed) s->r->changed(s->r, ""); continue;
        case OM_NUMBER: to += fired(w->plus) - fired(w->minus); break;
        case OM_SLIDER:
            to += fired(w->up) - fired(w->down);
            if (V(w->slider, 0xc4, char)(w->slider)) to = F(0x4d0e40, int)(w->slider);
            break;
        default: to += fired(w->right) - fired(w->left);
        }
        if (to == k) continue;
        put(s, to < 0 ? 0 : to > n - 1 ? n - 1 : to);
        refresh();
        for (int j = chooser(); at_slot(j); j++) if (j == i || at_slot(j)->r->off) row_dirty(j);
        dirty(X_LEFT - 20, Y_HELP, 760, Y_END);
    }
    u8 *s = scr();
    int x = AT(int, s + MOUSE_X) - AT(int, s + 0x14), y = AT(int, s + MOUSE_Y) - AT(int, s + 0x18), h = y < TOP - 4 || x < X_LEFT || x > 760 ? -1 : (y - TOP + 4) / PITCH;
    if (!at_slot(h)) h = -1;
    if (h != g_hover) { g_hover = h; dirty(X_LEFT - 20, Y_HELP, 760, Y_END); }
}

/* ---- the texts ---- */
static int width(int font, const char *t) { return F(0x4c1b20, int, const char *)((void *)font, t); }
static void text(int dest, int font, int x, int y, const char *t, int mode, int color)
{
    int c = C(0x4bb870, int, int)(color);
    F(0x4c1780, int, int, int, int, const char *, int)((void *)font, dest, x, y, t, mode);
    C(0x4bb870, int, int)(c);
}
static void fitted(int dest, int font, int x, int mid, const char *t, int mode, int color, int room)    /* too long: the smaller font, then "..." */
{
    char b[128]; size_t n = strlen(t);
    if (width(font, t) > room) font = font == FONT_LABEL ? FONT_VALUE : FONT_SMALL;
    snprintf(b, sizeof b, "%s", t);
    while (width(font, b) > room && n > 1) { n = (n < 120 ? n : 120) - 1; strcpy(b + n, "..."); }
    text(dest, font, x, mid - size((void *)font).y / 2, b, mode, color);
}
static void help(int dest, const char *t)                /* in one line, or in the two that differ least */
{
    char l[2][256]; int room = X_HELP - X_LEFT, best = 1 << 30, at = 0, n = (int)strlen(t);
    if (width(FONT_SMALL, t) > room) for (int i = 1; i < n && i < 256; i++) if (t[i] == ' ') {
        snprintf(l[0], 256, "%.*s", i, t);
        int a = width(FONT_SMALL, l[0]), b = width(FONT_SMALL, t + i + 1), d = a > b ? a - b : b - a;
        if (a <= room && d < best) best = d, at = i;
    }
    snprintf(l[0], 256, "%.*s", at ? at : n, t); snprintf(l[1], 256, "%s", at ? t + at + 1 : "");
    for (int i = 0, h = size((void *)FONT_SMALL).y; i < 2; i++) if (*l[i]) fitted(dest, FONT_SMALL, X_HELP, Y_HELP + h / 2 + i * (h + 1), l[i], 2, WHITE, room);
}
static void page_draw(u8 *s, int dest, int x, int y, int z)
{
    int ox = x + AT(int, s + 0x14), oy = y + AT(int, s + 0x18), hb = size(s + MINUS).y, mid = ox + (X_MINUS + X_PLUS + g_width) / 2;
    int room = X_PLUS - X_MINUS - g_width - 8, back = C(0x4bb9b0, int, int)(dest);
    V(s + BACK, 0x9c, void, int, int, int, int)(s + BACK, dest, x, y, z);
    text(dest, FONT_TITLE, ox + 759, oy + 13, "Enhancements", 2, 0x90000000);
    text(dest, FONT_TITLE, ox + 757, oy + 11, "Enhancements", 2, WHITE);
    if (chooser()) {
        fitted(dest, FONT_LABEL, ox + X_LABEL, oy + row_y(0) + hb / 2, "Page", 2, WHITE, X_LABEL - X_LEFT);
        fitted(dest, FONT_VALUE, mid, oy + row_y(0) + hb / 2, g_page[g_at].title, 3, WHITE, room);
    }
    for (int i = chooser(); i <= ROWS; i++) {
        state *st = at_slot(i); char b[160];
        if (!st) break;
        const om_row *r = st->r;
        int my = oy + row_y(i) + hb / 2, color = is_off(st) ? DIM : WHITE;
        int mark = (r->flags & OM_RESTART) && r->kind != OM_ACTION && !same(r, st->now, st->start);
        snprintf(b, sizeof b, r->kind == OM_SLIDER ? "%s  %s" : "%s", r->label, shown(st));
        fitted(dest, FONT_LABEL, ox + X_LABEL, my, r->kind == OM_ACTION ? r->label : b, 2, color, X_LABEL - X_LEFT);
        if (r->kind == OM_ACTION || r->kind == OM_SLIDER) continue;
        fitted(dest, FONT_VALUE, mid, my - (mark ? 6 : 0), shown(st), 3, color, room);
        if (mark) fitted(dest, FONT_SMALL, mid, my + 8, "after restart", 3, GOLD, room);
    }
    if (g_hover >= 0) {                                 /* a label or a value that was cut above is written out here */
        state *st = at_slot(g_hover); const om_row *r = st->r; char b[512];
        const char *v = r->kind == OM_ACTION ? "" : shown(st);
        int cut = width(FONT_VALUE, r->label) > X_LABEL - X_LEFT, cut_v = r->kind != OM_SLIDER && width(FONT_SMALL, v) > room;
        snprintf(b, sizeof b, "%s%s%s%s%s", cut ? r->label : "", cut && cut_v ? " = " : "", cut_v ? v : "", (cut || cut_v) && r->help ? ": " : "", r->help ? r->help : "");
        if (*b) help(dest, b);
    }
    C(0x4bb9b0, int, int)(back);
    F(0x4b58c0, int, int, int, int, int)(s, dest, x, y, z);
}

/* ---- the hooks ---- */
static char (TC *real_load)(void *, char *, int);
static int (TC *real_open)(void *);
static int (TC *real_frame)(void *);
static void (TC *real_draw)(void *, int, int, int, int);
static int (TC *real_title)(void *, int, int, int, int);

static char TC my_load(u8 *s, char *ini, int section)   /* once, before the main menu */
{
    snprintf(g_ini, sizeof g_ini, "%s", ini);
    char r = real_load(s, ini, section);
    if (s != scr()) return r;
    memset(g_slot, 0, sizeof g_slot);                   /* a second time: the old widgets are in no list any more */
    is_open = 0;
    g_theirs = AT(int, s + N_CHILDREN);
    if (g_theirs > 128) { om_log("ui: the options screen is not the one we know"); return r; }
    g_width = size(s + MINUS).x;
    v3 save = offset(s + SAVE), ok = offset(s + OK), cancel = offset(s + CANCEL);
    g_enter = text_button(CANCEL, "Enhancements", save.x, save.y);
    g_ok = text_button(OK, NULL, ok.x, ok.y);
    g_cancel = text_button(CANCEL, NULL, cancel.x, cancel.y);
    show(g_enter, 1);
    g_built = 1;
    return r;
}
static int TC my_open(u8 *s)                            /* whenever the screen comes up: in a running game with Load, Save and Quit */
{
    if (g_built && s == scr()) {
        if (is_open) page_close(0);
        v3 p = offset(s + SAVE), q = offset(s + QUIT);
        if (TOWN_VIEW) p = q, p.y -= offset(s + SAVE).y - q.y;
        F(0x4b51a0, char, void *, int, int, int)(s, g_enter, p.x, p.y, p.z);
    }
    return real_open(s);
}
static int TC my_frame(u8 *s)
{
    if (!g_built || s != scr()) return real_frame(s);
    if (is_open && ESC) { ESC = 0; page_close(0); return -1; }
    int r = real_frame(s);
    if (r != -1) { if (is_open) page_close(0); return r; }
    if (is_open) page_frame();
    else if (fired(g_enter)) { V(g_enter, 0x2c, void, int)(g_enter, 1); page_open(); }
    return r;
}
static void TC my_draw(u8 *s, int dest, int x, int y, int z)
{
    if (is_open && s == scr()) page_draw(s, dest, x, y, z);
    else real_draw(s, dest, x, y, z);
}
static int TC my_title(u8 *s, int dest, int x, int y, int z)
{
    int r = real_title(s, dest, x, y, z);
    text(dest, FONT_VALUE, 20, 570, "OpenMare " OM_VERSION, 1, WHITE);  /* opposite to the game's V1.1 */
    return r;
}

void om_ui_init(void)
{
    if (!om_hook(0x45ce70, (void *)my_load, (void **)&real_load) || !om_hook(0x45e3d0, (void *)my_open, (void **)&real_open)
        || !om_hook(0x45f1d0, (void *)my_frame, (void **)&real_frame) || !om_hook(0x45e920, (void *)my_draw, (void **)&real_draw)) return;
    om_hook(0x42f280, (void *)my_title, (void **)&real_title);
    om_ui_pages();
}
