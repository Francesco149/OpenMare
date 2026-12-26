/* fine.cpp: [display] pictures = fine.  The game's pictures enlarged 2 or 4 times on the graphics card by a small network while he plays (net.hlsl, fine.hlsl), for mirror.hlsl to draw with.
 * All of it on the thread that owns the device.  Why like this, and what was tried: docs/findings/larger-pictures.md; how it is used: loader/docs/display.md "Larger pictures".
 *
 *   picture   what lies in the store at a place.  Known by its content, so what is finished stays valid when it comes back: after another screen size, a loaded game, in the next winter.
 *   part      a rectangle of a picture as the game draws it: a house comes in columns of 17 pixels.
 *   piece     the parts that touch in the picture and on the screen: they are enlarged together, with their own surroundings, and lie in a page.
 *   block     the same for the town's ground, by its place on the map.
 * A sheet is as many windows (a piece with 12 pixels around it, or 34 where a large one is done in several) as fit; the network goes over it in about 150 dispatches, some after each
 * picture shown, by the time they take.  Until a part is finished mirror.hlsl draws it with a cubic curve, then the two are mixed for a quarter of a second. */
#include "om.h"
#include "mirror.h"
#include <d3d11.h>
#include <dxgi1_4.h>
#include <math.h>
#include <stdlib.h>
#include <initializer_list>
#include "shaders.h"

extern "C" { volatile long fine_cells[CELLS_DOWN][CELLS_ACROSS]; volatile int fine_wanted, fine_off; }

enum { SHEET = 352, PAD = 12, PAD_SMALL = 8, SEES = 34, JOB = 260, MOST = 512, GRID = 256, BLOCK = 128, PAGE = 2048, CELL = 32, ACROSS = PAGE / CELL };
enum { KEY, BLEND, COPY, OTHER };                       /* as in mirror.hlsl */
enum { PEOPLE = 48 };                                   /* pixels: a person, a dog, a gull at most */
enum { FADE_MS = 250, AT_REST_MS = 250 };

template <class T> static void drop(T *&p) { if (p) { p->Release(); p = NULL; } }
static int low(int a, int b) { return a < b ? a : b; }
static int high(int a, int b) { return a > b ? a : b; }
static uint64_t mix(uint64_t h, uint64_t v) { h = (h ^ v) * 0x9e3779b97f4a7c15ull; return h ^ h >> 29; }

struct rect { int x0, y0, x1, y1; };
static rect meet(rect a, rect b) { return { high(a.x0, b.x0), high(a.y0, b.y0), low(a.x1, b.x1), low(a.y1, b.y1) }; }
static rect both(rect a, rect b) { return { low(a.x0, b.x0), low(a.y0, b.y0), high(a.x1, b.x1), high(a.y1, b.y1) }; }
static rect wider(rect a, int n) { return { a.x0 - n, a.y0 - n, a.x1 + n, a.y1 + n }; }
static int empty(rect a) { return a.x0 >= a.x1 || a.y0 >= a.y1; }
static int within(rect a, rect b) { return a.x0 >= b.x0 && a.y0 >= b.y0 && a.x1 <= b.x1 && a.y1 <= b.y1; }
static int touch(rect a, rect b) { return a.x0 <= b.x1 && b.x0 <= a.x1 && a.y0 <= b.y1 && b.y0 <= a.y1; }
static int same(rect a, rect b) { return !memcmp(&a, &b, sizeof a); }

static uint32_t g_now, g_frame;                         /* ms, since the start; pictures drawn */

/* ---- what lies in the store ---- */
struct picture { uint32_t at; uint64_t id; uint16_t w, h; uint8_t bpp, hard, black, open; uint32_t restless, changed; int next; };      /* hard: its palette knows full and empty pixels only.  black: a shadow.  open: its parts may be shown.  restless: so often it was written to, one shortly after the other */
enum { PICTURES = 4097, BUCKETS = 8192 };              /* as many as mirror.c has: its number is the place in the list */
static picture g_pic[PICTURES]; static int g_pic_of[BUCKETS];
static struct { m_picture p; uint32_t left, size; uint64_t h; int i; } g_coming;
static uint32_t spot(uint64_t h) { return uint32_t(h >> 40) & (BUCKETS - 1); }
static picture *at_place(uint32_t at) { for (int i = g_pic_of[spot(mix(1, at))]; i; i = g_pic[i].next) if (g_pic[i].at == at) return &g_pic[i]; return NULL; }
static void forget_pictures(void) { memset(g_pic, 0, sizeof g_pic); memset(g_pic_of, 0, sizeof g_pic_of); g_coming.left = 0; }
static void unlink_picture(int n) { for (int *i = &g_pic_of[spot(mix(1, g_pic[n].at))]; *i; i = &g_pic[*i].next) if (*i == n) { *i = g_pic[n].next; break; } }
void fine_picture(const m_picture *p)
{
    if (!p->slot || p->slot >= PICTURES) return;
    picture *k = at_place(p->at);
    if (k != &g_pic[p->slot]) {                          /* the slot had another picture, the place too */
        if (k) unlink_picture(int(k - g_pic)), *k = {};
        k = &g_pic[p->slot];
        if (k->w) unlink_picture(p->slot);
        int &b = g_pic_of[spot(mix(1, p->at))];
        *k = {}; k->at = p->at; k->w = p->w; k->next = b; b = p->slot;
    }
    g_coming.p = *p; g_coming.i = int(k - g_pic); g_coming.size = (p->w * p->h * p->bpp + 3) & ~3u; g_coming.left = g_coming.size + (p->palette ? 1024 : 0);
    g_coming.h = mix(mix(p->bpp, p->w), p->h);
}
void fine_store(uint32_t at, const uint8_t *p, uint32_t bytes)
{
    if (!g_coming.left || at != g_coming.p.at + g_coming.size + (g_coming.p.palette ? 1024 : 0) - g_coming.left || bytes > g_coming.left) return;
    /* The same picture has to give the same number however it is cut into packets, and the bytes that fill up its last four are nobody's */
    const uint32_t begins = g_coming.size + (g_coming.p.palette ? 1024 : 0) - g_coming.left, real = g_coming.p.w * g_coming.p.h * g_coming.p.bpp;
    uint64_t h = g_coming.h;
    for (uint32_t i = 0; i < bytes; i += 4) {
        uint32_t v; memcpy(&v, p + i, 4);
        const uint32_t at_byte = begins + i;
        if (at_byte < g_coming.size && at_byte + 4 > real) v &= (1u << (real - at_byte) * 8) - 1;
        h = (h ^ v) * 0x9e3779b97f4a7c15ull; h ^= h >> 32;
    }
    g_coming.h = h; g_coming.left -= bytes;
    if (g_coming.left) return;
    picture &k = g_pic[g_coming.i];
    if (k.id == h) return;
    if (k.id && k.w == g_coming.p.w && k.h == g_coming.p.h) k.restless = g_now - k.changed < 2000 ? k.restless + 1 : 0;
    else k.restless = 0;
    k.id = h; k.w = g_coming.p.w; k.h = g_coming.p.h; k.bpp = g_coming.p.bpp; k.changed = g_now; k.open = 0; k.hard = 1; k.black = g_coming.p.palette != 0;
    if (g_coming.p.palette) {
        const uint32_t *c = (const uint32_t *)(p + bytes - 1024);
        for (int j = 0; j < 256; j++) { if (c[j] >> 24 && c[j] >> 24 != 255) k.hard = 0; if (c[j] >> 24 && (c[j] & 0xf8f8f8)) k.black = 0; }
    }
}

/* ---- pages: 2,048 x 2,048, in cells of 32 x 32 ---- */
static ID3D11Device *dev; static ID3D11DeviceContext *ctx;
static ID3D11Texture2D *t_pages; static ID3D11ShaderResourceView *v_pages; static ID3D11UnorderedAccessView *u_pages;
enum { MAX_PAGES = 24, OLD_MS = 60000, PIECES = 16384 };
static int g_pages; static uint64_t g_taken[MAX_PAGES][ACROSS]; static uint32_t g_cells, g_in[MAX_PAGES];      /* taken: all, of each page */
enum { FREE, WANTED, WORKING, DONE };
struct piece {
    uint64_t id; rect r, all;                           /* the picture's content with how it is drawn; what lies in the page; what belongs together, as far as the network may look */
    uint32_t at, palette, key, used; uint16_t pitch, page, jobs; uint8_t state, k, kind, bpp, x, y, w, h, on, whole, shadow;      /* at .. key: where it lies in the store.  x .. h: cells.  k: times as large.  whole (a block): nothing was missing around it.  shadow: only its outline is made, 35 times as fast */
    int next, block, score;
};
static piece g_piece[PIECES]; static int g_piece_of[BUCKETS], g_spare; static int g_waiting;
static struct { uint32_t pieces, sheets; double ms, px, here, most; } S;           /* here, most: of this thread, ms */
struct clock_here { LARGE_INTEGER a; clock_here() { QueryPerformanceCounter(&a); } ~clock_here() { LARGE_INTEGER b, f; QueryPerformanceCounter(&b); QueryPerformanceFrequency(&f); const double ms = double(b.QuadPart - a.QuadPart) * 1e3 / f.QuadPart; S.here += ms; if (ms > S.most) S.most = ms; } };

static uint32_t piece_spot(uint64_t id) { return spot(mix(7, id)); }
static void put_cells(piece &p, int on)
{
    const uint64_t m = (p.w == 64 ? ~0ull : (1ull << p.w) - 1) << p.x;
    for (int y = p.y; y < p.y + p.h; y++) { if (on) g_taken[p.page][y] |= m; else g_taken[p.page][y] &= ~m; }
    const int n = on ? p.w * p.h : -(p.w * p.h);
    g_cells += n; g_in[p.page] += n;
}
static void free_piece(int i)
{
    piece &p = g_piece[i];
    if (p.state == WANTED) g_waiting--;
    if (p.w) put_cells(p, 0);
    for (int *k = &g_piece_of[piece_spot(p.id)]; *k; k = &g_piece[*k].next) if (*k == i) { *k = p.next; break; }
    p = {}; p.next = g_spare; g_spare = i;
}
static int place(piece &p)                              /* 1 = it has its cells */
{
    const int w = ((p.r.x1 - p.r.x0) * p.k + CELL - 1) / CELL, h = ((p.r.y1 - p.r.y0) * p.k + CELL - 1) / CELL;
    if (w > ACROSS || h > ACROSS) return 0;
    for (;;) {
        static int first;                               /* where there was room the last time */
        for (int i = 0; i < g_pages; i++) if (const int g = (first + i) % g_pages; g_in[g] + w * h <= ACROSS * ACROSS) for (int y = 0; y + h <= ACROSS; y++) {
            uint64_t taken = 0; int j = 0;
            for (; j < h; j++) { taken |= g_taken[g][y + j]; if (taken == ~0ull) break; }
            if (j < h) { y += j; continue; }
            const uint64_t m = w == 64 ? ~0ull : (1ull << w) - 1;
            for (int x = 0; x + w <= ACROSS; x++) if (!(taken >> x & m)) { first = g; p.page = g; p.x = x; p.y = y; p.w = w; p.h = h; put_cells(p, 1); return 1; }
        }
        int old = 0;                                    /* the one nobody has asked for the longest time; not what was drawn within a minute: people and trees go through their steps, and it would go round for ever */
        for (int i = 1; i < PIECES; i++) if (g_piece[i].state == DONE && (!old || int(g_piece[i].used - g_piece[old].used) < 0)) old = i;
        if (!old || g_now - g_piece[old].used < OLD_MS) return 0;
        free_piece(old);
    }
}
static int new_piece(uint64_t id)                       /* 0 = no room in the list */
{
    static uint32_t full_at;
    if (!g_spare) {
        int old = 0;
        if (full_at && int(g_now - full_at) < 500) return 0;
        for (int i = 1; i < PIECES; i++) if (g_piece[i].state != WORKING && (!old || int(g_piece[i].used - g_piece[old].used) < 0)) old = i;
        if (!old || g_now - g_piece[old].used < OLD_MS / 4) { full_at = g_now | 1; return 0; }
        free_piece(old);
    }
    const int i = g_spare; piece &p = g_piece[i]; int &b = g_piece_of[piece_spot(id)];
    g_spare = p.next;
    p = {}; p.id = id; p.next = b; b = i; p.state = WANTED; p.used = g_now; g_waiting++;
    return i;
}

/* ---- parts ---- */
struct part { uint64_t key, id; rect r; int now, next; uint32_t since, frame, asked; int dx, dy; uint8_t on, settled, want; };      /* now: the piece that is shown, next: a better one that is wanted.  since: when it was seen first.  want: so many times as large */
enum { PARTS = 32768 };
static part g_part[PARTS]; static int g_parts;
static int g_used[4096], g_useds, g_new[2048], g_news;  /* the parts of this frame; those among them that have no piece */
enum { SHOWN = 16384, NEAR_BY = 8, ASKED = 8 };
static int g_shown_n, g_blocks_busy;                    /* so many entries; a block of the ground may have to be drawn again */
static struct { int part; rect r; uint32_t frame, asked; int times, covered, last; } g_shown[SHOWN];         /* parts on the screen that were not drawn as they will be; -1 = none.  covered: pixels of r that this picture has drawn.  last: so often asked for since it could be drawn in its last form */
static int still(int i, uint64_t id, rect r) { return i && g_piece[i].id == id && g_piece[i].state != FREE && within(r, g_piece[i].r); }      /* its place in the list may have gone to another */
static int alive(int i, uint64_t id, rect r) { return still(i, id, r) && g_piece[i].state == DONE; }

static void again(rect r)                               /* the game shall draw this part of the screen once more */
{
    r = meet(r, { 0, 0, CELLS_ACROSS * 32 * CELL_SIZE, CELLS_DOWN * CELL_SIZE });
    if (empty(r)) return;
    for (int y = r.y0 / CELL_SIZE; y <= (r.y1 - 1) / CELL_SIZE; y++) for (int x = r.x0 / CELL_SIZE; x <= (r.x1 - 1) / CELL_SIZE; x++)
        if (!(fine_cells[y][x >> 5] >> (x & 31) & 1)) InterlockedOr((volatile LONG *)&fine_cells[y][x >> 5], 1l << (x & 31));
}
static int area(rect r) { return empty(r) ? 0 : (r.x1 - r.x0) * (r.y1 - r.y0); }
/* r: what has just been drawn of `place`, which is where all of it lies; the library cuts a call into strips, one for each dirty rectangle.  final: this needs no more */
static void shown(int part, rect r, rect place, int final)
{
    const uint32_t h = uint32_t(mix(part, uint64_t(uint32_t(place.x0)) << 32 | uint32_t(place.y0)) >> 24); int to = -1;
    for (int j = 0; j < NEAR_BY; j++) {
        auto &s = g_shown[(h + j) % SHOWN];
        if (s.part == part && s.r.x0 == place.x0 && s.r.y0 == place.y0) {
            if (s.frame != g_frame) s.covered = 0;
            s.covered += area(r); s.frame = g_frame; s.times = 0;
            if (!final) s.last = 0;
            if (final && s.covered >= area(s.r)) s.part = -1, g_shown_n--;
            return;
        }
        /* a free place, else that of the newest: what moves comes again, what stands still does not */
        const int free_ = s.part < 0, old = to < 0 ? 1 : g_shown[to].part < 0 ? 0 : free_ || int(s.frame - g_shown[to].frame) > 0;
        if (old) to = int((h + j) % SHOWN);
    }
    if (final) return;                                  /* also of a strip: what the screen has of the rest was final too, or the rest would stand in the list */
    auto &s = g_shown[to]; g_shown_n += s.part < 0; s.part = part; s.r = place; s.frame = g_frame; s.times = 0; s.asked = 0; s.last = 0; s.covered = area(r);
}
static uint32_t weight(uint32_t since) { const float t = float(g_now - since) / FADE_MS; return t >= 1 ? 256 : uint32_t(256 * t * t * (3 - 2 * t)); }
static int g_mid_x, g_mid_y;                            /* of the view */
static int score(rect r)                                /* the largest first, and those in the middle of the view */
{
    const float dx = float((r.x0 + r.x1) / 2 - g_mid_x) / (g_mid_x + 1), dy = float((r.y0 + r.y1) / 2 - g_mid_y) / (g_mid_y + 1), far_off = sqrtf(dx * dx + dy * dy);
    return int(float(r.x1 - r.x0) * (r.y1 - r.y0) * (far_off > 1 ? 0.5f : 1 - far_off / 2));
}
static int wanted_k(int scale) { return scale > 2 ? 4 : 2; }
static int find_piece(uint64_t id, rect r, int k)       /* one that has all of this, finished if there is one */
{
    int best = 0;
    for (int i = g_piece_of[piece_spot(id)]; i; i = g_piece[i].next) {
        const piece &p = g_piece[i];
        if (p.id == id && p.k >= k && within(r, p.r) && (!best || p.state > g_piece[best].state)) best = i;
    }
    return best;
}
static void source(piece &p, const m_call *c, const picture *k, int kind) { p.at = c->src; p.palette = c->palette; p.key = c->key & 0xffffff; p.pitch = k->w; p.bpp = k->bpp; p.kind = kind; p.shadow = kind == BLEND && k->black && k->hard; }
static int part_of(uint64_t key)                        /* its place in the list; new: key 0 */
{
    uint32_t i = uint32_t(key >> 20) % PARTS;
    while (g_part[i].key && g_part[i].key != key) i = (i + 1) % PARTS;
    return i;
}
static void out(fine_op *o, const piece *p, uint32_t w, rect bounds)
{
    o->fine[0] = 1; o->fine[1] = o->fine[2] = o->fine[3] = 0;
    if (p && w) { o->fine[0] |= w << 8; o->fine[1] = p->page | uint32_t(p->k) << 16; o->fine[2] = uint32_t(p->x * CELL) | uint32_t(p->y * CELL) << 16; bounds = p->r; }
    o->bounds[0] = bounds.x0; o->bounds[1] = bounds.y0; o->bounds[2] = bounds.x1; o->bounds[3] = bounds.y1;
}
/* r: of the picture; all: how far it goes on; seen: the pixels on the target */
static void one(const m_call *c, picture *k, int kind, rect r, rect all, int fixed, int scale, int on_screen, rect seen, fine_op *o)
{
    const uint64_t id = mix(mix(k->id, kind), kind == KEY ? c->key & 0xffffff : 0), key = mix(mix(id, uint64_t(uint32_t(r.x0)) << 32 | uint32_t(r.y0)), uint64_t(uint32_t(r.x1)) << 32 | uint32_t(r.y1)) | 1;
    const int i = part_of(key), want = kind == BLEND && k->black ? 2 : wanted_k(scale); part &q = g_part[i];
    o->x0 = seen.x0; o->y0 = seen.y0; o->x1 = seen.x1; o->y1 = seen.y1;
    if (!q.key) {
        if (g_parts > PARTS * 3 / 4) { out(o, NULL, 0, all); return; }                          /* fine_frame makes room */
        q = {}; q.key = key; q.id = id; q.r = r; q.since = g_now; g_parts++;
        q.now = find_piece(id, r, want);
        if (alive(q.now, id, r)) q.since = g_now - FADE_MS; else q.next = q.now, q.now = 0;
    }
    const int dx = c->dx - c->sx, dy = c->dy - c->sy;
    if (q.frame != g_frame) { q.frame = g_frame; q.on = 0; if (g_useds < 4096) g_used[g_useds++] = i; }
    else if (dy == q.dy && abs(dx - q.dx) == r.x1 - r.x0) q.on |= 1;
    else if (dx == q.dx && abs(dy - q.dy) == r.y1 - r.y0) q.on |= 2;
    q.dx = dx; q.dy = dy; q.asked = g_now; q.want = want;
    if (!alive(q.now, id, r)) q.now = 0;
    if (!still(q.next, id, r)) q.next = 0;
    if (q.next && g_piece[q.next].state == DONE && k->open) { if (!q.now) q.since = g_now; else g_piece[q.now].used = g_now - OLD_MS; q.now = q.next; q.next = 0; }       /* the smaller one may go */
    if (!q.next && (!q.now || g_piece[q.now].k < want)) {
        q.next = find_piece(id, r, want);
        if (!q.next && fixed) {
            q.next = new_piece(id);
            if (q.next) { piece &p = g_piece[q.next]; p.r = r; p.all = all; p.k = want; }
        }
        if (!q.next && g_news < 2048) g_new[g_news++] = i;
    }
    for (int j : { q.now, q.next }) if (j) { piece &p = g_piece[j]; p.used = g_now; if (p.state == WANTED) source(p, c, k, kind), p.score = high(p.score, score(seen)); }
    const uint32_t w = q.now ? weight(q.since) : 0;
    out(o, q.now ? &g_piece[q.now] : NULL, w, all);
    q.settled = w == 256;
    if (on_screen) shown(i, seen, meet({ r.x0 + dx, r.y0 + dy, r.x1 + dx, r.y1 + dy }, { 0, 0, c->dst_w, c->dst_h }), w == 256 && !q.next);
}
/* Pictures with the steps of people and animals, one below or beside the other: they are cut in sixteens and long, a house is a multiple of 17 wide */
static int steps(const picture &k) { const int most = high(k.w, k.h); return most >= 1024 || (most >= 256 && k.w % 16 == 0 && k.h % 32 == 0); }
int fine_call(const m_call *c, int kind, int scale, int on_screen, int x0, int y0, int x1, int y1, fine_op *to, int room)
{
    picture *k = at_place(c->src);
    g_mid_x = c->dst_w / 2; g_mid_y = c->dst_h / 2;
    const int stretched = c->entry >= E_STRETCH;
    if (!k || !k->id || c->sx < 0 || c->sy < 0 || c->sx + c->sw > k->w || c->sy + c->sh > k->h || x0 >= x1 || y0 >= y1) return 0;
    const rect r = { c->sx, c->sy, c->sx + c->sw, c->sy + c->sh }, seen = { x0, y0, x1, y1 };
    const int curve = kind == OTHER || stretched || k->restless > 3 || (kind == BLEND && k->bpp == 1 && !k->hard) || (c->odd & NEAR_ONE && c->w <= PEOPLE && c->h <= PEOPLE && steps(*k));
    /* smoke, light, fog; pictures that are written pixel by pixel; people where nobody could see it (NEAR_ONE; with all their steps they are nine tenths of the pieces): the cubic curve is all they get */
    if (curve || c->w < 3 || c->h < 3) { to->x0 = x0; to->y0 = y0; to->x1 = x1; to->y1 = y1; out(to, NULL, 0, r); if (stretched) to->fine[0] |= 2; return 1; }
    if (c->w <= MOST && c->h <= MOST) { one(c, k, kind, r, r, 0, scale, on_screen, seen, to); return 1; }
    /* a large one, the sea map or a room: in squares of the picture's own, each with a pixel more around it */
    const rect all = k->h > c->h && k->h % c->h == 0 ? r : rect{ 0, 0, k->w, k->h }; int n = 0;
    const int dx = c->dx - c->sx, dy = c->dy - c->sy;
    for (int y = (y0 - dy) / GRID; y * GRID < y1 - dy; y++) for (int x = (x0 - dx) / GRID; x * GRID < x1 - dx; x++) {
        if (n == room) return n;
        const rect g = { x * GRID, y * GRID, (x + 1) * GRID, (y + 1) * GRID }, s = meet(seen, { g.x0 + dx, g.y0 + dy, g.x1 + dx, g.y1 + dy });
        if (!empty(s)) one(c, k, kind, meet(wider(g, 1), all), all, 1, scale, on_screen, s, &to[n++]);
    }
    return n;
}
/* the new parts of this frame: with what they touch, in the picture and on the screen, they become pieces */
static void group(void)
{
    for (int n = 0; n < g_news; n++) {
        part &q = g_part[g_new[n]];
        if (q.next || !q.key) continue;
        rect r = q.r; int on = q.on, alone = 1;
        for (int more = 1; more; ) {
            more = 0;
            for (int j = 0; j < g_useds; j++) {
                const part &o = g_part[g_used[j]];
                if (o.id != q.id || o.dx != q.dx || o.dy != q.dy || within(o.r, r) || !touch(o.r, r)) continue;
                const rect u = both(r, o.r);
                if (u.x1 - u.x0 > MOST || u.y1 - u.y0 > MOST) continue;
                r = u; more = 1; alone = 0;
            }
        }
        int i = 0;
        for (int j = g_piece_of[piece_spot(q.id)]; j; j = g_piece[j].next) if (g_piece[j].id == q.id && same(g_piece[j].r, r) && g_piece[j].k >= q.want) i = j;
        if (!i && !(i = new_piece(q.id))) return;
        piece &p = g_piece[i];
        if (p.state == WANTED) p.r = p.all = r, p.on = alone ? on : 0, p.k = q.want;
        for (int j = 0; j < g_useds; j++) { part &o = g_part[g_used[j]]; if (o.id == q.id && !o.next && within(o.r, r)) o.next = i; }
        q.next = i;
    }
    g_news = 0;
}

/* ---- the town's ground ---- */
struct block { uint64_t key; int now, next; uint32_t since, used; rect have; uint8_t whole, stale, spoilt; rect on; int from_x, from_y, drawn, covered, times; uint32_t frame, asked; };                 /* have: the part of the map it was made from; whole: all that the network could see was there; spoilt: what is being worked on is out of date already.
                                                           on: where it is on the screen, drawn with the piece `drawn`; from: where the map begins there; covered: pixels of `on` that this picture has drawn */
struct tile { uint64_t key, was[4], is[4]; uint32_t frame, changed; uint8_t n_was, n_is, times, moves; };             /* what was drawn at a place of the map */
enum { BLOCKS = 4096, TILES = 65536 };
static block g_block[BLOCKS]; static int g_blocks; static tile *g_tile; static int g_tiles;
static m_ground g_ground; static uint64_t g_town; static uint32_t g_moved;
static int down(int a, int b) { return a >= 0 ? a / b : -((b - 1 - a) / b); }
static rect there(void) { return { g_ground.left, g_ground.top, g_ground.left + g_ground.w, g_ground.top + g_ground.h }; }
static rect square(int x, int y) { return { x * BLOCK, y * BLOCK, (x + 1) * BLOCK, (y + 1) * BLOCK }; }
void fine_ground(const m_ground *g)
{
    if (g->left != g_ground.left || g->top != g_ground.top || g->town != g_ground.town) g_moved = g_now;
    g_ground = *g; g_town = mix(99, g->town);
}
static block *block_at(int x, int y, int make)
{
    const uint64_t key = mix(g_town, uint64_t(uint32_t(x)) << 32 | uint32_t(y)) | 1;
    uint32_t i = uint32_t(key >> 20) % BLOCKS;
    while (g_block[i].key && g_block[i].key != key) i = (i + 1) % BLOCKS;
    if (g_block[i].key) return &g_block[i];
    if (!make || g_blocks > BLOCKS / 2) return NULL;
    g_blocks++; g_block[i] = {}; g_block[i].key = key; g_block[i].since = g_now;
    return &g_block[i];
}
static void changed_ground(rect r)                      /* on the map.  What shows it is out of date; what only sees it from beside is made again, no hurry */
{
    const rect wide = wider(r, SEES);
    for (int y = down(wide.y0, BLOCK); y * BLOCK < wide.y1; y++) for (int x = down(wide.x0, BLOCK); x * BLOCK < wide.x1; x++) {
        block *b = block_at(x, y, 0);
        if (!b) continue;
        if (b->next && b->next < PIECES && g_piece[b->next].id == b->key && g_piece[b->next].state != WANTED) b->spoilt = 1;        /* WANTED: it is read later */
        if (empty(meet(r, wider(b->have, SEES)))) continue;
        if (!empty(meet(r, b->have))) b->now = 0, b->have = {};
        b->stale = 1;
    }
}
int fine_tile(const m_call *c)                          /* 1 = one that moves (surf), else 255 */
{
    if (c->entry >= E_STRETCH || c->from != FROM_STORE || !g_tile) return 255;
    const picture *k = at_place(c->src);
    if (!k) return 255;
    int x = c->dx + g_ground.map_x - g_ground.left, y = c->dy + g_ground.map_y - g_ground.top;
    x += g_ground.left + (x < -c->w ? g_ground.w : 0); y += g_ground.top + (y < -c->h ? g_ground.h : 0);                    /* the buffer goes round; what begins before the first pixel is drawn a second time a whole buffer further */
    const uint64_t key = mix(g_town, uint64_t(uint32_t(x)) << 32 | uint32_t(y)) | 1, what = mix(mix(k->id, uint64_t(c->sx) << 32 | uint32_t(c->sy)), uint64_t(c->w) << 32 | c->h << 8 | c->entry);
    uint32_t i = uint32_t(key >> 20) % TILES;
    while (g_tile[i].key && g_tile[i].key != key) i = (i + 1) % TILES;
    tile &t = g_tile[i];
    if (!t.key) { if (g_tiles > TILES * 3 / 4) return 255; g_tiles++; t = {}; t.key = key; t.frame = g_frame; }
    if (t.frame != g_frame) { memcpy(t.was, t.is, sizeof t.was); t.n_was = t.n_is; t.n_is = 0; t.frame = g_frame; }
    for (int j = 0; j < t.n_is; j++) if (t.is[j] == what) return t.moves ? 1 : 255;
    if (t.n_is < 4) t.is[t.n_is++] = what;
    for (int j = 0; j < t.n_was; j++) if (t.was[j] == what) return t.moves ? 1 : 255;
    if (t.n_was) {
        t.times = g_now - t.changed < 10000 ? low(t.times + 1, 200) : 0; t.changed = g_now;
        if (t.times >= 3) t.moves = 1;
    }
    if (!t.moves) changed_ground({ x, y, x + c->w, y + c->h });
    return t.moves ? 1 : 255;
}
int fine_ground_copy(int sx, int sy, int x0, int y0, int x1, int y1, int scale, int on_screen, fine_op *to, int room)     /* sx, sy: of the buffer, for x0, y0 */
{
    int mx = sx + g_ground.map_x, my = sy + g_ground.map_y, n = 0; const int want = wanted_k(scale);
    while (mx < g_ground.left) mx += g_ground.w;
    while (mx >= g_ground.left + g_ground.w) mx -= g_ground.w;
    while (my < g_ground.top) my += g_ground.h;
    while (my >= g_ground.top + g_ground.h) my -= g_ground.h;
    const rect seen = { mx, my, mx + x1 - x0, my + y1 - y0 };            /* on the map */
    for (int y = down(my, BLOCK); y * BLOCK < seen.y1; y++) for (int x = down(mx, BLOCK); x * BLOCK < seen.x1; x++) {
        if (n == room) return n;
        const rect q = square(x, y), s = meet(q, seen); block *b = block_at(x, y, 1);
        fine_op *o = &to[n++];
        o->x0 = x0 + s.x0 - mx; o->y0 = y0 + s.y0 - my; o->x1 = x0 + s.x1 - mx; o->y1 = y0 + s.y1 - my;
        out(o, NULL, 0, q);
        if (!b) continue;
        b->used = g_now;
        const uint64_t id = b->key;
        if (!alive(b->now, id, q)) b->now = 0;
        if (!still(b->next, id, q)) b->next = 0;
        if (b->next && g_piece[b->next].state == DONE && b->spoilt) free_piece(b->next), b->next = 0;
        if (!b->next) b->spoilt = 0;
        if (b->next && g_piece[b->next].state == DONE) {
            piece &p = g_piece[b->next];
            if (!b->now) b->since = g_now;
            if (b->now) g_piece[b->now].used = g_now - OLD_MS;
            b->now = b->next; b->next = 0; b->have = meet(q, p.all); b->whole = p.whole;
        }
        const int fits = b->now && within(s, b->have), complete = within(q, there());
        if (!b->next && (!fits || b->stale || g_piece[b->now].k < want || (!b->whole && within(wider(q, SEES), there()))) && (complete || g_now - g_moved > AT_REST_MS)) {
            b->next = new_piece(id);
            if (b->next) { piece &p = g_piece[b->next]; p.r = wider(q, 1); p.k = want; p.kind = COPY; p.block = int(b - g_block) + 1; b->stale = 0; }
        }
        for (int j : { b->now, b->next }) if (j) { piece &p = g_piece[j]; p.used = g_now; if (p.state == WANTED) p.score = score({ x0 + s.x0 - mx, y0 + s.y0 - my, x0 + s.x1 - mx, y0 + s.y1 - my }) * (fits ? 1 : 4); }        /* the ground first */
        /* fine where it is known, the curve beside that: at most two strips more at the edges of the view while it moves */
        const uint32_t w = b->now ? weight(b->since) : 0; const rect k = b->now ? meet(s, b->have) : rect{ 0, 0, 0, 0 };
        rect strip[3]; int strips = 0; const int good = w && !empty(k) && n + 2 <= room;
        if (!good) strip[strips++] = s;
        else {
            strip[strips++] = k;
            if (k.x0 > s.x0 || k.x1 < s.x1) strip[strips++] = k.x0 > s.x0 ? rect{ s.x0, s.y0, k.x0, s.y1 } : rect{ k.x1, s.y0, s.x1, s.y1 };
            if (k.y0 > s.y0 || k.y1 < s.y1) strip[strips++] = k.y0 > s.y0 ? rect{ k.x0, s.y0, k.x1, k.y0 } : rect{ k.x0, k.y1, k.x1, s.y1 };
        }
        n--;
        for (int i = 0; i < strips; i++) {
            o = &to[n++];
            out(o, !i && good ? &g_piece[b->now] : NULL, w, q);
            o->x0 = x0 + strip[i].x0 - mx; o->y0 = y0 + strip[i].y0 - my; o->x1 = x0 + strip[i].x1 - mx; o->y1 = y0 + strip[i].y1 - my;
            /* where the block begins, in the buffer's pixels as they are counted in this call */
            o->bounds[0] = q.x0 - 1 - mx + sx; o->bounds[1] = q.y0 - 1 - my + sy; o->bounds[2] = o->bounds[0] + BLOCK + 2; o->bounds[3] = o->bounds[1] + BLOCK + 2;
        }
        if (on_screen) {
            const rect at = { x0 + s.x0 - mx, y0 + s.y0 - my, x0 + s.x1 - mx, y0 + s.y1 - my };
            if (b->from_x != x0 - mx || b->from_y != y0 - my || empty(b->on)) b->on = at, b->from_x = x0 - mx, b->from_y = y0 - my, b->drawn = w == 256 ? b->now : -1, b->covered = 0;
            b->on = both(b->on, at);
            if (b->frame != g_frame) b->covered = 0, b->frame = g_frame;
            b->covered += area(at);
            if (b->covered >= area(b->on)) b->drawn = w == 256 ? b->now : -1, b->times = 0;
            if (b->now && b->drawn != b->now) g_blocks_busy = 1;
        }
    }
    return n;
}

/* ---- the end of a picture ---- */
void fine_frame(void)
{
    const clock_here measured;
    static uint32_t start;
    if (!start) start = GetTickCount() - 1000;
    group();
    g_frame++; g_useds = 0; g_now = GetTickCount() - start;
    if (g_parts > PARTS * 3 / 4) { memset(g_part, 0, sizeof g_part); g_parts = 0; memset(g_shown, 0xff, sizeof g_shown), g_shown_n = 0; }       /* the pieces stay and are found again */
    if (g_tiles > TILES * 3 / 4 && g_tile) memset(g_tile, 0, TILES * sizeof *g_tile), g_tiles = 0;
    if (g_blocks > BLOCKS / 2) memset(g_block, 0, sizeof g_block), g_blocks = 0, memset(g_shown, 0xff, sizeof g_shown), g_shown_n = 0;
    /* what is on the screen and has something finer by now, or is being mixed */
    static uint32_t last;
    if (g_now - last < 15) return;
    last = g_now;
    /* It is asked for until it is drawn as it should be.  Where nobody draws it any more (it has moved, the window is closed) not without end */
    if (g_shown_n) for (auto &s : g_shown) {
        if (s.part < 0) continue;
        const part &q = g_part[s.part];
        const picture *k = q.key && q.next && g_piece[q.next].id == q.id && g_piece[q.next].state == DONE ? at_place(g_piece[q.next].at) : NULL;
        if (!(k && k->open) && !(q.now && !q.next)) continue;             /* there, or being mixed, or drawn before that was over */
        if (g_now - s.asked < (s.times > 2 ? 200u : 15u)) continue;
        s.asked = g_now;
        /* Three times in its last form, and all of it that can be seen has been drawn: what lies below the panel or the bar at the top never is.  It was asked for without end until 2026-12-25,
         * and what was drawn again for it in strips stood in the list as well: three times the calls, for as long as a town was shown */
        const int last = q.now && !q.next && weight(q.since) == 256 && ++s.last > 3;
        if (last || ++s.times > ASKED) s.part = -1, g_shown_n--; else again(s.r);
    }
    if (g_blocks_busy) g_blocks_busy = 0; else return;
    for (auto &b : g_block) {
        if (!b.key || empty(b.on) || b.times > ASKED) continue;
        if (!(b.next && g_piece[b.next].id == b.key && g_piece[b.next].state == DONE) && !(b.now && b.drawn != b.now)) continue;
        g_blocks_busy = 1;
        if (g_now - b.asked < (b.times > 2 ? 200u : 15u)) continue;
        b.asked = g_now; b.times++;
        again(b.on);
    }
}

/* ---- the card's work ---- */
struct numbers { int32_t window[4], piece[4], from[2]; uint32_t kind, fetch, place, pitch, palette, key; int32_t ring[2], origin[2], to[4], part[4]; uint32_t goes_on, outline, shadow, none; };     /* cbuffer J of fine.hlsl */
struct tex { ID3D11Texture2D *t; ID3D11ShaderResourceView *s; ID3D11UnorderedAccessView *u; };
struct layer { ID3D11ComputeShader *cs; ID3D11Buffer *b[2]; int in, last; };                                     /* a dispatch of a network: its weights; last: the next one reads what this one wrote */
static tex g_colour[2], g_cover, g_feature[2], g_edge, g_drift[2]; static ID3D11ShaderResourceView *v_cover[2]; static ID3D11UnorderedAccessView *u_edge[2];
static ID3D11ComputeShader *cs_cut, *cs_spread, *cs_settle, *cs_blur, *cs_finish, *cs_net[5]; static ID3D11Buffer *b_numbers;
enum { LAYERS = 200, WINDOWS = 96, STEPS = 512 };
static layer g_net[LAYERS], g_edges[LAYERS]; static int g_nets, g_edge_n;
struct step { ID3D11ComputeShader *cs; ID3D11ShaderResourceView *t[6]; ID3D11UnorderedAccessView *u[4]; const layer *l; int numbers, x, y; float cost; };      /* cost: pixels times groups of channels read */
static step g_step[STEPS]; static numbers g_numbers[WINDOWS * 2 + 24]; static int g_steps, g_at, g_nn;
static struct { int piece; } g_window[WINDOWS]; static int g_windows; static float g_sheet_px, g_sheet_cost;
static int g_open;

static float half(uint16_t h) { const int e = h >> 10 & 31, m = h & 1023; const float v = e ? ldexpf(float(1024 + m), e - 25) : ldexpf(float(m), -24); return h & 0x8000 ? -v : v; }
static int make(tex &x, int w, int h, int n, DXGI_FORMAT f)
{
    const D3D11_TEXTURE2D_DESC d = { UINT(w), UINT(h), 1, UINT(n), f, { 1, 0 }, D3D11_USAGE_DEFAULT, UINT(D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_UNORDERED_ACCESS), 0, 0 };
    D3D11_SHADER_RESOURCE_VIEW_DESC s = {}; s.Format = f; s.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2DARRAY; s.Texture2DArray.MipLevels = 1; s.Texture2DArray.ArraySize = n;
    D3D11_UNORDERED_ACCESS_VIEW_DESC u = {}; u.Format = f; u.ViewDimension = D3D11_UAV_DIMENSION_TEXTURE2DARRAY; u.Texture2DArray.ArraySize = n;
    return SUCCEEDED(dev->CreateTexture2D(&d, NULL, &x.t)) && SUCCEEDED(dev->CreateShaderResourceView(x.t, &s, &x.s)) && SUCCEEDED(dev->CreateUnorderedAccessView(x.t, &u, &x.u));
}
static void drop(tex &x) { drop(x.s); drop(x.u); drop(x.t); }
static ID3D11Buffer *constants(const float *v, uint32_t n)
{
    const D3D11_BUFFER_DESC d = { (n * 4 + 15) & ~15u, D3D11_USAGE_IMMUTABLE, D3D11_BIND_CONSTANT_BUFFER, 0, 0, 0 }; const D3D11_SUBRESOURCE_DATA s = { v, 0, 0 };
    ID3D11Buffer *b = NULL;
    return SUCCEEDED(dev->CreateBuffer(&d, &s, &b)) ? b : NULL;
}
/* The weights as loader/tools/pictures/export.py writes them: features, layers, factor; then layer by layer for each group of 4 outputs, each of the 9 places, each group of 4 inputs 4 x 4 numbers, the bias, the slopes */
/* openmare\pictures.dat: both networks one behind the other (loader/display/weights).  A file and not in the DLL, because the player's zip has the DLL twice (core/winmm.c) */
static const uint8_t *read_net(const uint8_t *file, const uint8_t *end, layer *to, int &count)       /* -> behind it; NULL: it is not what it should be */
{
    if (!file || end - file < 16) return NULL;
    const uint32_t *head = (const uint32_t *)file; const int f = head[0], layers = head[1], k = head[2]; const uint16_t *p = (const uint16_t *)(head + 4);
    static float w[4 * 9 * 16 * 16], b[36];
    count = 0;
    for (int l = 0; l < layers + 2; l++) {
        const int last = l == layers + 1, in = l ? f / 4 : 1, outs = last ? ((f > 16 ? 3 : 1) * k * k + 3) / 4 : f / 4;
        const uint16_t *bias = p + outs * 9 * in * 16, *slope = bias + outs * 4;
        if ((const uint8_t *)(slope + (last ? 0 : outs * 4)) > end || outs % 4 || count + outs / 4 > LAYERS || (in != 1 && in != 4 && in != 16)) return NULL;
        for (int o = 0; o < outs; o += 4) {
            const int n = 4 * 9 * in * 16;
            for (int i = 0; i < n; i++) w[i] = half(p[o * 9 * in * 16 + i]);
            memset(b, 0, sizeof b);
            for (int i = 0; i < 16; i++) b[i] = half(bias[o * 4 + i]), b[16 + i] = last ? 0 : half(slope[o * 4 + i]);
            memcpy(&b[32], &o, 4);
            layer &a = to[count++];
            a.cs = cs_net[in == 1 ? 0 : in == 4 ? 1 + last : 3 + last]; a.in = in; a.last = o + 4 >= outs;
            if (!(a.b[0] = constants(w, n)) || !(a.b[1] = constants(b, 36))) return NULL;
        }
        p = last ? slope : slope + outs * 4;
    }
    return (const uint8_t *)p;
}

/* ---- how long it takes ---- */
enum { TIMES = 6 };
static struct { ID3D11Query *whole, *from, *to; float cost; int busy; } g_time[TIMES]; static int g_next_time;
static float g_rate;                                    /* ns for one of the cost; 0 = not known yet */
static double g_ms, g_px; static int g_measured, g_fixed, g_lost, g_too_slow;        /* g_fixed: a test: so many ms after each picture, on a card that is too slow for the player */
static void times(void)
{
    for (auto &t : g_time) {
        D3D11_QUERY_DATA_TIMESTAMP_DISJOINT d; UINT64 a, b;
        if (!t.busy || ctx->GetData(t.whole, &d, sizeof d, D3D11_ASYNC_GETDATA_DONOTFLUSH) != S_OK || ctx->GetData(t.from, &a, 8, D3D11_ASYNC_GETDATA_DONOTFLUSH) != S_OK || ctx->GetData(t.to, &b, 8, D3D11_ASYNC_GETDATA_DONOTFLUSH) != S_OK) continue;
        t.busy = 0;
        if (d.Disjoint || !d.Frequency || b <= a) { g_lost = 1; continue; }
        const double ns = double(b - a) * 1e9 / d.Frequency; const float r = float(ns / t.cost);
        S.ms += ns / 1e6; g_ms += ns / 1e6;
        g_rate = g_measured++ < 3 ? (g_rate ? low(int(g_rate * 1e4f), int(r * 1e4f)) / 1e4f : r) : g_rate + (r - g_rate) * 0.1f;
    }
}

const char *fine_open(ID3D11Device *d, ID3D11DeviceContext *c)
{
    dev = d; ctx = c; g_open = 0; g_fixed = om_get_int("dev", "pictures-ms", 0); fine_off = g_too_slow;
    const struct { const void *code; size_t n; ID3D11ComputeShader **to; } cs[] = { { cut_code, sizeof cut_code, &cs_cut }, { spread_code, sizeof spread_code, &cs_spread }, { settle_code, sizeof settle_code, &cs_settle }, { blur_code, sizeof blur_code, &cs_blur },
        { finish_code, sizeof finish_code, &cs_finish }, { net1_code, sizeof net1_code, &cs_net[0] }, { net4_code, sizeof net4_code, &cs_net[1] }, { net4_last_code, sizeof net4_last_code, &cs_net[2] }, { net16_code, sizeof net16_code, &cs_net[3] }, { net16_last_code, sizeof net16_last_code, &cs_net[4] } };
    for (auto &s : cs) if (FAILED(d->CreateComputeShader(s.code, s.n, NULL, s.to))) return "the shaders are not taken";
    const DXGI_FORMAT f = DXGI_FORMAT_R16G16B16A16_FLOAT;
    if (!make(g_colour[0], SHEET, SHEET, 1, f) || !make(g_colour[1], SHEET, SHEET, 1, f) || !make(g_cover, SHEET, SHEET, 2, f) || !make(g_feature[0], SHEET, SHEET, 16, f) || !make(g_feature[1], SHEET, SHEET, 16, f) ||
        !make(g_edge, SHEET, SHEET, 8, f) || !make(g_drift[0], SHEET, SHEET, 1, f) || !make(g_drift[1], SHEET, SHEET, 1, f)) return "no room for the sheets";
    for (int i = 0; i < 2; i++) {
        D3D11_SHADER_RESOURCE_VIEW_DESC s = {}; s.Format = f; s.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2DARRAY; s.Texture2DArray.MipLevels = 1; s.Texture2DArray.FirstArraySlice = i; s.Texture2DArray.ArraySize = 1;
        D3D11_UNORDERED_ACCESS_VIEW_DESC u = {}; u.Format = f; u.ViewDimension = D3D11_UAV_DIMENSION_TEXTURE2DARRAY; u.Texture2DArray.FirstArraySlice = 4 * i; u.Texture2DArray.ArraySize = 4;
        if (FAILED(d->CreateShaderResourceView(g_cover.t, &s, &v_cover[i])) || FAILED(d->CreateUnorderedAccessView(g_edge.t, &u, &u_edge[i]))) return "no views of the sheets";
    }
    const D3D11_BUFFER_DESC b = { sizeof(numbers), D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER, 0, 0, 0 };
    if (FAILED(d->CreateBuffer(&b, NULL, &b_numbers))) return "no room for the numbers";
    HANDLE f1 = CreateFileW(om_path(L"pictures.dat"), GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL); DWORD n = f1 == INVALID_HANDLE_VALUE ? 0 : GetFileSize(f1, NULL), got = 0;
    uint8_t *w = n && n < 16u << 20 ? (uint8_t *)malloc(n) : NULL;
    if (w && (!ReadFile(f1, w, n, &got, NULL) || got != n)) got = 0;
    if (f1 != INVALID_HANDLE_VALUE) CloseHandle(f1);
    const int read = got && read_net(read_net(w, w + got, g_net, g_nets), w + got, g_edges, g_edge_n) == w + got;
    free(w);
    if (!read) return n ? "openmare\\pictures.dat cannot be read" : "openmare\\pictures.dat is not there";
    const D3D11_QUERY_DESC q[2] = { { D3D11_QUERY_TIMESTAMP_DISJOINT, 0 }, { D3D11_QUERY_TIMESTAMP, 0 } };
    for (auto &t : g_time) if (FAILED(d->CreateQuery(&q[0], &t.whole)) || FAILED(d->CreateQuery(&q[1], &t.from)) || FAILED(d->CreateQuery(&q[1], &t.to))) return "it cannot tell the time";
    /* 384 MB of pages where Windows gives a program 6 GB of the card, 256 MB with 3, else 128.  (The adapter's description ends at 4 GB in a program of 32 bits.) */
    IDXGIDevice *x = NULL; IDXGIAdapter *a = NULL; IDXGIAdapter3 *a3 = NULL; DXGI_ADAPTER_DESC ad = {}; DXGI_QUERY_VIDEO_MEMORY_INFO vm = {};
    if (SUCCEEDED(d->QueryInterface(__uuidof(IDXGIDevice), (void **)&x)) && SUCCEEDED(x->GetAdapter(&a))) a->GetDesc(&ad);
    if (a && SUCCEEDED(a->QueryInterface(__uuidof(IDXGIAdapter3), (void **)&a3))) a3->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &vm);
    drop(a3); drop(a); drop(x);
    const uint64_t gb = 1ull << 30, there_is = ad.DedicatedVideoMemory < 1u << 30 ? 0 : vm.Budget ? vm.Budget : ad.DedicatedVideoMemory;       /* 0: a card without memory of its own */
    tex p = {};
    for (g_pages = there_is >= 6 * gb ? 24 : there_is >= 3 * gb ? 16 : 8; g_pages >= 4 && !make(p, PAGE, PAGE, g_pages, DXGI_FORMAT_R8G8B8A8_UNORM); g_pages /= 2) drop(p);
    if (g_pages < 4) return "no room for the pictures";
    t_pages = p.t; v_pages = p.s; u_pages = p.u;
    if (!g_tile) g_tile = (tile *)VirtualAlloc(NULL, TILES * sizeof *g_tile, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    else memset(g_tile, 0, TILES * sizeof *g_tile);
    if (!g_tile) return "no memory";
    memset(g_taken, 0, sizeof g_taken); memset(g_piece, 0, sizeof g_piece); memset(g_piece_of, 0, sizeof g_piece_of); memset(g_part, 0, sizeof g_part); memset(g_block, 0, sizeof g_block); memset(g_shown, 0xff, sizeof g_shown), g_shown_n = 0;
    for (int i = 1; i < PIECES; i++) g_piece[i].next = i + 1 < PIECES ? i + 1 : 0;
    g_spare = 1; g_cells = 0; memset(g_in, 0, sizeof g_in); g_waiting = g_parts = g_tiles = g_blocks = g_useds = g_news = g_steps = g_at = g_windows = 0; g_rate = 0; g_measured = 0; g_ground = {}; g_ms = g_px = 0;
    forget_pictures();
    /* The driver makes its own program of a shader at its first use, a tenth of a second and more for the large ones: now, while nobody listens (card_ready), with nothing bound */
    for (auto &s : cs) ctx->CSSetShader(*s.to, NULL, 0), ctx->Dispatch(1, 1, 1);
    g_open = 1;
    return NULL;
}
void fine_close(void)
{
    g_open = 0;
    for (tex *t : { &g_colour[0], &g_colour[1], &g_cover, &g_feature[0], &g_feature[1], &g_edge, &g_drift[0], &g_drift[1] }) drop(*t);
    for (int i = 0; i < 2; i++) drop(v_cover[i]), drop(u_edge[i]);
    drop(v_pages); drop(u_pages); drop(t_pages); drop(cs_cut); drop(cs_spread); drop(cs_settle); drop(cs_blur); drop(cs_finish); drop(b_numbers);
    for (auto &c : cs_net) drop(c);
    for (auto *n : { g_net, g_edges }) for (int i = 0; i < LAYERS; i++) drop(n[i].b[0]), drop(n[i].b[1]);
    for (auto &t : g_time) drop(t.whole), drop(t.from), drop(t.to), t.busy = 0;
}
int fine_ready(void) { return g_open && !fine_off; }
ID3D11ShaderResourceView *fine_pages(void) { return v_pages; }
void fine_begin(void) { forget_pictures(); g_ground = {}; g_useds = g_news = 0; memset(g_shown, 0xff, sizeof g_shown), g_shown_n = 0; g_frame++; }

static int true_still(const piece &p)                   /* what it is made from is where it was */
{
    if (p.block) {
        const block *b = g_ground.w ? block_at(down(p.r.x0 + 1, BLOCK), down(p.r.y0 + 1, BLOCK), 0) : NULL;
        return b && b->key == p.id && !empty(meet(wider(p.r, -1), there()));
    }
    const picture *k = at_place(p.at);
    return k && k->restless <= 3 && p.id == mix(mix(k->id, p.kind), p.kind == KEY ? p.key : 0);
}
static step *add(ID3D11ComputeShader *cs, int numbers, int w, int h, float cost)
{
    step &s = g_step[g_steps++]; s = {}; s.cs = cs; s.numbers = numbers; s.x = (w + 7) / 8; s.y = (h + 7) / 8; s.cost = cost * s.x * s.y * 64 + 2e4f;                   /* what any dispatch takes, however small */
    g_sheet_cost += s.cost;
    return &s;
}
static void run(const step &s)
{
    static ID3D11ShaderResourceView *const no_t[6] = {}; static ID3D11UnorderedAccessView *const no_u[4] = {};
    ctx->CSSetShader(s.cs, NULL, 0);
    if (s.l) {
        if (s.l->last) ctx->UpdateSubresource(b_numbers, 0, NULL, &g_numbers[0], 0, 0);         /* nobody reads it: DXVK 2.7.1 can miss that a dispatch needs the one before, if nothing else happens between (mirror_card.cpp, run) */
        ctx->CSSetConstantBuffers(0, 2, s.l->b);
    }
    else { ctx->UpdateSubresource(b_numbers, 0, NULL, &g_numbers[s.numbers], 0, 0); ctx->CSSetConstantBuffers(0, 1, &b_numbers); }
    ctx->CSSetShaderResources(0, 6, s.t); ctx->CSSetUnorderedAccessViews(0, 4, s.u, NULL);
    ctx->Dispatch(s.x, s.y, 1);
    ctx->CSSetUnorderedAccessViews(0, 4, no_u, NULL); ctx->CSSetShaderResources(0, 6, no_t);
}
static int run_net(const layer *n, int count, ID3D11ShaderResourceView *in, ID3D11UnorderedAccessView *end, int w, int h)      /* -> which of g_feature has the answer, if `end` has not */
{
    int to = 0;
    for (int i = 0; i < count; i++) {
        const int last = n[i].cs == cs_net[2] || n[i].cs == cs_net[4];
        step *s = add(n[i].cs, 0, w, h, float(n[i].in));
        s->l = &n[i]; s->t[0] = in; s->u[0] = last && end ? end : g_feature[to].u;
        if (n[i].last) in = g_feature[to].s, to = 1 - to;
    }
    return 1 - to;
}
/* the next sheet: what is wanted most, as many windows as fit */
struct wish { float s; int i; };
static int __cdecl more_wanted(const void *a, const void *b) { const float d = ((const wish *)b)->s - ((const wish *)a)->s; return d > 0 ? 1 : d < 0 ? -1 : 0; }
static int g_unfinished;                                /* a piece whose windows did not all fit into the last sheet */
static int begin_sheet(ID3D11ShaderResourceView *store, ID3D11UnorderedAccessView *targets)
{
    static uint32_t full_at;                            /* everything there is in use: it looks again after half a second */
    if (full_at && int(g_now - full_at) < 500) return 0;
    full_at = 0;
    if (!g_waiting && !g_unfinished) return 0;
    g_unfinished = 0;
    static const float zero[4] = {};
    const int fast = g_rate > 0 && g_measured >= 3, limit = g_fixed ? int(SHEET) : fast ? high(128, low(SHEET, int(sqrtf(1.0e6f / (g_rate * 16))) & ~7)) : 128;       /* a dispatch of 1 ms at most, if the card is known */
    int x = 0, y = 0, row = 0, used_w = 0, keys = 0, shadows = -1;                     /* shadows: a sheet has only them, or none */
    g_windows = g_steps = g_at = g_nn = 0; g_sheet_px = g_sheet_cost = 0;
    static wish list[PIECES]; int n_list = 0;
    for (int i = 1; i < PIECES; i++) {
        piece &p = g_piece[i];
        if (p.state != WANTED && !(p.state == WORKING && p.jobs & 0x100)) continue;      /* 0x100: not all of its windows have been done */
        if (p.state == WANTED && g_now - p.used > 20000) { free_piece(i); continue; }
        const int large = p.r.x1 - p.r.x0 > 104 || p.r.y1 - p.r.y0 > 104;
        list[n_list++] = { p.state == WORKING ? 1e9f : (1 + p.score) * (g_now - p.used < 1500 ? 1 : 0.02f) * (g_px == 0 && large ? 0.001f : 1), i };        /* the very first sheet is a small one: nobody knows the card yet */
    }
    qsort(list, n_list, sizeof *list, more_wanted);
    for (int at = 0, full = 0, no_room = 0; !full && g_windows < WINDOWS && at < n_list; at++) {
        const int best = list[at].i;
        piece &p = g_piece[best];
        if (!true_still(p)) { free_piece(best); continue; }
        if (shadows < 0) shadows = p.shadow;
        if (p.shadow != shadows) continue;
        if (p.state == WANTED) {
            if (no_room || !place(p)) { no_room = 1; full_at = g_now | 1; continue; }       /* everything there is in use: the curve stays until something is not */
            p.state = WORKING; g_waiting--; p.jobs = 0x100; p.whole = 1;
            if (p.block) p.all = there(), p.whole = within(wider(p.r, SEES - 1), p.all);
        }
        const int across = (p.r.x1 - p.r.x0 + JOB - 1) / JOB, downward = (p.r.y1 - p.r.y0 + JOB - 1) / JOB;
        for (int j = p.score >> 24 & 63; p.jobs & 0x100; ) {
            const int jx = p.r.x0 + j % across * JOB, jy = p.r.y0 + j / across * JOB;
            const rect r = { jx, jy, low(jx + JOB, p.r.x1), low(jy + JOB, p.r.y1) };
            const int pad = high(r.x1 - r.x0, r.y1 - r.y0) <= 48 ? PAD_SMALL : PAD;         /* people */
            const int l = low(SEES, high(r.x0 - p.all.x0, 0) + pad), t = low(SEES, high(r.y0 - p.all.y0, 0) + pad), w = r.x1 - r.x0 + l + low(SEES, high(p.all.x1 - r.x1, 0) + pad), h = r.y1 - r.y0 + t + low(SEES, high(p.all.y1 - r.y1, 0) + pad);
            const int wide = g_windows ? high(limit, used_w) : SHEET;
            if (x + w > wide) x = 0, y += row, row = 0;
            if (y + h > (g_windows ? limit : SHEET) || g_windows == WINDOWS) { full = g_unfinished = 1; p.score = (p.score & 0xffffff) | j << 24; break; }
            numbers &n = g_numbers[g_nn]; n = {};
            n.window[0] = x; n.window[1] = y; n.window[2] = w; n.window[3] = h;
            n.piece[0] = p.all.x0; n.piece[1] = p.all.y0; n.piece[2] = p.all.x1 - p.all.x0; n.piece[3] = p.all.y1 - p.all.y0;
            n.from[0] = r.x0 - l; n.from[1] = r.y0 - t; n.kind = p.kind; n.place = p.at; n.pitch = p.pitch; n.palette = p.palette; n.key = p.key; n.fetch = p.block ? 2 : p.bpp == 1; n.goes_on = p.on;
            if (p.block) n.place = g_ground.bare, n.pitch = n.ring[0] = g_ground.w, n.ring[1] = g_ground.h, n.origin[0] = -g_ground.map_x, n.origin[1] = -g_ground.map_y;
            n.to[0] = p.x * CELL + (r.x0 - p.r.x0) * p.k; n.to[1] = p.y * CELL + (r.y0 - p.r.y0) * p.k; n.to[2] = p.page; n.to[3] = p.k;
            n.part[0] = l; n.part[1] = t; n.part[2] = r.x1 - r.x0; n.part[3] = r.y1 - r.y0;
            n.shadow = p.shadow; n.outline = p.kind == KEY || (p.kind == BLEND && p.bpp == 1);
            keys |= n.outline;
            g_nn++; g_window[g_windows++].piece = best; p.jobs++; g_sheet_px += w * h;
            x += w; row = high(row, h); used_w = high(used_w, x);
            if (++j == across * downward) p.jobs &= 0xff;
        }
    }
    if (!g_windows) return 0;
    const int w = (used_w + 7) & ~7, h = (y + row + 7) & ~7;
    for (auto *u : { g_colour[0].u, g_colour[1].u, g_cover.u, g_feature[0].u, g_feature[1].u }) ctx->ClearUnorderedAccessViewFloat(u, zero);      /* beside the windows there is nothing, as the network has learnt it */
    for (int i = 0; i < g_windows; i++) { step *s = add(cs_cut, i, g_numbers[i].window[2], g_numbers[i].window[3], 1); s->t[0] = store; s->u[0] = g_colour[0].u; s->u[1] = g_cover.u; s->u[2] = targets; }
    int c = 0, f = 0;
    if (shadows != 1) for (int i = 0; i < 18; i++) {
        numbers &n = g_numbers[g_nn]; n = {}; n.window[2] = w; n.window[3] = h; n.from[0] = i < 14 ? 1 : 6;
        step *s = add(cs_spread, g_nn++, w, h, 1); s->t[1] = g_colour[c].s; s->u[0] = g_colour[1 - c].u; c = 1 - c;
    }
    if (keys) for (int i = 0; i < 2; i++) run_net(g_edges, g_edge_n, v_cover[i], u_edge[i], w, h);
    if (shadows != 1) f = run_net(g_net, g_nets, g_colour[c].s, NULL, w, h);
    if (shadows != 1) for (int i = 0; i < 3; i++) {
        numbers &n = g_numbers[g_nn]; n = {}; n.window[2] = w; n.window[3] = h; n.from[0] = i == 1; n.from[1] = i == 2;
        step *s = add(i ? cs_blur : cs_settle, g_nn++, w, h, 16);
        s->t[1] = g_colour[c].s; s->t[3] = g_feature[f].s; s->t[5] = i ? g_drift[(i + 1) & 1].s : NULL; s->u[0] = g_drift[i & 1].u;       /* 0: into [0]; 1: [0] -> [1]; 2: [1] -> [0] */
    }
    for (int i = 0; i < g_windows; i++) {
        const numbers &n = g_numbers[i];
        step *s = add(cs_finish, i, n.part[2] * n.to[3], n.part[3] * n.to[3], 4);
        s->t[1] = g_colour[c].s; s->t[2] = g_cover.s; s->t[3] = g_feature[f].s; s->t[4] = g_edge.s; s->t[5] = g_drift[0].s; s->u[3] = u_pages;
    }
    return 1;
}
static void end_sheet(void)
{
    for (int i = 0; i < g_windows; i++) {
        piece &p = g_piece[g_window[i].piece];
        if (p.state != WORKING) continue;
        p.jobs--;
        if (!p.jobs) p.state = DONE, p.score = 0, S.pieces++;
    }
    S.sheets++; g_blocks_busy = 1;
    if (g_steps > 100) S.px += g_sheet_px, g_px += g_sheet_px;        /* the shadows' sheets take next to nothing */
    g_windows = g_steps = g_at = 0;
    /* A picture with people: all of them at once, or they would change from step to step while they walk.  So nothing of a picture is shown before everything that was asked of it lately is there */
    static uint8_t wait[PICTURES]; memset(wait, 0, sizeof wait);
    for (int i = 1; i < PIECES; i++) { const piece &p = g_piece[i]; if ((p.state == WANTED || p.state == WORKING) && !p.block && g_now - p.used < 3000) if (picture *k = at_place(p.at)) wait[k - g_pic] = 1; }
    for (int i = 1; i < PIECES; i++) { const piece &p = g_piece[i]; if (p.state == DONE && !p.block) if (picture *k = at_place(p.at)) if (!wait[k - g_pic]) k->open = 1; }
}
/* A card that would need minutes for a town is left alone.  The best of four sheets counts: a card that had nothing to do runs at a fraction of its speed (the Steam Deck's 0.09 or 0.19, an RTX 5060 0.27
 * or 2.92 for the first sheet).  0 = the last sheet is not measured yet: the next one waits for that */
static int judge(void)
{
    static int said, sheets, any = -1; static double px, ms, best;
    if (any < 0) any = om_get_int("dev", "slow-pictures", 0);
    if (said || g_at != g_steps || g_px == px) return 1;
    for (auto &t : g_time) if (t.busy) return 0;
    const double speed = (g_px - px) / 1e3 / (g_ms - ms);        /* million pixels a second, with their surroundings.  A town has about three */
    px = g_px; ms = g_ms;
    if (speed > best && !g_lost) best = speed;
    g_lost = 0;
    if (best < 0.1 && ++sheets < 4) return 1;
    said = 1;
    om_log("pictures: the graphics card enlarges %.2f million pixels a second", best);
    if (best >= 0.1 || any) return 1;
    om_log("pictures: it is too slow for finer pictures: they stay as they are");
    fine_off = g_too_slow = 1;
    return 1;
}
static void fine_stats(void)
{
    if (!g_open) return;
    int n[4] = {};
    for (int i = 1; i < PIECES; i++) n[g_piece[i].state]++;
    om_log("pictures: %u finished in %u sheets, %.2f million pixels in %.0f ms of the card; there are %d, %d wait; %u of %d MB.  %.0f ms of this thread, most at once %.1f", S.pieces, S.sheets, S.px / 1e6, S.ms, n[DONE], n[WANTED] + n[WORKING], g_cells / 256, g_pages * 16, S.here, S.most);
    S = {};
}
void fine_work(ID3D11UnorderedAccessView *targets, ID3D11ShaderResourceView *store, int whole, double picture, int view_scale)
{
    static LARGE_INTEGER hz, last; static double turn = 16, drawing; LARGE_INTEGER t;
    if (!fine_ready()) return;
    const clock_here measured;
    if (!hz.QuadPart) QueryPerformanceFrequency(&hz);
    QueryPerformanceCounter(&t);
    const double ms = double(t.QuadPart - last.QuadPart) * 1e3 / hz.QuadPart;
    last = t;
    if (ms < 100) turn += (ms - turn) * 0.05;
    drawing += (picture - drawing) * (picture > drawing ? 0.3 : 0.05);
    const double period = low(int(turn * 1e3), int(om_pace_period() * 1e3)) / 1e3;       /* between two pictures as it should be: a card that falls behind must not get more to do */
    /* The card falls behind, and it is the drawing: the zoomed view gets fewer pixels, until some time later.  Not because the drawing takes long: a card that saves power makes itself slow until that is just enough */
    static uint32_t easy, limited, lates, late_at; static int told; static double behind, spare;
    const int late = card.late != lates;
    lates = card.late;
    behind += (late - behind) * 0.05;
    if (late) late_at = g_now | 1, spare = 0;
    else if (late_at && int(g_now - late_at) > 10000) late_at = 0;
    if (!late_at && spare < period * 0.3) spare += period * 0.01;
    if (!easy || behind < 0.25 || drawing < period * 0.6 || view_scale < 2) easy = g_now | 1;
    if (int(g_now - easy) > 1500) {
        card.view_limit = view_scale - 1; limited = g_now | 1; easy = 0; drawing = 0;
        if (!told++) om_log("pictures: the graphics card is weak or busy: the zoomed view gets %d times the game's pixels, not %d", view_scale - 1, view_scale);
    } else if (limited && int(g_now - limited) > 120000) card.view_limit = 0, limited = 0;
    times();
    static int stats = -1; static uint32_t said;
    if (stats < 0) stats = om_get_int("display", "stats", 0);
    if (stats && g_now - said >= 10000) said = g_now, fine_stats();
    const int known = judge();
    if (fine_off || !known) return;
    if (g_at == g_steps && !whole) return;
    auto &q = g_time[g_next_time % TIMES];
    static int busy = -1, turns;
    if (busy < 0) busy = om_get_int("dev", "busy-card", 0);         /* a test: in so many of 16 pictures the card has no time */
    if (q.busy || (busy && ++turns % 16 < busy)) return;            /* the card is far behind: nothing more for now */
    double budget = period * 0.3;
    if (budget > period * 0.75 - drawing) budget = period * 0.75 - drawing;
    if (budget < spare) budget = spare;                 /* nothing is late: more to do makes such a card faster.  One that is really weak is late at once, and has its peace for ten seconds */
    static int idle;
    if (!g_fixed && budget < 0.2 && ++idle % 16) return;       /* the pictures need all of it: one step now and then, so that it gets on at all */
    budget = g_fixed ? g_fixed : budget < 0.2 ? 0.2 : budget > 6 ? 6 : budget;
    /* Only here, where nothing can come between: the first steps of a sheet read the store and the targets as they are in this picture.  Until 2026-12-26 a sheet was begun before the
     * card was asked for time, and could wait for some pictures; if the game's size changed meanwhile, those buffers were gone, and the game crashed */
    if (g_at == g_steps) {
        static uint32_t since; static double ms, px;     /* for the log: how long it had to do without a pause */
        if (!begin_sheet(store, targets)) {
            if (stats && since && g_px - px > 3e5) om_log("pictures: all there after %u ms: %.2f million pixels, %.0f ms of the card", g_now - since, (g_px - px) / 1e6, g_ms - ms);
            since = 0;
            return;
        }
        if (!since) since = g_now | 1, ms = g_ms, px = g_px;
    }
    const float may = g_rate > 0 ? float(budget * 1e6 / g_rate) : 0;
    ctx->Begin(q.whole); ctx->End(q.from);
    float cost = 0;
    while (g_at < g_steps && (g_step[g_at].cs == cs_cut || cost == 0 || cost + g_step[g_at].cost <= may)) cost += g_step[g_at].cost, run(g_step[g_at++]);        /* cut: at once, what it reads may be gone in the next picture */
    ctx->End(q.to); ctx->End(q.whole);
    q.cost = cost; q.busy = 1; g_next_time++;
    if (g_at == g_steps) end_sheet();
}
