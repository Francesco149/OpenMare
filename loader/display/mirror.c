/* mirror.c: listens to the renderer library (SGL) on the game's thread and writes what it draws into packets for mirror_card.cpp.
 *
 * The SGL goes on drawing on the CPU, so its surfaces hold the truth at every moment, and whatever is not understood here is made good by one upload.  Known are:
 *   pictures  a surface that is read.  Copied to the card at its first use and after each notice that it may have changed (lock for writing, new palette,
 *             free, resize, constructor).  Least recently used ones make room; nothing of them is kept in this process.
 *   targets   a surface that is drawn into.  Its content goes up once, from then on the calls are enough.
 *   screen    the back buffer: takes the dirty rectangles of the secondary surface and is shifted when the town scrolls.
 * This file decides where on the card everything lies; the other side only follows.  Three packets of a fixed size: one is being filled, two are on their
 * way, and only then the game waits, for a tenth of a second at most.  After that, and after everything else that goes wrong, the CPU's picture is shown and
 * the mirror begins anew at some later frame. */
#include "display.h"
#include "mirror.h"
#include <stdlib.h>
#include <math.h>

#define U32(a) AT(volatile uint32_t, a)
#define I32(a) AT(volatile int32_t, a)
#define SGL(va) ((va) + g_base)                         /* an address of the SGL as it is in docs/findings, wherever Windows has put the library */
static uint32_t g_base; static HMODULE g_sgl;
static int g_hooks;                                     /* 0 not yet, 1 all there, -1 no */

/* ---- packets ---- */
enum { PACKET = 8 << 20, WAIT_MS = 100, RING = 4 << 20, STORE_END = M_STORE_BYTES - RING };
typedef struct { uint8_t *p; uint32_t n; LONG epoch; } packet;
static packet g_packet[3];
static volatile LONG g_sent, g_done; static HANDLE g_free;
static volatile LONG g_wanted;                          /* set by the card's side: 0 = nothing, else the number of the beginning it wants */
static volatile LONG g_trust;                           /* a comparison has been right since: the card's picture is shown */
static LONG g_epoch;                                    /* of what is being written */
static int g_on;                                        /* listening */
static int g_scale = 1;                                 /* the picture on the card is so many times as wide and high */
static int g_told_ground;                               /* the card knows where the town's ground is; not after a beginning, and that need not have another number */
static int g_fine;                                      /* .. and the game's pictures are enlarged there (fine.cpp) */
static struct { uint64_t ticks, bytes; uint32_t frames, calls, packets, waits; uint64_t most; } S;
static uint32_t g_tick, g_checked; static uint64_t g_frame_ticks, g_waited;      /* g_waited: for the card, or for copies to compare with */

static uint64_t ticks(void) { return dp.stats ? __builtin_ia32_rdtsc() : 0; }
static unsigned g_troubles;                             /* how often it ended for another reason than a new size */
static void broken(const char *why)
{
    static int said;
    g_troubles++;
    if (g_on && said++ < 5) om_log("mirror: %s, it begins anew", why);
    g_on = 0;
}
static DWORD g_slow_at, g_pause, g_patience = WAIT_MS; static int g_slow;
static int fresh(void)                                  /* waits for a packet to fill */
{
    const DWORD begun = GetTickCount(); DWORD t = begun; const uint64_t t0 = ticks();
    if (g_sent - g_done >= 3) S.waits++;
    while (g_sent - g_done >= 3) {
        /* a screen that changes its rate (Steam's slider on the Deck) holds the thread there for 100 to 250 ms: not the card's fault, and nobody sees a picture meanwhile */
        if (dp_present_held() && GetTickCount() - begun < 500) t = GetTickCount();
        if (GetTickCount() - t > (dp.renderer == CHECK ? max(3000, g_patience) : g_patience)) {
            /* a card that is too slow: 1 s of the CPU's picture, then 2, 4 ..; after the eighth time within minutes no more */
            if (GetTickCount() - g_slow_at > 120000) g_slow = 0;
            g_slow_at = GetTickCount(); g_pause = 1000u << g_slow++;
            broken("the graphics card did not keep up");
            if (g_slow == 8) om_log("mirror: too slow here: off, and remembered as slow-card"), lstrcpynA(dp_slow_card, dp_card, sizeof dp_slow_card), om_set("display", "slow-card", dp_card);
            g_waited += ticks() - t0;
            return 0;
        }
        WaitForSingleObject(g_free, 20);
    }
    g_waited += ticks() - t0;
    packet *k = &g_packet[g_sent % 3];
    if (!k->p) k->p = VirtualAlloc(NULL, PACKET, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!k->p) { broken("no memory"); return 0; }
    k->n = 0; k->epoch = g_epoch;
    return 1;
}
static void send(void) { S.bytes += g_packet[g_sent % 3].n; S.packets++; InterlockedIncrement(&g_sent); dp_present_wake(); }
static void *room(uint32_t n)                           /* NULL = broken */
{
    if (!g_on) return NULL;
    packet *k = &g_packet[g_sent % 3];
    if (k->n + n > PACKET) {
        send();
        if (!fresh()) return NULL;
        k = &g_packet[g_sent % 3];
    }
    void *p = k->p + k->n;
    k->n += n;
    return p;
}
static uint32_t left(void) { return PACKET - g_packet[g_sent % 3].n; }

int dp_mirror_next(const uint8_t **p, uint32_t *n)      /* the card's side: the next packet to be drawn, 0 = none */
{
    while (g_sent != g_done) {
        const packet *k = &g_packet[g_done % 3];
        if (k->epoch == g_wanted) { *p = k->p; *n = k->n; return 1; }
        dp_mirror_drawn();
    }
    return 0;
}
void dp_mirror_drawn(void) { InterlockedIncrement(&g_done); SetEvent(g_free); }
void dp_mirror_want(int on) { static LONG n; g_trust = 0; InterlockedExchange(&g_wanted, on ? ++n : 0); }
void dp_mirror_trust(void) { g_trust = 1; }

/* a surface of the SGL: class +4, key +8, pixels +18, palette +1c, size +20, bytes per row +28 */
typedef struct { uint32_t pixels, palette, pitch; uint16_t w, h; } surf;
static inline surf look(uint32_t s) { return (surf){ U32(s + 0x18), U32(s + 0x1c), U32(s + 0x28), AT(uint16_t, s + 0x20), AT(uint16_t, s + 0x22) }; }

/* rows without gaps, in as many records as the packets need.  at: bytes in the store, pixels in the targets */
static void put_rows(int tag, uint32_t at, uint32_t pixels, uint32_t pitch, uint32_t row, uint32_t rows, int flush)       /* row: bytes */
{
    while (rows && g_on) {
        uint32_t n = rows;
        if (sizeof(m_store) + row * n + 4 > left()) n = left() < 65536 ? 0 : (left() - sizeof(m_store) - 4) / row & ~3u;       /* four rows: bytes stay divisible by 4 */
        if (!n) n = min(rows, (uint32_t)(PACKET - sizeof(m_store) - 4) / row & ~3u);     /* (of the next packet) */
        const uint32_t bytes = (row * n + 3) & ~3u;
        m_store *s = room(sizeof *s + bytes);
        if (!s) return;
        *s = (m_store){ .tag = tag, .flush = flush, .w = tag == M_TARGET ? row / 4 : 0, .at = at, .bytes = bytes };
        uint8_t *to = (uint8_t *)(s + 1); const uint8_t *from = (const uint8_t *)(uintptr_t)pixels;
        if (pitch == row) memcpy(to, from, row * n);
        else for (uint32_t y = 0; y < n; y++) memcpy(to + y * row, from + y * pitch, row);
        at += tag == M_TARGET ? bytes / 4 : bytes; pixels += n * pitch; rows -= n; flush = 0;
    }
}

/* ---- the store ---- */
enum { PICTURES = 4096, BUCKETS = 4096 };
typedef struct { uint32_t object, pixels, w, h, palette; uint32_t at, bytes, used; uint8_t dirty, font; uint16_t chain, newer, older, before, behind; } picture;    /* the last four: by use, and by place */
static picture g_pic[PICTURES + 1];                     /* 0: the two lists begin and end there */
static uint16_t g_bucket[BUCKETS], g_spare; static uint32_t g_released;      /* the frame in which something used in it gave its place away */
static uint32_t g_ring;
static int g_sharp, g_fonts_sent, g_fonts_shown;        /* the setting; a bit for each font: the card knows it, everything was drawn again since its larger letters are there */

static uint32_t bucket(uint32_t object) { return (object >> 3) * 2654435761u >> 20; }
static picture *known(uint32_t object) { for (int i = g_bucket[bucket(object)]; i; i = g_pic[i].chain) if (g_pic[i].object == object) return &g_pic[i]; return NULL; }
static void unuse(picture *p) { g_pic[p->newer].older = p->older; g_pic[p->older].newer = p->newer; }
static void use(picture *p)
{
    const int i = p - g_pic;
    p->newer = 0; p->older = g_pic[0].older; g_pic[p->older].newer = i; g_pic[0].older = i;       /* [0].older: the newest; [0].newer: the oldest */
}
static void release(picture *p)
{
    if (p->used == g_tick) g_released = g_tick;
    for (uint16_t *i = &g_bucket[bucket(p->object)]; *i; i = &g_pic[*i].chain) if (&g_pic[*i] == p) { *i = p->chain; break; }
    unuse(p);
    g_pic[p->before].behind = p->behind; g_pic[p->behind].before = p->before;
    p->object = 0; p->chain = g_spare; g_spare = p - g_pic;
}
static uint32_t hole(int i) { const uint32_t end = i ? g_pic[i].at + g_pic[i].bytes : 0, next = g_pic[i].behind ? g_pic[g_pic[i].behind].at : STORE_END; return next - end; }     /* free bytes behind i */
static picture *place(uint32_t object, uint32_t bytes)
{
    static int rover;
    if (bytes > STORE_END) return NULL;
    if (!g_spare) release(&g_pic[g_pic[0].newer]);
    if (rover && !g_pic[rover].object) rover = 0;
    int i = rover;
    do { if (hole(i) >= bytes) goto found; i = g_pic[i].behind; } while (i != rover);
    do { picture *old = &g_pic[g_pic[0].newer]; i = old->before; release(old); } while (hole(i) < bytes);
found:;
    picture *p = &g_pic[g_spare]; const int n = g_spare;
    g_spare = p->chain;
    *p = (picture){ .object = object, .at = i ? g_pic[i].at + g_pic[i].bytes : 0, .bytes = bytes, .before = i, .behind = g_pic[i].behind, .chain = g_bucket[bucket(object)] };
    g_pic[p->behind].before = n; g_pic[i].behind = n; g_bucket[bucket(object)] = n; rover = n;
    use(p);
    return p;
}
/* The six fonts (gfx_font_load@0x4c1230): each a font of the SGL at +98 with cells of +4 x +8 and the picture with the letters at +1c, 32 bits, coverage in the highest byte */
static uint8_t font_of(uint32_t object, const surf *f, int bpp)       /* 1..6, 0 = none; new ones go to the card */
{
    if (g_scale < 2 || bpp != 4 || !g_sharp) return 0;
    for (int i = 0; i < FONTS; i++) {
        const uint32_t o = U32(0x6dcd28 + 168 * i + 0x98);
        if (!o || U32(o + 0x1c) != object) continue;
        if (g_fonts_sent & 1 << i) return i + 1;
        const uint32_t n = f->w * f->h, bytes = (n + 3) & ~3u;
        m_font *r = room(sizeof *r + bytes);
        if (!r) return 0;
        *r = (m_font){ .tag = M_FONT, .font = i, .cell_w = I32(o + 4), .cell_h = I32(o + 8), .w = f->w, .h = f->h, .bytes = bytes };
        uint8_t *to = (uint8_t *)(r + 1);
        for (int y = 0; y < f->h; y++) for (int x = 0; x < f->w; x++) *to++ = AT(uint8_t, f->pixels + y * f->pitch + x * 4 + 3);
        g_fonts_sent |= 1 << i;
        return i + 1;
    }
    return 0;
}
static picture *source(uint32_t object, const surf *f, int bpp)
{
    picture *p = known(object);
    if (p && !p->dirty && p->pixels == f->pixels && p->palette == f->palette && p->w == f->w && p->h == f->h) {
        if (p->used != g_tick) p->used = g_tick, unuse(p), use(p);
        return p;
    }
    const uint32_t size = (f->w * f->h * bpp + 3) & ~3u, bytes = size + (f->palette ? 1024 : 0);
    if (!size) return NULL;
    int flush = p && p->used == g_tick;
    if (p && p->bytes != bytes) release(p), p = NULL;
    if (!p) {
        p = place(object, bytes);
        if (!p) return NULL;
        flush = g_released == g_tick;
        p->font = font_of(object, f, bpp);
    }
    p->pixels = f->pixels; p->palette = f->palette; p->w = f->w; p->h = f->h; p->dirty = 0; p->used = g_tick;
    if (g_fine && !p->font) {
        m_picture *k = room(sizeof *k);
        if (k) *k = (m_picture){ .tag = M_PICTURE, .slot = p - g_pic, .bpp = bpp, .palette = f->palette != 0, .at = p->at, .w = f->w, .h = f->h };
    }
    put_rows(M_STORE, p->at, f->pixels, f->pitch, f->w * bpp, f->h, flush);
    if (f->palette) put_rows(M_STORE, p->at + size, f->palette, 1024, 1024, 1, 0);
    return p;
}

/* ---- the targets ---- */
enum { TARGETS = 24 };
typedef struct { uint32_t object, pixels, at; uint16_t w, h; uint32_t used; int stale; } target;
static target g_target[TARGETS]; static int g_targets;  /* by place; [0] is the screen, [1] the scratch target, [2] the CPU's picture to compare with */
static uint32_t g_room, g_large;                        /* pixels; the part that exists at scale N too.  Behind it: the zoomed town and the ground it is made from */
enum { WORLD = 16, WHITE = 24, BARE = 32, LIGHT = 40 };  /* the "objects" that are the zoomed view's own target, and a second one of that size: see over(); the town's ground without its light, and the light: tell_ground() */
static const dp_zoom_state *zoomed(void) { return dp_sea.on ? &dp_sea : &dp_zoom; }

/* How many times as large the card draws.  auto: the smallest whole number at which the monitor gets no fewer pixels than it has; 1 = the picture is not enlarged, nobody listens */
static int g_wish, g_forced; static double g_ratio = 1;       /* .. of the monitor for one of the game's, not rounded */
static int scale_for(int w, int h)
{
    static int seen, gw, gh; static DWORD since;
    int n = g_forced;
    if (dp.renderer != AUTO && !n) n = 1;
    if (!n) {
        RECT c;
        n = max(seen, 1);
        if (dp.filter == SMOOTH) n = 1;                 /* the player wants a soft picture */
        else if (dp.hwnd && !IsIconic(dp.hwnd) && GetClientRect(dp.hwnd, &c) && c.right > 0) {
            const RECT v = dp_view(c.right, c.bottom, w, h);
            n = 1; g_ratio = (double)(v.right - v.left) / w;
            while (n < SCALES && (v.right - v.left) * 50 > w * n * 51) n++;      /* 2 % too few cannot be seen */
        }
    }
    if (n != seen) seen = n, since = GetTickCount();
    if (w != gw || h != gh || !g_wish) gw = w, gh = h, since = GetTickCount() - 1000;
    if (GetTickCount() - since >= 500) g_wish = seen;   /* not while a window is being pulled larger */
    n = min(g_wish, SCALES);
    if (card.limit) n = min(n, card.limit);
    while (n > 1 && 5ull * w * h * n * n > 1u << 27) n--;                       /* what one buffer can have */
    return n;
}
/* The larger letters are there: what is on the screen already has to be drawn again.  One dirty rectangle over everything does it (sgl_add_clip_rect_4i).  The game's
 * own switch, g_full_redraw, does not: it only sets the other clip rectangle, and Blt_RC copies the dirty ones, so nothing of it gets to the back buffer */
static int g_redraw;
static int g_anew;                                      /* the ground's tiles too: what is on the card has their light in it already */
static void finer(void)                                 /* what has got finer pictures (fine.cpp), and is not drawn by itself */
{
    static uint32_t c[CELLS_DOWN + 1][CELLS_ACROSS]; int any = 0, n = 0, x0 = 4096, y0 = 4096, x1 = 0, y1 = 0;
    struct { int16_t x, y, w, h; } r[48];
    for (int y = 0; y < CELLS_DOWN; y++) for (int i = 0; i < CELLS_ACROSS; i++) c[y][i] = fine_cells[y][i] ? InterlockedExchange(&fine_cells[y][i], 0) : 0, any |= c[y][i] != 0;
    if (!any || g_redraw || dp_zoom.on || dp_sea.on) return;
#define CELL_AT(x, y) (c[y][(x) >> 5] >> ((x) & 31) & 1)
    for (int y = 0; y < CELLS_DOWN; y++) for (int x = 0; x < CELLS_ACROSS * 32; x++) if (CELL_AT(x, y)) {
        int w = 1, h = 1;
        while (x + w < CELLS_ACROSS * 32 && CELL_AT(x + w, y)) w++;
        for (int same = 1; y + h < CELLS_DOWN && same; h += same) for (int i = 0; i < w; i++) same &= CELL_AT(x + i, y + h);
        for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) c[y + j][(x + i) >> 5] &= ~(1u << ((x + i) & 31));
        if (n < 48) r[n].x = x, r[n].y = y, r[n].w = w, r[n].h = h;
        n++; x0 = min(x0, x); y0 = min(y0, y); x1 = max(x1, x + w); y1 = max(y1, y + h);
    }
    if (n > 48) n = 1, r[0].x = x0, r[0].y = y0, r[0].w = x1 - x0, r[0].h = y1 - y0;                     /* the renderer library keeps a list of rectangles: not too many */
    for (int i = 0; i < n; i++) {
        const int x = r[i].x * CELL_SIZE, y = r[i].y * CELL_SIZE, w = min(r[i].w * CELL_SIZE, I32(0x6dcce0) - x), h = min(r[i].h * CELL_SIZE, I32(0x6dcce4) - y);
        if (w > 0 && h > 0) ((int (__cdecl *)(int, int, int, int))(uintptr_t)0x4bb130)(x, y, x + w, y + h);         /* left, top, right, bottom */
    }
}
static void redraw(void) { finer(); if (g_anew) g_anew = 0, g_redraw |= dp_zoom_anew(); if (g_redraw) g_redraw = 0, ((int (__cdecl *)(int, int, int, int))(uintptr_t)0x4bb130)(0, 0, I32(0x6dcce0), I32(0x6dcce4)); }

/* Buffers for another size take the card a tenth of a second: it makes them first, and meanwhile the CPU's picture is shown */
static uint32_t g_view;                                 /* pixels of room for a zoomed view at a scale of its own; 0 = it is drawn at scale 1 */
static int fine_now(void) { return fine_wanted && !fine_off && !card.no_view && g_sharp && dp.filter != SMOOTH; }
static struct { uint32_t room, large, scale, view; int fine; LONG epoch; } g_asked; static volatile LONG g_ask, g_answer;
int dp_mirror_asked(uint32_t *targets, uint32_t *large, uint32_t *scale, uint32_t *view, int *fine)
{
    static LONG last; const LONG n = g_ask;
    if (n == last) return 0;
    last = n; *targets = g_asked.room; *large = g_asked.large; *scale = g_asked.scale; *view = g_asked.view; *fine = g_asked.fine;
    return n;
}
void dp_mirror_ready(int number) { g_answer = number; }
static void rooms(int w, int h, int scale)
{
    const uint32_t n = w * h;
    g_large = min(5 * n + (6 << 20), 32u << 20);         /* pixels: 128 MB at most.  Three screens, the secondary surface, the scroll buffer, menus made in textures */
    if (scale > 1) g_large = min(g_large, max(5 * n, (1u << 26) / (scale * scale)));     /* of scale N: 256 MB, more only if five screens need it */
    g_room = g_large;
    const uint32_t most = min(2 * w + 64, 4400) * min(2 * h + 64, 2600);        /* at half the size, or the whole map */
    if (dp_zoom.enabled && !card.no_world) g_room += (fine_now() && scale > 1 ? 4u : 2u) * most;
    else if (fine_now() && scale > 1) g_room += 3 * (w + 64) * (h + 64);         /* the ground, bare, and its light */
    g_view = fine_now() && dp_zoom.enabled && !card.no_world ? min(8 * n * scale * scale + (5u << 20), 1u << 26) : 0;       /* 256 MB at most */
}
static int prepared(uint32_t room, uint32_t large, uint32_t scale)
{
    if (g_asked.room != room || g_asked.large != large || g_asked.scale != scale || g_asked.view != g_view || g_asked.fine != fine_now() || g_asked.epoch != g_wanted) {
        g_asked.room = room; g_asked.large = large; g_asked.scale = scale; g_asked.view = g_view; g_asked.fine = fine_now(); g_asked.epoch = g_wanted;
        InterlockedIncrement(&g_ask); dp_present_wake();
    }
    return g_answer == g_ask;
}
static void begin(uint32_t bits, int w, int h, int scale)       /* the first frame, or everything anew */
{
    g_epoch = g_wanted;
    if (!g_epoch || g_sent != g_done || g_slow == 8 || (g_slow && GetTickCount() - g_slow_at < g_pause)) return;
    const uint32_t n = w * h;
    rooms(w, h, scale);
    if (g_large < 4 * n || !prepared(g_room, g_large, scale) || !fresh()) return;
    memset(g_bucket, 0, sizeof g_bucket); memset(g_pic, 0, sizeof g_pic);
    for (int i = 1; i <= PICTURES; i++) g_pic[i].chain = i < PICTURES ? i + 1 : 0;
    g_spare = 1; g_ring = STORE_END; g_released = 0; g_tick++; g_on = 1; g_trust = 0;
    g_scale = scale; g_fine = fine_now(); g_told_ground = 0; g_fonts_sent = g_fonts_shown = 0; g_redraw = scale > 1 && g_sharp;      /* redraw: a page that stands still would never name its fonts */
    g_targets = 3;
    for (int i = 0; i < 3; i++) g_target[i] = (target){ .at = i * n, .w = w, .h = h, .pixels = i ? 0 : bits, .stale = !i, .object = i };
    m_begin *b = room(sizeof *b);
    *b = (m_begin){ .tag = M_BEGIN, .scale = scale, .fine = g_fine, .view = g_view, .epoch = g_epoch, .w = w, .h = h, .targets = g_room, .large = g_large, .screen = 0, .scratch = n, .reference = 2 * n };
}
static void unaim(int i) { g_targets--; memmove(g_target + i, g_target + i + 1, (g_targets - i) * sizeof *g_target); }
static int find(uint32_t object, uint32_t pixels)
{
    if (pixels == g_target[0].pixels) return 0;
    for (int i = 3; i < g_targets; i++) if (g_target[i].object == object) {
        if (g_target[i].pixels == pixels) return i;
        unaim(i);
        return -1;
    }
    return -1;
}
enum { X = 5, Y = 6, MAP_W = 12485, MAP_H = 12486, TOWN = 12489, LEFT = 12692, TOP = 12693 };       /* town_view_t in ints, as in scroll.c */
static uint32_t ground(void) { int *v = AT(int *, 0x6e51ac), *b = v ? (int *)v[332] : NULL; return b ? b[13] : 0; }      /* the town's scroll buffer */
static int undrawn(uint32_t object) { return zoomed()->on && !zoomed()->test && object && (object == U32(SGL(0x5080b38)) || object == ground()); }      /* the CPU leaves it out, see zoom.c */
static void paint(const target *t, int x, int y, int w, int h, uint32_t colour)
{
    m_call *c = room(sizeof *c);
    if (c) *c = (m_call){ .tag = M_CALL, .entry = E_FILL, .mode = 1, .dst = t->at, .dst_w = t->w, .dst_h = t->h, .dx = x, .dy = y, .w = w, .h = h, .colour = colour };
}
static void black(const target *t) { paint(t, 0, 0, t->w, t->h, 0xff000000); }
static int own_object(uint32_t object) { return object == WORLD || object == WHITE || object == BARE || object == LIGHT; }
static target *aim(uint32_t object, const surf *f)      /* the surface as a target, with its content */
{
    int i = find(object, f->pixels);
    if (i < 0) {
        const uint32_t n = f->w * f->h; const int small = own_object(object) || ((g_fine || undrawn(object)) && object == ground());
        const uint32_t first = small ? g_large : 0, behind = small ? g_room : g_large;
        picture *p = known(object);
        if (p) release(p);
        if (!n || f->pitch != f->w * 4u || n > g_room) return NULL;
        for (;;) {
            for (i = 3; i <= g_targets && g_targets < TARGETS; i++) {
                const uint32_t end = max(first, g_target[i - 1].at + g_target[i - 1].w * g_target[i - 1].h), next = min(behind, i < g_targets ? g_target[i].at : g_room);
                if (next >= end && next - end >= n) { memmove(g_target + i + 1, g_target + i, (g_targets - i) * sizeof *g_target); g_targets++; g_target[i] = (target){ object, f->pixels, end, f->w, f->h, 0, 1 }; goto found; }
            }
            int old = 3;                                /* the least recently used one goes: its content is in the CPU's surface */
            for (i = 4; i < g_targets; i++) if (g_target[i].used < g_target[old].used) old = i;
            if (g_targets == 3) return NULL;
            unaim(old);
        }
    }
found:;
    target *t = &g_target[i];
    t->used = g_tick;
    if (t->stale && (own_object(object) || (undrawn(object) && object == ground()))) t->stale = 0, paint(t, 0, 0, t->w, t->h, object == LIGHT ? 0xff808080 : 0xff000000);
    if (t->stale) t->stale = 0, put_rows(M_TARGET, t->at, t->pixels, t->w * 4, t->w * 4, t->h, 1);
    return t;
}

/* ---- notices ---- */
static int listening(void)
{
    if (!g_on) return 0;
    if (GetCurrentThreadId() == om_thread) return 1;
    broken("another thread draws");
    return 0;
}
static uint32_t object_of(uint32_t s) { const int32_t i = (int32_t)s; return i == -1 || i == -4 ? U32(SGL(0x5080b38)) : i <= 0 ? 0 : s; }
static void changed(uint32_t object)
{
    if (!object) return;
    picture *p = known(object);
    if (p) p->dirty = 1;
    for (int i = 3; i < g_targets; i++) if (g_target[i].object == object) g_target[i].stale = 1;
}
static void gone(uint32_t object)
{
    if (!object) return;
    picture *p = known(object);
    if (p) release(p);
    for (int i = 3; i < g_targets; i++) if (g_target[i].object == object) { unaim(i); break; }
}
#define ARG(sp, i) ((sp)[9 + 1 + (i)])                  /* behind pushad, the flags and the return address */
static uint32_t g_locked; static int g_told;            /* the surface that is being written to; 1 = we know what */
static void __cdecl on_lock(int x, const uint32_t *sp)
{
    (void)x;
    if (!(ARG(sp, 2) & 2) || !listening()) return;
    changed(g_locked);
    g_locked = object_of(ARG(sp, 0)); g_told = 0;
}
static void __cdecl on_unlock(int x, const uint32_t *sp)
{
    (void)x;
    if (!g_locked || !listening() || object_of(ARG(sp, 0)) != g_locked) return;
    if (!g_told) changed(g_locked);
    g_locked = 0;
}
static void __cdecl on_gone(int reg, const uint32_t *sp) { if (listening()) gone(reg ? sp[6] : ARG(sp, 0)); }      /* sp[6]: ecx */
static void __cdecl on_palette(int x, const uint32_t *sp) { (void)x; if (listening()) changed(object_of(ARG(sp, 0))); }
static int (__fastcall *resize_was)(uint32_t s, int edx, int w, int h, int c);
static int __fastcall resize(uint32_t s, int edx, int w, int h, int c) { const int r = resize_was(s, edx, w, h, c); if (listening()) gone(s); return r; }

/* ---- calls ---- */
static int g_view_scale = 1;                            /* of the zoomed view in this turn */
/* The town's ground is enlarged as one picture, before its light falls on it (fine.cpp): the card gets both apart, and where in the map its buffer is.  Before every call that has to do with it */
static void tell_ground(void)
{
    static m_ground last; static uint32_t tick;
    const int *v = AT(int *, 0x6e51ac); const uint32_t object = ground();
    if (!object || (zoomed()->on ? g_view_scale : g_scale) < 2) return;
    const int *b = (const int *)(uintptr_t)v[332];
    m_ground g = { .tag = M_GROUND, .map_x = v[LEFT] - v[X] + b[1] - b[5], .map_y = v[TOP] - v[Y] + b[2] - b[6], .left = v[LEFT] - v[X] + b[1], .top = v[TOP] - v[Y] + b[2],
                   .town = v[TOWN] | v[MAP_W] << 8 | (uint32_t)v[MAP_H] << 20 };
    if (tick == g_tick && g_told_ground && g.map_x == last.map_x && g.map_y == last.map_y && g.left == last.left && g.top == last.top) return;
    const surf f = look(object), k[2] = { { BARE, 0, f.w * 4, f.w, f.h }, { LIGHT, 0, f.w * 4, f.w, f.h } };
    const int i = find(object, f.pixels), was_stale = i < 0 || g_target[i].stale;
    const target *t = aim(object, &f);
    if (!t) return;
    g.at = t->at; g.w = t->w; g.h = t->h;
    for (int j = 0; j < 2; j++) {
        const int o = find(k[j].pixels, k[j].pixels);
        if (o >= 0 && (g_target[o].w != f.w || g_target[o].h != f.h)) unaim(o);
        const int new = find(k[j].pixels, k[j].pixels) < 0;
        t = aim(k[j].pixels, &k[j]);
        if (!t) return;
        (j ? &g.light : &g.bare)[0] = t->at;
        if (new || was_stale) {                         /* until all tiles have been drawn once more: what is there, with its light */
            g_anew = 1;
            if (j) paint(t, 0, 0, t->w, t->h, 0xff808080);
            else if (!undrawn(object)) put_rows(M_TARGET, t->at, f.pixels, f.pitch, f.w * 4, f.h, 1);
        }
    }
    tick = g_tick;
    if (!memcmp(&last, &g, sizeof g) && g_told_ground) return;
    m_ground *r = room(sizeof *r);
    if (r) *r = last = g, g_told_ground = 1;
}
static uint32_t caller(const uint32_t *sp)              /* the first address on the stack that follows a call of a thunk of the SGL in the game's code */
{
    for (int i = 0; i < 160; i++) {
        const uint32_t v = sp[i];
        if (v < 0x401010 || v >= 0x638000 || AT(uint8_t, v - 5) != 0xe8) continue;
        const uint32_t to = v + AT(int32_t, v - 4);
        if (to >= 0x4bb000 && to < 0x4bbc00) return v;
    }
    return 0;
}
static void copy_call(uint32_t src, int src_w, int from, const target *t, int sx, int sy, int dx, int dy, int w, int h)
{
    m_call *c = room(sizeof *c);
    if (c) *c = (m_call){ .tag = M_CALL, .entry = E_COPY, .dst = t->at, .dst_w = t->w, .dst_h = t->h, .src = src, .src_w = src_w, .from = from, .sx = sx, .sy = sy, .sw = w, .sh = h, .dx = dx, .dy = dy, .w = w, .h = h, .colour = ~0u };
}
/* ---- the zoomed town ---- */
enum { LABELS = 4096 };
static struct { m_call c; int id; } *g_label; static int g_labels;       /* what is written on the town: drawn over it afterwards, in its usual size */
static int g_town_w, g_town_h;                          /* of the town's own target; the view itself is a little larger while scroll.c walks over its cells */
static int32_t g_clip_was[5]; static uint32_t g_size_was;
static target *own(uint32_t object)
{
    const surf f = { object, 0, g_town_w * 4, g_town_w, g_town_h };
    const int i = find(object, object);
    if (i >= 0 && (g_target[i].w != f.w || g_target[i].h != f.h)) unaim(i);
    return aim(object, &f);
}
static target *world(void) { return own(WORLD); }
static int letters_of(uint32_t object) { for (int i = 0; i < FONTS; i++) { const uint32_t o = U32(0x6dcd28 + 168 * i + 0x98); if (o && U32(o + 0x1c) == object) return 1; } return 0; }
static void labels(const target *to)                    /* what belongs together moves together: its middle goes where the zoom puts it */
{
    const int *v = AT(int *, 0x6e51ac); const dp_zoom_state *q = &dp_zoom;
    for (int i = 0; i < g_labels; i++) {
        const int id = g_label[i].id;
        if (!id) continue;
        int x0 = INT32_MAX, y0 = x0, x1 = INT32_MIN, y1 = x1;
        for (int j = i; j < g_labels; j++) if (g_label[j].id == id) { const m_call *c = &g_label[j].c; x0 = min(x0, c->dx); y0 = min(y0, c->dy); x1 = max(x1, c->dx + c->w); y1 = max(y1, c->dy + c->h); }
        const double z = q->test ? 1 : q->z;
        int dx = (int)floor(q->x + ((x0 + x1) * 0.5 - v[5] - q->cx) * z - (x1 - x0) * 0.5 + 0.5) - x0, dy = (int)floor(q->y + ((y0 + y1) * 0.5 - v[6] - q->cy) * z - (y1 - y0) * 0.5 + 0.5) - y0;
        if (id < 5 && z != 1) dx = max(q->x - x0, min(dx, q->x + q->w - x1)), dy = max(q->y - y0, min(dy, q->y + q->h - y1));       /* a tooltip stays inside */
        for (int j = i; j < g_labels; j++) if (g_label[j].id == id) {
            m_call *o = room(sizeof *o);
            if (!o) return;
            *o = g_label[j].c; g_label[j].id = 0;
            o->dst = to->at; o->dst_w = to->w; o->dst_h = to->h; o->dx += dx; o->dy += dy;
            o->clip = 1; o->cx = q->x; o->cy = q->y; o->cw = q->w; o->ch = q->h;
        }
    }
    g_labels = 0;
}
/* What the SGL clips by while a zoomed view draws: the rectangle instead of the clipper, which knows the screen only; and the secondary surface says it is so large: only its size is looked at, nobody writes to it */
static void clip_to(int x0, int y0, int x1, int y1, uint32_t w, uint32_t h)
{
    int32_t *clip = (int32_t *)(uintptr_t)SGL(0x506e758);
    clip[0] = x0; clip[1] = y0; clip[2] = x1; clip[3] = y1; I32(SGL(0x506e898)) = 1; U32(U32(SGL(0x5080b38)) + 0x20) = w | h << 16;
}
static void clip_to_view(const int *v) { clip_to(v[5], v[6], v[5] + v[11], v[6] + v[12], v[5] + v[11], v[6] + v[12]); }
static void clip_keep(void) { memcpy(g_clip_was, (void *)(uintptr_t)SGL(0x506e758), 16); g_clip_was[4] = I32(SGL(0x506e898)); g_size_was = U32(U32(SGL(0x5080b38)) + 0x20); }
static void clip_back(void) { memcpy((void *)(uintptr_t)SGL(0x506e758), g_clip_was, 16); I32(SGL(0x506e898)) = g_clip_was[4]; U32(U32(SGL(0x5080b38)) + 0x20) = g_size_was; }
static int view_scale(void)                             /* so many pixels of the card for one of the view's: as many as the screen shows, if there is room */
{
    const dp_zoom_state *q = zoomed(); const uint32_t n = (uint32_t)g_town_w * g_town_h * (dp_sea.on ? 2 : 1) + (dp_sea.on ? 0 : 4064 * 64 + 8 * g_target[0].w * 2);        /* the sea map: over black and over white; the town: a place for the ripples */
    if (!g_fine || q->test) return 1;
    /* .. on a chip that has to save, as the monitor shows, not as the picture N times the game's: at 65 % on the Steam Deck that is 1 and not 2, 5 W and not 11 */
    int s = max(1, min((int)ceil(card.frugal ? q->z * g_ratio - 0.1 : q->z * g_scale - 0.01), card.view_limit ? card.view_limit : SCALES));
    while (s > 1 && (uint64_t)n * s * s > g_view) s--;
    return s;
}
static void start_world(const int *v)
{
    g_labels = 0; g_town_w = v[5] + v[11]; g_town_h = v[6] + v[12];
    g_view_scale = view_scale();
    if (!g_label) g_label = VirtualAlloc(NULL, LABELS * sizeof *g_label, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    const target *t = g_on && listening() ? world() : NULL;
    if (t && g_fine) {
        const uint32_t at = t->at; const target *u = dp_sea.on ? own(WHITE) : NULL;
        m_view *r = find(WORLD, WORLD) >= 0 ? room(sizeof *r) : NULL;
        if (r) *r = (m_view){ .tag = M_VIEW, .scale = !dp_sea.on || u ? g_view_scale : 1, .world = at, .white = u ? u->at : ~0u, .w = g_town_w, .h = g_town_h };
    }
    if (t) t = world();
    if (t) black(t);
}
static int show_world(target *to)                       /* into its place on the secondary surface; *to: that */
{
    const dp_zoom_state *q = zoomed(); const int *v = dp_sea.on ? AT(int *, 0x6cbdd8) : AT(int *, 0x6e51ac);
    if (!g_on || !listening()) return 0;
    const uint32_t screen = U32(SGL(0x5080b38)); const surf f = look(screen);
    const target *t = aim(screen, &f), *from;
    if (t) *to = *t;
    if (!t || !(from = world())) { broken("no place for the town"); return 0; }
    m_world *w = room(sizeof *w);
    if (!w) return 0;
    static int filter = -1;
    if (filter < 0) filter = om_get_int("dev", "zoom-filter", 0);
    *w = (m_world){ .tag = M_WORLD, .filter = card.frugal && g_view_scale >= q->z * g_ratio - 0.1 ? 1 : filter, .dst = to->at, .dst_w = to->w, .dst_h = to->h, .src = from->at, .src_w = from->w, .src_h = from->h, .x = q->x, .y = q->y, .w = q->w, .h = q->h,
                    .x0 = v[5], .y0 = v[6], .x1 = from->w, .y1 = from->h, .cx = v[5] + q->cx, .cy = v[6] + q->cy, .step = q->test ? 1 : 1 / q->z };
    return 1;
}
void dp_mirror_world(int begin)
{
    const int *v = AT(int *, 0x6e51ac); target to;
    if (begin) {
        clip_keep();
        if (!dp_zoom.test) clip_to_view(v);
        dp_zoom.world = 1;
        start_world(v);
        return;
    }
    dp_zoom.world = 0;
    clip_back();
    if (show_world(&to)) labels(&to);
}

/* ---- the zoomed sea map ----
 * SEA_GROUND: as the town.  SEA_MARKS: what keeps its size goes straight to the screen, its middle where the zoom puts it, or, between dp_mirror_flat(1) and (0), where the game has put it.
 * SEA_ABOVE: ships, storms and clouds are zoomed again, but lie over marks.  They are collected and drawn twice, over black and over white: every blend of the SGL is "so much of its own + so much of
 * what is below", and the two pictures say both (m_world.over).  Only in the cells of 64 x 64 that something is drawn into */
enum { CELL = 64, SPILL = 3 };                          /* SPILL: so far the filter looks */
static int g_layer, g_flat, g_shift_x, g_shift_y, g_overs, g_marks; static m_call *g_over; static struct { int16_t x, y, w, h; } g_mark[512];
static int across(double x) { return max(dp_sea.x, min((int)floor(dp_sea.x + (x - AT(int *, 0x6cbdd8)[5] - dp_sea.cx) * dp_sea.z + 0.5), dp_sea.x + dp_sea.w)); }
static int down(double y) { return max(dp_sea.y, min((int)floor(dp_sea.y + (y - AT(int *, 0x6cbdd8)[6] - dp_sea.cy) * dp_sea.z + 0.5), dp_sea.y + dp_sea.h)); }
static void over(const target *to)
{
    static uint8_t cell[64][64]; const int *v = AT(int *, 0x6cbdd8); const int nx = min((g_town_w + CELL - 1) / CELL, 64), ny = min((g_town_h + CELL - 1) / CELL, 64);
    if (!g_overs) return;
    memset(cell, 0, sizeof cell);
    for (int i = 0; i < g_overs; i++) {
        const m_call *c = &g_over[i];
        const int x0 = max(max(c->dx, c->cx) - SPILL, 0) / CELL, y0 = max(max(c->dy, c->cy) - SPILL, 0) / CELL, x1 = (min(c->dx + c->w, c->cx + c->cw) + SPILL - 1) / CELL, y1 = (min(c->dy + c->h, c->cy + c->ch) + SPILL - 1) / CELL;
        for (int y = y0; y <= min(y1, ny - 1); y++) for (int x = x0; x <= min(x1, nx - 1); x++) cell[y][x] = 1;
    }
    const target *t = own(WORLD), a = t ? *t : (target){ 0 }, *u = own(WHITE), b = u ? *u : (target){ 0 };
    if (!t || !u || find(WORLD, WORLD) < 0) { broken("no place for the ships"); return; }
    for (int pass = 0; pass < 4; pass++) {
        if (pass == 1 || pass == 2) {
            for (int i = 0; i < g_overs; i++) { m_call *c = room(sizeof *c); if (!c) return; *c = g_over[i]; c->dst = pass == 1 ? a.at : b.at; c->dst_w = a.w; c->dst_h = a.h; }
            continue;
        }
        for (int y = 0; y < ny; y++) for (int x = 0; x < nx; x++) if (cell[y][x]) {
            int n = 1;
            while (x + n < nx && cell[y][x + n]) n++;
            if (!pass) {
                const int x0 = max(x * CELL - SPILL, 0), y0 = max(y * CELL - SPILL, 0), w = min((x + n) * CELL + SPILL, a.w) - x0, h = min((y + 1) * CELL + SPILL, a.h) - y0;
                paint(&a, x0, y0, w, h, 0xff000000); paint(&b, x0, y0, w, h, 0xffffffff);
            } else {
                const int x0 = across(x * CELL), y0 = down(y * CELL), x1 = across((x + n) * CELL), y1 = down((y + 1) * CELL);
                m_world *w = x0 < x1 && y0 < y1 ? room(sizeof *w) : NULL;
                if (w) *w = (m_world){ .tag = M_WORLD, .dst = to->at, .dst_w = to->w, .dst_h = to->h, .src = a.at, .src_w = a.w, .src_h = a.h, .over = b.at, .x = x0, .y = y0, .w = x1 - x0, .h = y1 - y0,
                    .x0 = v[5], .y0 = v[6], .x1 = a.w, .y1 = a.h, .cx = v[5] + dp_sea.cx + (x0 - dp_sea.x) / dp_sea.z, .cy = v[6] + dp_sea.cy + (y0 - dp_sea.y) / dp_sea.z, .step = 1 / dp_sea.z };
            }
            x += n - 1;
        }
    }
}
static void keeps_size(m_call *c)                       /* onto the screen: the middle (letters and lines: as the picture they lie on) goes where the zoom puts it */
{
    const int *v = AT(int *, 0x6cbdd8); const dp_zoom_state *q = &dp_sea; const uint32_t src = U32(SGL(0x506e980));
    if (c->entry < E_FILL && !letters_of(src)) {
        double x = c->dx + c->w * 0.5, y = c->dy + c->h * 0.5;
        const uint32_t rgb = c->colour & 0xffffff;
        if (q->label && src == q->arrow) y = c->dy + c->h + 8 + (rgb == 0x808080 ? 0 : q->bob);        /* it stands above the ship (whose picture has 8 empty rows there), and rises and falls as high as ever.  Grey: the target of an attack, which stands still */
        else if (q->label) x = c->dx + (rgb == 0x0000ff ? c->w : 0), y = c->dy + c->h;                 /* a flag: the corner beside the ship.  One's own are blue and on the left */
        g_shift_x = (int)floor(q->x + (x - v[5] - q->cx) * q->z - x + 0.5); g_shift_y = (int)floor(q->y + (y - v[6] - q->cy) * q->z - y + 0.5);
    }
    c->dx += g_shift_x; c->dy += g_shift_y; c->clip = 1; c->cx = q->x; c->cy = q->y; c->cw = q->w; c->ch = q->h;
}
static int is_ship(uint32_t src) { for (int i = 0; i < 4; i++) if (dp_sea.sprite[i] == src) return 1; return 0; }
void dp_mirror_sea(int layer)
{
    static target to; static int there;
    const int *v = AT(int *, 0x6cbdd8);
    if (layer == SEA_GROUND) {
        clip_keep(); clip_to_view(v);
        if (!g_over) g_over = VirtualAlloc(NULL, LABELS * sizeof *g_over, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
        g_overs = g_marks = g_flat = there = 0;
        start_world(v);
    } else if (layer != SEA_ABOVE && g_layer == SEA_GROUND) there = show_world(&to);       /* the game has not come to the ships, or not even to the marks: also right */
    if (layer == SEA_END) {
        clip_back();
        if (there && g_on) {
            const surf f = look(U32(SGL(0x5080b38))); const target *t = aim(U32(SGL(0x5080b38)), &f);
            if (t) to = *t, over(&to);
            for (int i = 0; i < g_labels; i++) { m_call *c = room(sizeof *c); if (!c) break; *c = g_label[i].c; c->dst = to.at; c->dst_w = to.w; c->dst_h = to.h; }
        }
        g_labels = 0;
    }
    g_layer = layer; dp_sea.world = layer != SEA_END;
}
void dp_mirror_flat(int on)
{
    g_flat = on;
    if (on) clip_to(dp_sea.x, dp_sea.y, dp_sea.x + dp_sea.w, dp_sea.y + dp_sea.h, g_size_was & 0xffff, g_size_was >> 16); else clip_to_view(AT(int *, 0x6cbdd8));
}
int dp_mirror_mark_at(int x, int y)
{
    for (int i = 0; i < g_marks; i++) if (x >= g_mark[i].x && y >= g_mark[i].y && x < g_mark[i].x + g_mark[i].w && y < g_mark[i].y + g_mark[i].h) return 1;
    return 0;
}
static int sea_call(m_call *c)                          /* 1 = it is not for the view's own target; the call may have been put aside: then its entry is E_COUNT */
{
    const uint32_t src = U32(SGL(0x506e980)); const int letter = c->entry < E_FILL && letters_of(src);
    if (g_layer == SEA_GROUND) return 0;                /* also the circle around a route that is being pulled: 50 pixels of the map, so far it can be pulled */
    if (g_layer == SEA_ABOVE) {
        const int label = dp_sea.label && (c->entry >= E_FILL || !is_ship(src));
        if (label) keeps_size(c);
        if (label && g_labels < LABELS) g_label[g_labels++].c = *c;
        if (!label && g_overs < LABELS && g_over) g_over[g_overs++] = *c;
        c->entry = E_COUNT;
    } else {
        if (!g_flat) keeps_size(c);
        if (c->entry < E_FILL && !letter && g_marks < 512) g_mark[g_marks].x = c->dx, g_mark[g_marks].y = c->dy, g_mark[g_marks].w = c->w, g_mark[g_marks++].h = c->h;
    }
    return 1;
}
static int entry(int e, const uint32_t *sp);
static int __cdecl on_entry(int e, const uint32_t *sp)  /* 1 = the CPU need not draw this */
{
    const dp_zoom_state *q = zoomed();
    const uint32_t dst = U32(SGL(0x506e984)), r = SGL(0x508d058); int out = undrawn(dst);
    if (out && !q->world && dst != ground())            /* the interface beside the town it does draw: parts of it are blended over what an earlier turn has left there */
        out = e < E_FILL && I32(r) >= q->x && I32(r + 4) >= q->y && I32(r) + I32(r + 16) <= q->x + q->w && I32(r + 4) + I32(r + 20) <= q->y + q->h;
    if (g_on) entry(e, sp);
    return out;
}
static int entry(int e, const uint32_t *sp)
{
    const uint64_t t0 = ticks();
    if (!listening()) return 0;
    const uint32_t dst = U32(SGL(0x506e984)), src = U32(SGL(0x506e980)), a = SGL(0x508d000);
    const surf d = look(dst);
    m_call c = { .tag = M_CALL, .entry = e, .mode = AT(uint8_t, a + 0x85), .clip = AT(uint8_t, a + 0x84) != 0, .colour = U32(a + 0x80), .key = U32(a + 0x18),
                 .cx = I32(a + 0x40), .cy = I32(a + 0x44), .cw = I32(a + 0x38), .ch = I32(a + 0x3c) };
    if (e == E_FILL) {
        const uint32_t f = SGL(0x5063de0);
        c.dy = I32(f), c.dx = I32(f + 4), c.h = I32(f + 8), c.w = I32(f + 12);
        c.odd = (d.pixels & 7 ? ODD_START : 0) | (d.pitch & 7 ? ODD_PITCH : 0);
    } else if (e == E_LINE) {
        const uint32_t l = SGL(0x50910d8);
        c.sx = I32(l), c.sy = I32(l + 4), c.sw = I32(l + 8), c.sh = I32(l + 12);
        c.cw = I32(a + 0x48) - c.cx, c.ch = I32(a + 0x4c) - c.cy;
    } else {
        c.sx = I32(a + 0x50), c.sy = I32(a + 0x54), c.dx = I32(a + 0x58), c.dy = I32(a + 0x5c), c.w = I32(a + 0x68), c.h = I32(a + 0x6c);
        c.sw = c.w, c.sh = c.h;
        if (e >= E_STRETCH) c.sw = I32(a + 0x60), c.sh = I32(a + 0x64);
        c.last_column = I32(a + 0x86), c.last_row = I32(a + 0x8a);
        if (c.w <= 0 || c.h <= 0 || (c.clip && (c.dx >= c.cx + c.cw || c.dy >= c.cy + c.ch || c.dx + c.w <= c.cx || c.dy + c.h <= c.cy))) return 0;
    }
    if (dp.renderer == CHECK) c.caller = caller(sp);
    if (g_fine && (dst == ground() || (e < E_FILL && src == ground()))) tell_ground();
    int town = zoomed()->world && dst == U32(SGL(0x5080b38));
    target *t = NULL;
    if (e < E_FILL) {                                   /* the source first: it may have to make room */
        const surf s = look(src); const int palette = U32(a + 0x34) != 0;
        int i = find(src, s.pixels);
        if (i >= 0 && !palette) {
            t = aim(src, &s);
            if (!t) { broken("a target that cannot be read"); return 0; }
            c.src = t->at, c.src_w = t->w, c.from = FROM_TARGET;
        } else {
            const picture *p = source(src, &s, palette ? 1 : 4);
            if (!p) { broken("a picture without a place"); return 0; }
            c.src = p->at, c.src_w = p->w, c.mode = p->font;
            if (palette) c.palette = p->at + p->bytes - 1024;
            if (e == E_PAL_MASK || e == E_PAL_MASK_578) {       /* rare, and nobody says when it changes: goes up with each new address and frame */
                static uint32_t last, last_tick, last_at;
                const uint32_t mask = U32(a + 0x20), bytes = (s.w * s.h + 3) & ~3u;
                if (mask != last || last_tick != g_tick) {
                    if (bytes > RING) { broken("a mask that is too large"); return 0; }
                    const int wrap = g_ring + bytes > M_STORE_BYTES;
                    if (wrap) g_ring = STORE_END;
                    put_rows(M_STORE, last_at = g_ring, mask, s.pitch, s.w, s.h, wrap);
                    g_ring += bytes; last = mask; last_tick = g_tick;
                }
                c.mask = last_at;
            }
        }
    }
    const uint32_t from = t ? t->object : 0;
    if (town && dp_sea.on) {
        town = !sea_call(&c);
        if (c.entry == E_COUNT) return 0;
    } else if (town && e != E_LINE && g_label && g_labels < LABELS) {
        const int id = dp_zoom.label ? dp_zoom.label : e == E_FILL || (e < E_FILL && letters_of(src)) ? dp_zoom_tooltip(c.dx, c.dy, c.w, c.h) : 0;
        if (id) { g_label[g_labels].id = id; g_label[g_labels++].c = c; return 0; }
    }
    t = town ? world() : aim(dst, &d);
    if (!t || (from && from != t->object && find(from, look(from).pixels) < 0)) { broken("a surface without a place"); return 0; }
    c.dst = t->at, c.dst_w = t->w, c.dst_h = t->h;
    if (card.frugal && (dp_zoom.drawing || dp_zoom.world) && dp_zoom.z * g_ratio < 1.5) c.odd |= NEAR_ONE;
    m_call *o = room(sizeof *o);
    if (o) *o = c;
    S.calls++; g_frame_ticks += ticks() - t0;
    return 0;
}
/* Blt_RC goes on to its next rectangle; the one it has just copied to the back buffer is still there */
static void __cdecl on_show(int x, const uint32_t *sp)
{
    (void)x; (void)sp;
    if (!listening()) return;
    const uint64_t t0 = ticks();
    const uint32_t dst = U32(SGL(0x506e984)), src = U32(SGL(0x506e980)), r = SGL(0x506e314);
    if (U32(dst + 4) != 4) { changed(dst); return; }
    const surf s = look(src); const target *t = aim(src, &s), *to = &g_target[0];
    if (!t) { broken("a screen from something else"); return; }
    if (t == to) return;
    const int x0 = max(I32(r), 0), y0 = max(I32(r + 4), 0), x1 = min(I32(r + 8), min(to->w, t->w)), y1 = min(I32(r + 12), min(to->h, t->h));
    if (x0 < x1 && y0 < y1) copy_call(t->at, t->w, FROM_TARGET, to, x0, y0, x0, y0, x1 - x0, y1 - y0);
    g_frame_ticks += ticks() - t0;
}
void dp_mirror_moved(const void *bits, int sx, int sy, int dx, int dy, int w, int h)     /* ddraw.c: a part of the back buffer to another place in it */
{
    if (listening() && (uint32_t)(uintptr_t)bits == g_target[0].pixels) copy_call(g_target[0].at, g_target[0].w, FROM_TARGET, &g_target[0], sx, sy, dx, dy, w, h);
}
void dp_mirror_written(const void *bits) { if (g_on && (uint32_t)(uintptr_t)bits == g_target[0].pixels) g_target[0].stale = 1; }

/* The ripples shift and shade pixels of the locked secondary surface, reading what they have just written: no shader repeats that, so the blocks of 8 x 8 go up.
 * (An object that changes the arguments or the fields 12017, 12018 has to be put back only after this.) */
/* .. but the zoomed town has nothing to be equal to: there the card reckons, from the heights of the field (t[9], rows of width + 2) */
static void zoomed_ripples(const int *t, int ox, int oy, const int *clip)
{
    const int blocks = min(t[11], 4000); const int16_t *b = (const int16_t *)t + 27;
    if (!g_on || !listening() || blocks <= 0) return;
    const target *to = world();
    if (!to) return;
    const uint32_t at = to->at, bytes = (blocks * 81 + 3) & ~3u; const int w = to->w, h = to->h, wrap = g_ring + bytes > M_STORE_BYTES;
    if (wrap) g_ring = STORE_END;
    m_store *s = room(sizeof *s + bytes);
    if (!s) return;
    *s = (m_store){ .tag = M_STORE, .flush = wrap, .at = g_ring, .bytes = bytes };
    uint8_t *p = (uint8_t *)(s + 1);
    for (int k = 0; k < blocks; k++) for (int y = 0; y < 9; y++, p += 9) memcpy(p, (const void *)(uintptr_t)(t[9] + (8 * b[4 * k] + y) * (t[1] + 2) + 8 * b[4 * k - 1]), 9);
    m_ripples *r = room(sizeof *r + blocks * 4);
    if (!r) return;
    *r = (m_ripples){ .tag = M_RIPPLES, .count = blocks, .dst = at, .dst_w = w, .dst_h = h, .heights = g_ring, .x0 = max(clip[0], 0), .y0 = max(clip[1], 0), .x1 = min(clip[2], w), .y1 = min(clip[3], h) };
    g_ring += bytes;
    int16_t *q = (int16_t *)(r + 1);
    for (int k = 0; k < blocks; k++) *q++ = 8 * b[4 * k - 1] - t[12017] - ox, *q++ = 8 * b[4 * k] - t[12018] - oy;
}
static int (__thiscall *ripples_was)(int *t, uint32_t pixels, int ox, int oy, const int *clip, int pitch);
static int __thiscall ripples(int *t, uint32_t pixels, int ox, int oy, const int *clip, int pitch)
{
    if (dp_zoom.on && !dp_zoom.test) { g_told = 1; zoomed_ripples(t, ox, oy, clip); return 0; }        /* the CPU's surface is neither up to date nor large enough */
    const int r = ripples_was(t, pixels, ox, oy, clip, pitch), blocks = t[11];
    if (!g_on || !g_locked || !listening() || look(g_locked).pixels != pixels) return r;
    const uint64_t t0 = ticks();
    const int i = dp_zoom.world ? find(WORLD, WORLD) : find(g_locked, pixels);
    g_told = 1;
    if (i < 0 || g_target[i].stale || blocks <= 0) { if (i < 0) changed(g_locked); return r; }
    if (blocks > 4096) { g_told = 0; return r; }        /* 1 MB: the whole surface instead */
    const target *to = &g_target[i]; const int16_t *b = (const int16_t *)t + 27; uint32_t bytes = 0;
    for (int pass = 0; pass < 2; pass++) {
        m_store *s = NULL; uint8_t *p = NULL; uint32_t at = 0;
        if (pass) {
            if (!bytes) break;
            const int wrap = g_ring + bytes > M_STORE_BYTES;
            if (wrap) g_ring = STORE_END;
            s = room(sizeof *s + bytes);
            if (!s) return r;
            *s = (m_store){ .tag = M_STORE, .flush = wrap, .at = at = g_ring, .bytes = bytes };
            p = (uint8_t *)(s + 1); g_ring += bytes;
        }
        for (int again = 0; again <= pass; again++) for (int k = 0; k < blocks; k++) {           /* pass 1: first all pixels, then all calls */
            const int bx = 8 * b[4 * k - 1] - t[12017] - ox, by = 8 * b[4 * k] - t[12018] - oy;
            const int x0 = max(max(bx, clip[0]), 0), y0 = max(max(by, clip[1]), 0), x1 = min(min(bx + 8, clip[2]), to->w), y1 = min(min(by + 8, clip[3]), to->h), n = (x1 - x0) * 4;
            if (x0 >= x1 || y0 >= y1) continue;
            if (!pass) bytes += n * (y1 - y0);
            else if (!again) for (int y = y0; y < y1; y++, p += n) memcpy(p, (const void *)(uintptr_t)(pixels + y * pitch + x0 * 4), n);
            else copy_call(at, x1 - x0, FROM_STORE, to, 0, 0, x0, y0, x1 - x0, y1 - y0), at += n * (y1 - y0);
        }
    }
    g_frame_ticks += ticks() - t0;
    return r;
}

/* ---- the end of a frame ---- */
static int hook_all(void)
{
    static const struct { uint32_t first; uint8_t n, e; } family[] = { { 0x508d410, 21, E_KEY }, { 0x50931ff, 19, E_STRETCH }, { 0x5097c4a, 3, E_SMOOTH }, { 0x50921fb, 1, E_FILL }, { 0x5091154, 1, E_LINE } };
    static const struct { uint32_t va; void (__cdecl *fn)(int, const uint32_t *); int arg; } other[] = { { 0x501d630, on_lock, 0 }, { 0x501d650, on_unlock, 0 }, { 0x501d610, on_palette, 0 },
        { 0x501d070, on_gone, 0 }, { 0x5012e60, on_gone, 1 }, { 0x50019f0, on_show, 0 } };
    static void *orig[64]; int n = 0;
    uint8_t *code = VirtualAlloc(NULL, 64 * 32, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    DWORD was;                                          /* Steam's library does not call its section of code that writes itself executable, and MinHook looks */
    if (!code || !VirtualProtect((void *)(uintptr_t)SGL(0x508d000), 0xd2ba, PAGE_EXECUTE_READWRITE, &was)) return 0;
    for (int f = 0; f < 5; f++) for (int i = 0; i < family[f].n; i++) {
        const uint8_t *p = (const uint8_t *)(uintptr_t)SGL(family[f].first + 18 * i);
        if (p[0] != 0x60 || p[1] != (f < 3 ? 0xe8 : 0x36)) { om_log("mirror: %x is not what it should be", family[f].first + 18 * i); return 0; }
    }
    for (int f = 0; f < 11; f++) for (int i = 0; i < (f < 5 ? family[f].n : 1); i++, n++) {
        /* pushfd; pushad; push esp; push arg; cld; call fn; add esp, 8; (entries: test eax, eax; jnz L;) popad; popfd; jmp [orig]; L: popad; popfd; ret */
        uint8_t *c = code + n * 32; void *fn = f < 5 ? (void *)on_entry : (void *)other[f - 5].fn; const int arg = f < 5 ? family[f].e + i : other[f - 5].arg;
        const int32_t rel = (int32_t)((uint8_t *)fn - (c + 14)); void **to = &orig[n];
        memcpy(c, "\x9c\x60\x54\x68....\xfc\xe8....\x83\xc4\x08", 17); memcpy(c + 4, &arg, 4); memcpy(c + 10, &rel, 4);
        c += 17;
        if (f < 5) memcpy(c, "\x85\xc0\x75\x08", 4), c += 4;
        memcpy(c, "\x61\x9d\xff\x25....\x61\x9d\xc3", 11); memcpy(c + 4, &to, 4);
        c = code + n * 32;
        if (!om_hook(SGL(f < 5 ? family[f].first + 18 * i : other[f - 5].va), c, to)) return 0;
    }
    return om_hook(SGL(0x5013800), (void *)resize, (void **)&resize_was) && om_hook(0x59e8e0, (void *)ripples, (void **)&ripples_was);
}
void dp_mirror_forgive(void) { g_slow = 0; if (*dp_slow_card) *dp_slow_card = 0, om_set("display", "slow-card", ""); }
int dp_mirror_alive(void) { return g_on; }
unsigned dp_mirror_troubles(void) { return g_troubles; }
int dp_mirror_trusted(void) { return g_on && g_trust; }
void dp_mirror_redraw(void) { g_redraw = 1; redraw(); }
/* The zoom has ended.  A view does not draw below an open window (sgl_sub_clip_rect_4i), and the window is blended over what is there: on the card itself, many times over; on the CPU, which has
 * left the window out meanwhile, something older.  So the card takes over the CPU's surface before the first call of the turn that draws everything */
void dp_mirror_back(void) { if (listening()) changed(U32(SGL(0x5080b38))); dp_mirror_redraw(); }
void dp_mirror_init(void)
{
    g_sharp = om_get_int("dev", "sharp-text", 1);       /* off: the picture of scale N has to be that of scale 1 with every pixel repeated, and `check` compares that too */
    g_patience = om_get_int("dev", "patience", WAIT_MS);    /* for a "card" that is a program: longer */
    g_forced = max(0, min(om_get_int("dev", "mirror-scale", 0), SCALES));
    om_on_frame(redraw);
}
void dp_mirror_sgl(HMODULE m) { g_sgl = m; g_base = (uint32_t)(uintptr_t)m - 0x5000000; }
void dp_mirror_hook(void)                               /* before the first picture, or when the player switches it on: 50 ms on Windows */
{
    if (g_hooks || !dp.renderer || !g_sgl) return;
    const DWORD t = GetTickCount();
    om_hooks_begin();
    g_hooks = hook_all() ? 1 : -1;
    om_hooks_end();
    if (!g_free) g_free = CreateEventA(NULL, FALSE, FALSE, NULL);
    if (g_hooks > 0) om_log("mirror: the hooks are in, %lu ms", GetTickCount() - t);
    else om_log("mirror: the renderer library is not the one it knows: off");
}

int dp_mirror_frame(const void *bits, int pitch, int w, int h, unsigned serial)          /* 1 = the card has this picture and is trusted */
{
    const uint64_t t0 = ticks();
    static uint32_t last;
    const uint32_t b = (uint32_t)(uintptr_t)bits;
    int ok = 0;
    if (g_hooks < 0 || GetCurrentThreadId() != om_thread) return 0;
    if (!dp.renderer) g_on = 0;
    if (!dp.renderer) return 0;
    static int used;                                    /* once the wheel was used the mirror stays: a new beginning takes some pictures */
    if (dp_zoom.on || dp_sea.on) used = 1;
    const int scale = scale_for(w, h), idle = scale == 1 && dp.renderer == AUTO && !dp_zoom.need && !dp_sea.need && !(used && dp_zoom.enabled), blind = zoomed()->on && !zoomed()->test;
    if (g_on) {
        if (g_locked) changed(g_locked), g_locked = 0;
        if (g_epoch != g_wanted) g_on = 0, g_troubles++;
        else if (idle || g_scale != scale || g_fine != fine_now() || g_target[0].pixels != b || g_target[0].w != w || g_target[0].h != h || pitch != w * 4) g_on = 0;          /* another size: anew */
    }
    if (g_on) {
        if (g_target[0].stale) g_target[0].stale = 0, put_rows(M_TARGET, g_target[0].at, b, pitch, w * 4, h, 1);
        const DWORD now = GetTickCount();
        const int trusted = g_trust;
        m_frame *f;
        if (!blind && (dp.renderer == CHECK || !trusted || now - g_checked >= 1000)) {
            g_checked = now;
            const uint64_t before = ticks(), waited = g_waited;
            put_rows(M_TARGET, g_target[2].at, b, pitch, w * 4, h, 1);
            g_waited = waited + ticks() - before;
            if ((f = room(sizeof *f))) *f = (m_frame){ .tag = M_CHECK, .large = dp.renderer == CHECK && !g_sharp, .serial = serial, .frame = om_frame };
        }
        const int hide = dp_zoom_hide() | dp_sea_hide();
        if (!(trusted && hide) && (f = room(sizeof *f))) *f = (m_frame){ .tag = M_FRAME, .serial = serial, .frame = om_frame };
        if (g_on) { send(); g_tick++; ok = trusted; if (!fresh()) g_on = 0; }
        const uint32_t k = card.fonts;
        if (g_on && k >> 8 == (uint32_t)g_epoch && (int)(k & 255) != g_fonts_shown && !g_redraw) g_fonts_shown = k & 255, g_redraw = 1;
        S.frames++;
    }
    if (!g_on && !idle && g_wanted && pitch == w * 4 && g_sgl && U32(SGL(0x5080b38))) {
        dp_mirror_hook();
        if (g_hooks > 0) {
            begin(b, w, h, scale);
            static int said;
            if (g_on && said != scale) said = scale, om_log("mirror: it draws %d x %d, %d times the game's", w * scale, h * scale, scale);
        }
    }
    if (idle && dp_zoom.enabled && g_hooks > 0 && g_wanted && AT(int *, 0x6e51ac) && AT(int *, 0x6e51ac)[12485] > 0) rooms(w, h, 1), prepared(g_room, g_large, 1);      /* so that the first turn of the wheel acts at once */
    if (dp.stats) {
        const uint64_t all = g_frame_ticks + ticks() - t0 - min(g_waited, g_frame_ticks + ticks() - t0);
        g_waited = 0;
        S.ticks += all; S.most = max(S.most, all); g_frame_ticks = 0;
        if (!last) last = GetTickCount();
        static uint64_t since; static LARGE_INTEGER hz, then;
        if (!since) since = ticks(), QueryPerformanceFrequency(&hz), QueryPerformanceCounter(&then);
        if (GetTickCount() - last >= 10000 && S.frames) {
            LARGE_INTEGER n; QueryPerformanceCounter(&n);
            const double us = (n.QuadPart - then.QuadPart) * 1e6 / hz.QuadPart / (double)(ticks() - since);
            const card_state k = card; static card_state o;          /* (written by the other thread: good enough for a log) */
            const uint32_t drawn = max(k.frames - o.frames, 1u);
            om_log("mirror: %u frames, a frame: %.0f us of the game's thread for listening (most %.0f), %u calls, %u KB, %.1f dispatches; %u waits; compared so far %u, different %u, not drawn %u", S.frames, S.ticks * us / S.frames, S.most * us,
                   S.calls / S.frames, (unsigned)(S.bytes / S.frames / 1024), (double)(k.dispatches - o.dispatches) / drawn, S.waits, k.compared, k.wrong, k.skipped);
            o = k; memset(&S, 0, sizeof S); last = GetTickCount();
        }
    }
    return ok;
}

/* In a host (tools/rhost: the recorded games) there is no DirectDraw of ours: there the secondary surface is the screen, and every frame is compared.
 * settings.ini: [dev] mirror = on */
static int (__cdecl *end_was)(void);
static int __cdecl end_of_frame(void)
{
    static unsigned serial;
    if (!g_sgl && GetModuleHandleA("ddraw_Dll.dll")) dp_mirror_sgl(GetModuleHandleA("ddraw_Dll.dll"));
    if (!g_sgl && AT(uint8_t, 0x508d410) == 0x60) g_sgl = (HMODULE)0x5000000;          /* rhost maps it itself */
    const uint32_t s = g_sgl ? U32(SGL(0x5080b38)) : 0;
    if (s) { const surf f = look(s); if (f.pixels) dp_mirror_frame((const void *)(uintptr_t)f.pixels, f.pitch, f.w, f.h, ++serial); }
    return end_was();
}
void om_mirror_host(void)
{
    if (!om_get_int("dev", "mirror", 0)) return;
    dp.renderer = CHECK; dp.stats = 1; dp_mirror_init();
    if (om_hook(0x4b8ff0, (void *)end_of_frame, (void **)&end_was)) dp_present_mirror_only();
}
