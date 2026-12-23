/* record.c: a listener on the SGL's drawing entries. Census of a whole game (census.tsv) and the stream of chosen frames (stream_A.bin, for replay.cpp).
 *
 *   rhost --attach record.dll        reads record.ini beside itself:  window A B  (frames; several lines)   auto N  (up to N times: two frames
 *                                  after a call from a new place, or after the town has scrolled)   rare  (auto: only the first frames of each entry)   full  (the game draws everything in every frame)
 *                                  check  (hashes every source once a frame: which change without a call that says so?)
 *
 * A test program, not part of winmm.dll. The addresses are those of GOG's ddraw_Dll.dll at its own base (0x5000000), where rhost puts it. */
#define __USE_MINGW_ANSI_STDIO 1
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "MinHook.h"
#include "stream.h"

#define U32(a) (*(volatile uint32_t *)(uintptr_t)(a))
#define I32(a) (*(volatile int32_t *)(uintptr_t)(a))
#define SECONDARY U32(0x5080b38)
static char g_dir[MAX_PATH];
static struct { uint32_t a, b; } g_win[16];
static int g_rare, g_check, g_full, g_phase; static uint64_t g_order[4];     /* calls before, inside and behind the draw function of the town or the sea map */
static int g_nwin, g_auto, g_new, g_more;
static uint32_t g_frame, g_scene;
static FILE *g_out;
static int g_rec;

/* ---- tables ---- */
typedef struct { uint32_t key[4]; uint32_t used; uint64_t n[4]; } cell;
typedef struct { cell *c; uint32_t cap, n; } map;
static cell *at(map *m, uint32_t a, uint32_t b, uint32_t c, uint32_t d)
{
    if (m->n * 2 >= m->cap) {
        map o = *m;
        m->cap = o.cap ? o.cap * 2 : 1024; m->c = calloc(m->cap, sizeof *m->c); m->n = 0;
        for (uint32_t i = 0; i < o.cap; i++) if (o.c[i].used) { cell *t = at(m, o.c[i].key[0], o.c[i].key[1], o.c[i].key[2], o.c[i].key[3]); memcpy(t->n, o.c[i].n, sizeof t->n); }
        free(o.c);
    }
    uint32_t h = (a * 2654435761u ^ b * 2246822519u ^ c * 3266489917u ^ d * 668265263u);
    for (h ^= h >> 15; ; h++) {
        cell *t = &m->c[h & (m->cap - 1)];
        if (!t->used) { t->used = 1; t->key[0] = a; t->key[1] = b; t->key[2] = c; t->key[3] = d; m->n++; return t; }
        if (t->key[0] == a && t->key[1] == b && t->key[2] == c && t->key[3] == d) return t;
    }
}
static map g_ops;       /* scene, entry, caller, dst class -> calls, pixels, blits (calls with another rectangle than the one before), frames */
static map g_frames;    /* scene -> frames, calls, dirty pixels, passes */
static map g_src;       /* pixels, w | h << 16, bpp | flags -> uses, first frame, last frame, changes */
static map g_locks;     /* scene, caller, class of surface, write -> count, changed pixels (window only), bytes of the surface */
static map g_hist;      /* scene, what, bucket -> frames */
static map g_state;     /* clip mode etc. of the fills: scene, mode, colour alpha -> count */
static map g_now;       /* this frame: entry, caller, dst class */
static map g_pairs;     /* entry, caller of the whole run */
static map g_early;     /* caller, on the world's part of the screen, scene -> calls before the world is drawn */
static map g_seen;      /* stream: id -> hash */
static map g_used;      /* this frame: pixels of sources -> 1 */
static struct { uint32_t calls, passes, dirty; uint32_t written[16]; int nw, nearly; struct { uint32_t caller, on_world; } early[256]; } F;

static uint32_t hash(const uint8_t *p, uint32_t n)
{
    uint32_t h = 2166136261u; const uint32_t *w = (const uint32_t *)p;
    for (uint32_t i = 0; i < n / 4; i++) h = (h ^ w[i]) * 16777619u, h ^= h >> 13;
    for (uint32_t i = n & ~3u; i < n; i++) h = (h ^ p[i]) * 16777619u;
    return h ? h : 1;
}
static void put(uint32_t tag, const void *a, uint32_t na, const void *b, uint32_t nb)
{
    uint32_t h[2] = { tag, na + nb };
    fwrite(h, 4, 2, g_out); fwrite(a, 1, na, g_out); if (nb) fwrite(b, 1, nb, g_out);
}
static void put_rows(uint32_t tag, const void *head, uint32_t nhead, const uint8_t *p, uint32_t pitch, uint32_t row, uint32_t rows)
{
    uint32_t h[2] = { tag, nhead + row * rows };
    fwrite(h, 4, 2, g_out); fwrite(head, 1, nhead, g_out);
    for (uint32_t y = 0; y < rows; y++) fwrite(p + y * pitch, 1, row, g_out);
}
/* a surface object of the SGL: pixels +18, palette +1c, size +20, stride +28, flags +34, mode +37 */
typedef struct { uint32_t pixels, palette, w, h, pitch, flags, mode; } surf;
static surf look(uint32_t s) { return (surf){ U32(s + 0x18), U32(s + 0x1c), *(uint16_t *)(uintptr_t)(s + 0x20), *(uint16_t *)(uintptr_t)(s + 0x22), U32(s + 0x28), U32(s + 0x34), *(uint8_t *)(uintptr_t)(s + 0x37) }; }
static uint32_t surf_class(uint32_t s) { return s == SECONDARY ? 1 : s < 0x10000 ? 9 : 2; }      /* 1 the secondary, 2 another target */

static uint32_t g_targets[16], g_target_pixels[16]; static int g_ntargets;                 /* objects that were drawn into while recording */
static void picture(uint32_t tag, uint32_t s)
{
    surf f = look(s);
    s_pixels p = { f.pixels, f.w, f.h, 4 };
    put_rows(tag, &p, sizeof p, (uint8_t *)(uintptr_t)f.pixels, f.pitch, f.w * 4, f.h);
}
static void drop(uint32_t s) { for (int i = 0; i < g_ntargets; i++) if (g_targets[i] == s) g_ntargets--, g_targets[i] = g_targets[g_ntargets], g_target_pixels[i] = g_target_pixels[g_ntargets]; }
static void target(uint32_t s)
{
    for (int i = 0; i < g_ntargets; i++) if (g_targets[i] == s) {
        if (g_target_pixels[i] == look(s).pixels) return;
        drop(s); break;
    }
    if (g_ntargets == 16) return;
    g_target_pixels[g_ntargets] = look(s).pixels;
    g_targets[g_ntargets++] = s;
    picture(T_PIXELS, s);                                             /* what it held before: replay starts from there */
}
static int is_target(uint32_t pixels) { for (int i = 0; i < g_ntargets; i++) if (g_target_pixels[i] == pixels) return 1; return 0; }
static void source(uint32_t pixels, uint32_t w, uint32_t h, uint32_t pitch, uint32_t bpp)
{
    if (is_target(pixels)) return;
    uint32_t v = hash((uint8_t *)(uintptr_t)pixels, pitch * h);
    cell *c = at(&g_seen, pixels, w, h, bpp);
    if (c->n[0] == v) return;
    c->n[0] = v;
    s_pixels p = { pixels, w, h, bpp };
    put_rows(T_PIXELS, &p, sizeof p, (uint8_t *)(uintptr_t)pixels, pitch, w * bpp, h);
}

/* the first address on the stack that follows a call in the game's code */
static uint32_t caller(const uint32_t *sp)
{
    for (int i = 0; i < 160; i++) {
        uint32_t v = sp[i];
        if (v < 0x401010 || v >= 0x638000) continue;
        const uint8_t *p = (const uint8_t *)(uintptr_t)v;
        if (p[-5] == 0xe8) { uint32_t to = v + *(int32_t *)(p - 4); if (to >= 0x4bb000 && to < 0x4bbc00) return v; }     /* of one of the thunks */
    }
    return 0;
}

static map g_known;     /* surface object -> hash, palette's hash, 1 = something said that it changes, pixels */
static void told(uint32_t object) { if (g_check && object) at(&g_known, object, 0, 0, 0)->n[2] = 1; }
static void __cdecl on_make(int x, const uint32_t *sp) { (void)x; told(sp[6]); }      /* the constructor of all surfaces: ecx */
static void check(uint32_t object, const surf *f, uint32_t who)
{
    cell *c = at(&g_known, object, 0, 0, 0);
    if (c->n[3] != f->pixels) c->n[2] = 1;
    const uint32_t h = hash((uint8_t *)(uintptr_t)f->pixels, f->pitch * f->h), p = f->palette ? hash((uint8_t *)(uintptr_t)f->palette, 1024) : 0;
    if (c->n[0] && (c->n[0] != h || c->n[1] != p)) at(&g_hist, c->n[2] ? 1 : 0, 6, c->n[0] != h, who)->n[0]++;
    c->n[0] = h; c->n[1] = p; c->n[2] = 0; c->n[3] = f->pixels;
}
/* 0x5013800 gives a surface its pixels, often at an address that another one has just left */
static int (__fastcall *resize_was)(uint32_t s, int edx, int w, int h, int c);
static int __fastcall resize(uint32_t s, int edx, int w, int h, int c) { const int r = resize_was(s, edx, w, h, c); told(s); return r; }
static s_op g_last;
static void __cdecl on_entry(int e, const uint32_t *sp)
{
    s_op o = { .entry = e, .dst = 0, .colour = U32(0x508d080), .key = U32(0x508d018), .mode = *(uint8_t *)0x508d085, .clip = *(uint8_t *)0x508d084 != 0,
               .cx = I32(0x508d040), .cy = I32(0x508d044), .cw = I32(0x508d038), .ch = I32(0x508d03c), .caller = caller(sp) };
    uint32_t dst = U32(0x506e984), src = U32(0x506e980);
    surf d = look(dst), s = { 0 };
    o.dst = d.pixels;
    if (e == E_FILL) {
        o.dy = I32(0x5063de0), o.dx = I32(0x5063de4), o.h = I32(0x5063de8), o.w = I32(0x5063dec);
        int x0 = o.clip && o.dx < o.cx ? o.cx : o.dx; o.odd = ((d.pixels + d.pitch * 0 + x0 * 4) & 7) != 0;
    } else if (e == E_LINE) {
        o.sx = I32(0x50910d8), o.sy = I32(0x50910dc), o.sw = I32(0x50910e0), o.sh = I32(0x50910e4);
        o.dx = min(o.sx, o.sw), o.dy = min(o.sy, o.sh), o.w = abs(o.sx - o.sw) + 1, o.h = abs(o.sy - o.sh) + 1;
    } else {
        o.sx = I32(0x508d050), o.sy = I32(0x508d054), o.dx = I32(0x508d058), o.dy = I32(0x508d05c), o.w = I32(0x508d068), o.h = I32(0x508d06c);
        o.sw = o.w, o.sh = o.h;
        if (e >= E_STRETCH) o.sw = I32(0x508d060), o.sh = I32(0x508d064);
        o.last_column = I32(0x508d086), o.last_row = I32(0x508d08a);
        s = look(src); o.src = U32(0x508d024); o.palette = U32(0x508d034);
        if (e == E_PAL_MASK || e == E_PAL_MASK_578) o.mask = U32(0x508d020);
    }
    int x0 = o.dx, y0 = o.dy, x1 = o.dx + o.w, y1 = o.dy + o.h;
    if (o.clip) x0 = max(x0, o.cx), y0 = max(y0, o.cy), x1 = min(x1, o.cx + o.cw), y1 = min(y1, o.cy + o.ch);
    int64_t area = x1 > x0 && y1 > y0 ? (int64_t)(x1 - x0) * (y1 - y0) : 0;
    if (e == E_LINE && area) area = max(o.w, o.h);
    if (o.src) {
        cell *c = at(&g_src, o.src, s.w | s.h << 16, (o.palette ? 1 : 4) | (s.flags & 0xffff) << 8 | s.mode << 24, 0);
        if (!c->n[0]) c->n[1] = g_frame;
        c->n[0]++; c->n[2] = g_frame;
        if (!at(&g_used, o.src, s.pitch * s.h, 0, 0)->n[0]++ && g_check) check(src, &s, o.caller);
        for (int i = 0; i < F.nw; i++) if (F.written[i] == o.src) { F.passes++; F.nw = 0; break; }      /* reads what was drawn before: the GPU has to finish that first */
    }
    if (area) told(dst);
    if (area) { int i = 0; while (i < F.nw && F.written[i] != o.dst) i++; if (i == F.nw && i < 16) F.written[F.nw++] = o.dst; }
    int again = o.entry == g_last.entry && o.src == g_last.src && o.sx == g_last.sx && o.sy == g_last.sy && o.dx == g_last.dx && o.dy == g_last.dy && o.w == g_last.w && o.h == g_last.h && o.caller == g_last.caller;
    g_last = o;
    F.calls++; g_order[g_phase]++;
    if (!g_phase && area && F.nearly < 256) F.early[F.nearly].caller = o.caller, F.early[F.nearly++].on_world = x0 < I32(0x6dab4c) - 284 && y1 > 42;
    cell *c = at(&g_pairs, e, g_rare ? 0 : o.caller, 0, 0);
    if (g_rare ? area && c->n[0]++ < 200 && c->n[1] != g_frame && g_auto > 0 && c->n[2]++ < 3 : !c->n[0]++) g_new = 1;
    c->n[1] = g_frame;
    c = at(&g_now, e, o.caller, surf_class(dst), 0);
    c->n[0]++; c->n[1] += area; c->n[2] += !again;
    if (e == E_FILL || e == E_LINE) at(&g_state, e, o.mode, o.colour >> 24, o.caller)->n[0]++;
    else at(&g_state, e, (o.sw != o.w) | (o.sh != o.h) << 1 | (o.w < o.sw || o.h < o.sh) << 2, s.mode | (s.flags & 0xff) << 8, o.colour == 0xffffffff)->n[0]++;
    if (!g_rec) return;
    target(dst);
    if (o.src) source(o.src, s.w, s.h, s.pitch, o.palette ? 1 : 4);
    if (o.mask) source(o.mask, s.w, s.h, s.pitch, 1);
    if (o.palette) {
        cell *p = at(&g_seen, o.palette, 0, 0, 0); uint32_t v = hash((uint8_t *)(uintptr_t)o.palette, 1024);
        if (p->n[0] != v) { p->n[0] = v; put(T_PALETTE, &o.palette, 4, (void *)(uintptr_t)o.palette, 1024); }
    }
    put(T_OP, &o, sizeof o, NULL, 0);
}

/* ---- hooks: a stub per place that calls one of ours with the stack and goes on in the original ---- */
static uint8_t *g_code; static int g_ncode;
static void *g_orig[128];
static int stub(uint32_t va, void *fn, int arg)
{
    uint8_t *c = g_code + g_ncode * 32, *p = c;
    *p++ = 0x9c; *p++ = 0x60;                                         /* pushfd; pushad */
    *p++ = 0x54;                                                      /* push esp */
    *p++ = 0x68; memcpy(p, &arg, 4); p += 4;                          /* push arg */
    *p++ = 0xfc;                                                      /* cld */
    *p++ = 0xe8; int32_t r = (int32_t)((uint8_t *)fn - (p + 4)); memcpy(p, &r, 4); p += 4;
    *p++ = 0x83; *p++ = 0xc4; *p++ = 8; *p++ = 0x61; *p++ = 0x9d;     /* add esp, 8; popad; popfd */
    void **to = &g_orig[g_ncode]; *p++ = 0xff; *p++ = 0x25; memcpy(p, &to, 4);
    if (MH_CreateHook((void *)(uintptr_t)va, c, to) != MH_OK || MH_EnableHook((void *)(uintptr_t)va) != MH_OK) return 0;
    g_ncode++;
    return 1;
}
#define ARG(sp, i) ((sp)[9 + 1 + (i)])                                /* behind pushad, the flags and the return address */
static uint32_t object(uint32_t s) { int32_t i = (int32_t)s; return i == -1 || i == -4 ? SECONDARY : i <= 0 ? 0 : s; }

static uint32_t *g_calm, *g_same; static uint8_t *g_before; static uint32_t g_before_of;
static struct { uint32_t s, caller; } g_held[8]; static int g_nheld;
static void __cdecl on_lock(int x, const uint32_t *sp)
{
    (void)x;
    uint32_t s = object(ARG(sp, 0)), write = ARG(sp, 2) >> 1 & 1, who = caller(sp + 9);
    if (!s) return;
    surf f = look(s);
    cell *c = at(&g_locks, g_scene, who, surf_class(s), write);
    c->n[0]++; c->n[2] = f.pitch * f.h; c->n[3] = f.w | f.h << 16;
    if (write) told(s);
    if (write) for (uint32_t i = 0; i < g_src.cap; i++) if (g_src.c[i].used && g_src.c[i].key[0] == f.pixels) g_src.c[i].n[3]++;
    if (g_nheld < 8) g_held[g_nheld].s = s, g_held[g_nheld++].caller = who;
    if (g_rec && write && f.pitch == f.w * 4 && f.pixels && !f.palette) {
        target(s);
        free(g_before); g_before = malloc(f.pitch * f.h); g_before_of = s;
        memcpy(g_before, (void *)(uintptr_t)f.pixels, f.pitch * f.h);
    }
}
static void __cdecl on_unlock(int x, const uint32_t *sp)
{
    (void)x;
    uint32_t s = object(ARG(sp, 0)), who = 0;
    for (int i = 0; i < g_nheld; i++) if (g_held[i].s == s) { who = g_held[i].caller; g_held[i] = g_held[--g_nheld]; break; }
    if (!g_before || g_before_of != s) return;
    surf f = look(s);
    const uint32_t *now = (uint32_t *)(uintptr_t)f.pixels, *old = (uint32_t *)g_before;
    int x0 = f.w, y0 = f.h, x1 = -1, y1 = -1; uint32_t n = 0;
    for (int y = 0; y < (int)f.h; y++) for (int i = 0; i < (int)f.w; i++) if (now[y * f.w + i] != old[y * f.w + i]) { n++; x0 = min(x0, i); x1 = max(x1, i); y0 = min(y0, y); y1 = max(y1, y); }
    if (g_calm) {
        uint32_t other = 0, far_ = 0;
        for (uint32_t i = 0; i < f.w * f.h; i++) if ((now[i] ^ g_calm[i]) & 0xffffff) { other++; for (int k = 0; k < 24; k += 8) if (abs((int)(now[i] >> k & 255) - (int)(g_calm[i] >> k & 255)) > 8) { far_++; break; } }
        for (uint32_t i = 0; i < f.w * f.h; i++) if ((now[i] ^ g_same[i]) & 0xffffff) at(&g_hist, g_scene, 4, 0, 0)->n[0]++;
        cell *c = at(&g_hist, g_scene, 3, 0, 0); c->n[0]++; c->n[1] += n; c->n[2] += other; c->n[3] += far_;
        free(g_calm); g_calm = NULL;
    }
    if (n && g_rec) {
        s_upload u = { f.pixels, x0, y0, x1 - x0 + 1, y1 - y0 + 1 };
        put_rows(T_UPLOAD, &u, sizeof u, (uint8_t *)(now + y0 * f.w + x0), f.pitch, u.w * 4, u.h);
    }
    at(&g_locks, g_scene, who, surf_class(s), 1)->n[1] += n;
    free(g_before); g_before = NULL;
}
static void __cdecl on_free(int x, const uint32_t *sp) { (void)x; told(ARG(sp, 0)); drop(ARG(sp, 0)); at(&g_locks, g_scene, caller(sp + 9), 5, 0)->n[0]++; }
static void __cdecl on_shift(int x, const uint32_t *sp)
{
    (void)x;
    at(&g_locks, g_scene, caller(sp + 9), 3, 0)->n[0]++; g_new = 1;
    if (g_rec) put(T_SHIFT, &ARG(sp, 0), 24, NULL, 0);
}
static void __cdecl on_show(int x, const uint32_t *sp)               /* Blt_RC goes to its next rectangle; the one it has just copied from the secondary to the back buffer is still there */
{
    (void)x; (void)sp;
    const int32_t x0 = max(I32(0x506e314), 0), y0 = max(I32(0x506e318), 0), x1 = min(I32(0x506e31c), I32(0x6dab4c)), y1 = min(I32(0x506e320), I32(0x6dab44));
    if (x1 <= x0 || y1 <= y0) return;
    const s_shift s = { x0, y0, x0, y0, x1 - x0, y1 - y0 };
    F.dirty += s.w * s.h;
    if (g_rec) put(T_SHOW, &s, sizeof s, NULL, 0);
}
static void __cdecl on_palette(int x, const uint32_t *sp) { (void)x; told(ARG(sp, 0)); at(&g_locks, g_scene, caller(sp + 9), 4, 0)->n[0]++; }
typedef char (__fastcall *draw_fn)(void *view, int edx, int a, int b, int c, int d);
static draw_fn town_was, sea_was;
static char world(draw_fn was, void *v, int edx, int a, int b, int c, int d) 
{
    const int before = g_phase; const uint32_t n = F.calls;
    if (g_phase != 1) g_phase = g_phase == 2 ? 3 : 1;
    const char r = was(v, edx, a, b, c, d);
    if (F.calls == n) g_phase = before;                               /* hidden: only one of the two draws */
    else if (g_phase == 1) g_phase = 2;
    return r;
}
static char __fastcall town(void *v, int edx, int a, int b, int c, int d) { g_scene |= 1; return world(town_was, v, edx, a, b, c, d); }
static char __fastcall sea(void *v, int edx, int a, int b, int c, int d) { return world(sea_was, v, edx, a, b, c, d); }
static void __cdecl on_mark(int bit, const uint32_t *sp) { (void)sp; g_scene |= bit; }

/* water_ripple_apply_to_surface reads the pixel it moves from the surface it is writing to, so some were changed a moment before. How many would differ if it
 * read from a copy, as a shader does?  Its loops again (0x59e8e0), on the copy made at the lock. */
static void __cdecl on_ripple(int bit, const uint32_t *sp)
{
    const uint8_t *t = (uint8_t *)(uintptr_t)sp[6];                   /* ecx */
    const int blocks = *(int32_t *)(t + 44);
    g_scene |= bit;
    if (blocks <= 0) return;
    static int seen; if (seen++ % 40 == 0) g_new = 1;
    cell *c = at(&g_hist, g_scene, 2, 0, 0); c->n[0]++; c->n[1] += blocks;
    free(g_calm); g_calm = NULL;
    if (!g_before) return;
    const surf f = look(g_before_of); const int32_t *clip = (int32_t *)(uintptr_t)ARG(sp, 3);
    const int ox = *(int32_t *)(t + 12017 * 4), oy = *(int32_t *)(t + 12018 * 4), pitch = *(int32_t *)(t + 4) + 2;
    const uint8_t *height = (uint8_t *)(uintptr_t)*(uint32_t *)(t + 36), *limit = (uint8_t *)0x6e52c7;
    g_calm = malloc(f.pitch * f.h); memcpy(g_calm, g_before, f.pitch * f.h);
    free(g_same); g_same = malloc(f.pitch * f.h); memcpy(g_same, g_before, f.pitch * f.h);
    for (int own = 0; own < 2; own++) {                                /* 1: in place, as the game does it; must give the game's picture, or these loops are wrong */
    const int16_t *b = (int16_t *)(t + 54);
    uint32_t *out = own ? g_same : g_calm; const uint8_t *in = own ? (uint8_t *)g_same : g_before;
    for (int i = 0; i < blocks; i++, b += 4) {
        const int bx = 8 * b[-1] - ox, by = 8 * b[0] - oy;
        for (int y = max(by, clip[1]); y < min(by + 8, clip[3]); y++) for (int x = max(bx, clip[0]); x < min(bx + 8, clip[2]); x++) {
            const uint8_t *h = height + ox + x + pitch * (y + oy);
            const int down = h[pitch] - h[0], fx = x + 2 * ((h[1] - h[0]) / 4), fy = y + down / 2;
            if (fx < 0 || fy < 0 || fx >= (int)f.w || fy >= (int)f.h) continue;
            const uint8_t *from = in + fy * f.pitch + fx * 4; uint8_t *to = (uint8_t *)(out + y * f.w + x);
            for (int k = 0; k < 3; k++) to[k] = limit[from[k] - down];
        }
    }
    }
}
static uint32_t bucket(uint32_t v) { uint32_t b = 0; while (v) v >>= 1, b++; return b; }
static void dump(FILE *f, const char *name, map *m)
{
    for (uint32_t i = 0; i < m->cap; i++) if (m->c[i].used) {
        cell *c = &m->c[i];
        fprintf(f, "%s\t%x\t%x\t%x\t%x\t%llu\t%llu\t%llu\t%llu\n", name, c->key[0], c->key[1], c->key[2], c->key[3], c->n[0], c->n[1], c->n[2], c->n[3]);
    }
}
static void __cdecl on_frame(int x, const uint32_t *sp);
static int g_ready;
static void hook_sgl(void)
{
    static const struct { uint32_t first; int n, e; } fam[] = { { 0x508d410, 21, E_KEY }, { 0x50931ff, 19, E_STRETCH }, { 0x5097c4a, 3, E_SMOOTH }, { 0x50921fb, 1, E_FILL }, { 0x5091154, 1, E_LINE } };
    int ok = 0;
    for (int k = 0; k < 5; k++) for (int i = 0; i < fam[k].n; i++) ok += stub(fam[k].first + 18 * i, on_entry, fam[k].e + i);
    ok += stub(0x501d630, on_lock, 0); ok += stub(0x501d650, on_unlock, 0); ok += stub(0x501d610, on_palette, 0);
    ok += stub(0x501d070, on_free, 0); ok += stub(0x5012e60, on_make, 0); ok += stub(0x500f340, on_shift, 0); ok += stub(0x50019f0, on_show, 0);
    MH_CreateHook((void *)0x5013800, resize, (void **)&resize_was); MH_EnableHook((void *)0x5013800);
    char p[MAX_PATH + 32]; snprintf(p, sizeof p, "%s\\hooks.txt", g_dir);
    FILE *f = fopen(p, "w"); fprintf(f, "%d of 52 places\n", ok); fclose(f);
}
static void __cdecl on_frame(int x, const uint32_t *sp)              /* the entry of end_of_frame: everything is drawn, nothing copied yet */
{
    (void)x; (void)sp;
    if (!g_ready) { if (U32(0x5080b38) && *(uint8_t *)0x508d410 == 0x60) hook_sgl(), g_ready = 1; return; }
    if (g_rec) { for (int i = 0; i < g_ntargets; i++) picture(T_PICTURE, g_targets[i]); }
    uint32_t sc = g_scene | (U32(0x6dab4c) > 800 ? 0x1000 : 0);
    for (uint32_t i = 0; i < g_now.cap; i++) if (g_now.c[i].used) {
        cell *n = &g_now.c[i], *c = at(&g_ops, sc, n->key[0], n->key[1], n->key[2]);
        c->n[0] += n->n[0]; c->n[1] += n->n[1]; c->n[2] += n->n[2]; c->n[3]++;
    }
    uint32_t sources = 0, bytes = 0;
    for (uint32_t i = 0; i < g_used.cap; i++) if (g_used.c[i].used) sources++, bytes += g_used.c[i].key[1];
    cell *c = at(&g_frames, sc, 0, 0, 0);
    c->n[0]++; c->n[1] += F.calls; c->n[2] += F.dirty; c->n[3] += F.passes;                              /* (dirty: of the frame before) */
    c = at(&g_frames, sc, 1, 0, 0); c->n[0] += sources; c->n[1] += bytes; if (F.calls > c->n[2]) c->n[2] = F.calls; if (F.passes > c->n[3]) c->n[3] = F.passes;
    at(&g_hist, sc, 0, bucket(F.calls), 0)->n[0]++; at(&g_hist, sc, 1, bucket(F.dirty / 1024), 0)->n[0]++;
    if (g_now.c) memset(g_now.c, 0, g_now.cap * sizeof(cell)), g_now.n = 0;
    if (g_used.c) memset(g_used.c, 0, g_used.cap * sizeof(cell)), g_used.n = 0;
    g_frame++; if (g_phase) for (int i = 0; i < 4; i++) at(&g_hist, sc, 5, i, 0)->n[0] += g_order[i];
    if (g_phase) for (int i = 0; i < F.nearly; i++) at(&g_early, F.early[i].caller, F.early[i].on_world, sc, 0)->n[0]++;
    memset(g_order, 0, sizeof g_order); g_phase = 0; memset(&F, 0, sizeof F);
    if (g_full) *(volatile uint32_t *)0x6dcb94 = 1;
    if (g_frame % 500 == 0) {
        char p[MAX_PATH + 32]; snprintf(p, sizeof p, "%s\\census.tsv", g_dir);
        FILE *f = fopen(p, "w");
        fprintf(f, "end\t%x\t0\t0\t0\t%u\t0\t0\t0\n", 0, g_frame);
        dump(f, "ops", &g_ops); dump(f, "frames", &g_frames); dump(f, "src", &g_src); dump(f, "locks", &g_locks); dump(f, "hist", &g_hist); dump(f, "state", &g_state); dump(f, "early", &g_early);
        fclose(f);
    }
    int in = 0;
    for (int i = 0; i < g_nwin; i++) if (g_frame >= g_win[i].a && g_frame < g_win[i].b) in = 1;
    if (g_more) g_more--, in = g_more > 0;
    else if (g_new && g_auto > 0) g_auto--, g_more = 3, in = 1;
    if (!g_more) g_new = 0;
    if (in && !g_rec) { char p[MAX_PATH + 32]; snprintf(p, sizeof p, "%s\\stream_%u.bin", g_dir, g_frame); g_out = fopen(p, "wb"); g_ntargets = 0; if (g_seen.c) memset(g_seen.c, 0, g_seen.cap * sizeof(cell)), g_seen.n = 0; }
    if (!in && g_rec) fclose(g_out);
    g_rec = in;
    if (g_rec) { s_frame s = { g_frame, g_scene }; put(T_FRAME, &s, sizeof s, NULL, 0); }
    g_scene = 0;
}

void Start(void)
{
    char p[MAX_PATH + 32], line[128]; snprintf(p, sizeof p, "%s\\record.ini", g_dir);
    FILE *f = fopen(p, "r");
    while (f && fgets(line, sizeof line, f)) if (sscanf(line, "auto %d", &g_auto) == 1) continue; else if (!strncmp(line, "full", 4)) g_full = 1; else if (!strncmp(line, "rare", 4)) g_rare = 1; else if (!strncmp(line, "check", 5)) g_check = 1; else if (g_nwin < 16 && sscanf(line, "window %u %u", &g_win[g_nwin].a, &g_win[g_nwin].b) == 2) g_nwin++;
    if (f) fclose(f);
    MH_Initialize();
    g_code = VirtualAlloc(NULL, 128 * 32, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    stub(0x4b8ff0, on_frame, 0);
    MH_CreateHook((void *)0x588880, town, (void **)&town_was); MH_EnableHook((void *)0x588880);      /* town_view_draw */
    MH_CreateHook((void *)0x44ab70, sea, (void **)&sea_was); MH_EnableHook((void *)0x44ab70);        /* ui_nav_map_draw */
    stub(0x610709, on_mark, 2);          /* a sea battle, inside it */
    stub(0x44cbf0, on_mark, 4);          /* the sea map's ships */
    stub(0x59e8e0, on_ripple, 8);          /* ripples */
    stub(0x465ba0, on_mark, 16);        /* a room */
}
BOOL WINAPI DllMain(HINSTANCE h, DWORD why, LPVOID r)
{
    (void)r;
    if (why == DLL_PROCESS_ATTACH) { GetModuleFileNameA(h, g_dir, MAX_PATH); *strrchr(g_dir, '\\') = 0; }
    return TRUE;
}
