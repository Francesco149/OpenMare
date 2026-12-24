/* mirror_check.h: part of shader_check.cpp: the mirror's compute shader (display/mirror.hlsl, by way of mirror_card.cpp) against the C of the SGL's drawing code
 * (src/p3/manual/sgl_*.c, itself equal to the original's by tools/port/native.py), on random pictures and random calls, all 32 bits of every pixel; then how long a frame
 * like the town's takes.  Nothing in here comes from the game. */
#include <stdarg.h>
#include <string.h>
#include "mirror_card.cpp"

extern "C" void om_log(const char *f, ...) { va_list a; va_start(a, f); vprintf(f, a); va_end(a); printf("\n"); }
extern "C" int om_get_int(const char *, const char *, int d) { return d; }
extern "C" double om_pace_period(void) { return 1000.0 / 60; }
extern "C" const wchar_t *om_path(const wchar_t *n) { return n; }         /* pictures.dat: where the program was started */
static int with_fine;                                   /* the other shader, which can draw enlarged pictures too: without any the same has to come out */
/* the letters of a font: here the coverage of the picture itself, repeated, so that the result has to be the same */
extern "C" void font_want(const m_font *, int) {}
extern "C" const uint8_t *font_made(int, int, uint32_t *) { return NULL; }
#define BLITS(X) X(blit_key) X(blit_blend) X(blit_blend_434) X(blit_blend_446) X(blit_pal_key) X(blit_pal_blend) X(blit_pal_blend_47c) X(blit_pal_blend_48e) X(blit_add_colour) X(blit_add) X(blit_pal_add_colour) \
    X(blit_pal_add) X(blit_copy) X(blit_pal_copy) X(blit_mul_colour) X(blit_mul) X(blit_mul2) X(blit_pal_mul_colour) X(blit_pal_mul) X(blit_pal_mask) X(blit_pal_mask_578) \
    X(stretch_key) X(stretch_blend) X(stretch_blend_223) X(stretch_blend_235) X(stretch_pal_key) X(stretch_pal_blend) X(stretch_pal_blend_26b) X(stretch_pal_blend_27d) X(stretch_add_colour) X(stretch_add) \
    X(stretch_pal_add_colour) X(stretch_pal_add) X(stretch_copy) X(stretch_pal_copy) X(stretch_mul_colour) X(stretch_mul) X(stretch_mul2) X(stretch_pal_mul_colour) X(stretch_pal_mul) \
    X(smooth_copy) X(smooth_mul) X(smooth_mul2) X(sgl_rect_run) X(sgl_line_run)
#define DECLARE(f) extern "C" void f(void);
#define ROW(f) { #f, f },
BLITS(DECLARE)
static const struct { const char *name; void (*fn)(void); } original[E_COUNT] = { BLITS(ROW) };

static uint32_t rnd(void) { static uint32_t s = 2463534242u; s ^= s << 13; s ^= s >> 17; return s ^= s << 5; }
static int in(int a, int b) { return a + int(rnd() % uint32_t(b - a + 1)); }
static uint32_t colour(void)                            /* the ends of the range often */
{
    uint32_t c = rnd();
    for (int i = 0; i < 32; i += 8) { const uint32_t k = rnd() % 6; if (k < 2) c = (c & ~(255u << i)) | (k ? 255u << i : 0); }
    return rnd() % 5 ? c : ~0u;
}

enum { W = 640, H = 400, AREA = W * H, TW = 517, TH = 301, SW = 131, SH = 97, P32 = 0, P8 = SW * SH * 4, PAL = P8 + ((SW * SH + 3) & ~3), MASK = PAL + 1024 };
/* one packet, given to the card as soon as it is full or finished */
static uint8_t *pk; static uint32_t pn; static HRESULT pk_hr;
enum { PK = 16 << 20 };
static void pk_send(void) { if (pn) { HRESULT r = card_draw(pk, pn); if (FAILED(r)) pk_hr = r; } pn = 0; }
static void *pk_add(uint32_t n) { if (pn + n > PK) pk_send(); void *p = pk + pn; pn += n; memset(p, 0, n < 128 ? n : 16); return p; }
static void pk_data(int tag, uint32_t at, const void *p, uint32_t n, int again)
{
    m_store *s = (m_store *)pk_add(sizeof *s + n); s->tag = tag; s->at = at; s->bytes = n; s->flush = again; s->w = tag == M_TARGET ? at ? TW : W : 0; memcpy(s + 1, p, n);
}
static int read_targets(uint32_t at, uint32_t *to, uint32_t n, ID3D11Buffer *from = NULL)
{
    static ID3D11Buffer *b; static ID3D11Device *of; static uint32_t room_;
    if (of != dev || room_ < n) { b = buffer(n * 4, 0, 0, 0); of = dev; room_ = n; }
    D3D11_BOX x = { at * 4, 0, 0, (at + n) * 4, 1, 1 }; D3D11_MAPPED_SUBRESOURCE m;
    ctx->CopySubresourceRegion(b, 0, 0, 0, 0, from ? from : b_targets, 0, &x);
    if (FAILED(ctx->Map(b, 0, D3D11_MAP_READ, 0, &m))) return 0;
    memcpy(to, m.pData, n * 4); ctx->Unmap(b, 0);
    return 1;
}

static uint32_t cpu[TW * TH + 2], other[W * H], got[W * H], s32[SW * SH], pal[256]; static uint8_t s8[SW * SH + 4], mask8[SW * SH + 4];
#define ARGS(t, off) (*(volatile t *)(uintptr_t)(0x508d000 + (off)))

static void pictures(void)
{
    for (auto &p : s32) p = colour() & (rnd() % 4 ? ~0u : 0xffffff);         /* a key has no highest byte */
    for (auto &p : pal) p = colour() & (rnd() % 4 ? ~0u : 0xffffff);
    for (auto &p : s8) p = rnd();
    for (auto &p : mask8) p = rnd() % 4 ? rnd() : rnd() % 2 ? 255 : 0;
    pk_data(M_STORE, P32, s32, sizeof s32, 1); pk_data(M_STORE, P8, s8, (SW * SH + 3) & ~3, 1); pk_data(M_STORE, PAL, pal, 1024, 1); pk_data(M_STORE, MASK, mask8, (SW * SH + 3) & ~3, 1);
}
static void repeated_letters(int scale)
{
    static uint8_t b[(SW * SH * SCALES * SCALES + 3) & ~3];
    for (int y = 0; y < SH * scale; y++) for (int x = 0; x < SW * scale; x++) b[y * SW * scale + x] = s32[y / scale * SW + x / scale] >> 24;
    pk_send(); flush();
    if (!b_letters) b_letters = bytes_to_read(sizeof b, v_in[4]);
    put(b_letters, 0, b, sizeof b);
    g_letters[0].there = 1;
}
static void random_call(int e, uint32_t *to)            /* drawn by both */
{
    m_call c = {};
    c.tag = M_CALL; c.entry = e; c.dst = 3 * AREA; c.dst_w = TW; c.dst_h = TH; c.colour = colour();
    const int index = e < E_FILL ? strstr(original[e].name, "_pal_") != NULL : 0, stretched = e >= E_STRETCH && e < E_FILL, from_target = !index && e < E_FILL && rnd() % 4 == 0;
    const int sw = from_target ? W : SW, sh = from_target ? H : SH;
    c.clip = rnd() % 4 != 0;
    if (c.clip) c.cx = in(0, TW - 1), c.cy = in(0, TH - 1), c.cw = in(1, TW - c.cx), c.ch = in(1, TH - c.cy);
    if (rnd() % 3 == 0) c.clip = 1, c.cx = c.cy = 0, c.cw = TW, c.ch = TH;
    c.key = rnd() % 2 ? s32[rnd() % (SW * SH)] : pal[rnd() % 256];
    c.mode = e >= E_FILL ? in(1, 3) : from_target || index ? 0 : in(0, 1); if (rnd() % 3 == 0) c.colour |= 0xff000000;
    if (e == E_LINE) {
        const int out = c.clip ? 40 : 0;
        c.sx = in(-out, TW - 1 + out); c.sy = in(-out, TH - 1 + out);
        switch (rnd() % 5) {
        case 0: c.sw = c.sx; c.sh = in(-out, TH - 1 + out); break;
        case 1: c.sh = c.sy; c.sw = in(-out, TW - 1 + out); break;
        case 2: { int k = in(0, 60); c.sw = c.sx + k; c.sh = c.sy + (rnd() % 2 ? k : -k); if (!c.clip && (c.sw >= TW || c.sh >= TH || c.sh < 0)) c.sw = c.sx, c.sh = c.sy; break; }
        default: c.sw = in(-out, TW - 1 + out); c.sh = in(-out, TH - 1 + out);
        }
    } else {
        c.sw = in(1, sw); c.sh = in(1, sh); if (rnd() % 2) c.sw = in(1, 40), c.sh = in(1, 40);
        c.sx = in(0, sw - c.sw); c.sy = in(0, sh - c.sh);
        c.w = c.sw; c.h = c.sh;
        if (stretched && rnd() % 5) c.w = in(1, 300), c.h = in(1, 200);
        if (e == E_FILL) c.w = in(1, rnd() % 2 ? 12 : 300), c.h = in(1, 60);
        if (c.w > TW) c.w = c.sw = TW;
        if (c.h > TH) c.h = c.sh = TH;
        if (c.clip) c.dx = in(-c.w, TW), c.dy = in(-c.h, TH); else c.dx = in(0, TW - c.w), c.dy = in(0, TH - c.h);
    }
    c.last_column = sw - 1; c.last_row = sh - 1;
    c.src = from_target ? 0 : index ? P8 : P32; c.src_w = sw; c.from = from_target ? FROM_TARGET : FROM_STORE;
    if (index) c.palette = PAL;
    if (e == E_PAL_MASK || e == E_PAL_MASK_578) c.mask = MASK;
    c.odd = ((uintptr_t)to & 7 ? ODD_START : 0) | (TW & 1 ? ODD_PITCH : 0);

    ARGS(uint32_t, 0x18) = c.key; ARGS(const void *, 0x20) = mask8; ARGS(const void *, 0x24) = from_target ? (void *)other : index ? (void *)s8 : (void *)s32; ARGS(void *, 0x28) = to;
    ARGS(int, 0x2c) = index ? sw : sw * 4; ARGS(int, 0x30) = TW * 4; ARGS(const void *, 0x34) = index ? pal : NULL;
    ARGS(int, 0x38) = c.cw; ARGS(int, 0x3c) = c.ch; ARGS(int, 0x40) = c.cx; ARGS(int, 0x44) = c.cy; ARGS(int, 0x48) = c.cx + c.cw; ARGS(int, 0x4c) = c.cy + c.ch;
    ARGS(int, 0x50) = c.sx; ARGS(int, 0x54) = c.sy; ARGS(int, 0x58) = c.dx; ARGS(int, 0x5c) = c.dy; ARGS(int, 0x60) = c.sw; ARGS(int, 0x64) = c.sh; ARGS(int, 0x68) = c.w; ARGS(int, 0x6c) = c.h;
    ARGS(uint32_t, 0x80) = c.colour; ARGS(uint8_t, 0x84) = c.clip; ARGS(uint8_t, 0x85) = c.mode; ARGS(int, 0x86) = sw - 1; ARGS(int, 0x8a) = sh - 1;
    int *f = (int *)0x5063de0, *l = (int *)0x50910d0;
    f[0] = c.dy; f[1] = c.dx; f[2] = c.h; f[3] = c.w;
    l[0] = (int)(uintptr_t)to; l[1] = TW * 4; l[2] = c.sx; l[3] = c.sy; l[4] = c.sw; l[5] = c.sh;
    *(m_call *)pk_add(sizeof c) = c;
    original[e].fn();
}
static int compare_calls(int scale)
{
    static uint32_t *large;
    if (!large) large = (uint32_t *)VirtualAlloc(NULL, TW * TH * SCALES * SCALES * 4, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    int bad = 0; uint64_t pixels = 0, wrong_all = 0; uint32_t calls = 0;
    m_begin *b = (m_begin *)pk_add(sizeof *b);
    b->tag = M_BEGIN; b->fine = with_fine; b->scale = scale; b->w = W; b->h = H; b->targets = b->large = 5 * AREA; b->scratch = AREA; b->reference = 2 * AREA;
    for (auto &p : other) p = colour();
    pk_data(M_TARGET, 0, other, sizeof other, 1);
    for (int e = 0; e <= E_COUNT; e++) {                /* each alone, then all mixed */
        uint32_t wrong = 0; const int rounds = (e == E_COUNT ? 120 : 24) / (scale > 1 ? 4 : 1);
        for (int k = 0; k < rounds; k++) {
            uint32_t *to = cpu + (((uintptr_t)cpu >> 2 ^ k) & 1);        /* odd and even first addresses */
            for (int i = 0; i < TW * TH; i++) to[i] = colour();
            pk_data(M_TARGET, 3 * AREA, to, TW * TH * 4, 1);
            pictures();
            if (scale > 1) repeated_letters(scale);
            const int n = e == E_COUNT ? 200 : 12;
            for (int i = 0; i < n; i++, calls++) random_call(e == E_COUNT ? int(rnd() % E_COUNT) : e, to);
            pk_send(); flush();
            if (FAILED(pk_hr) || !read_targets(3 * AREA, got, TW * TH)) { printf("  the device fails: %08lx\n", (unsigned long)pk_hr); return 1; }
            for (int i = 0; i < TW * TH; i++) wrong += got[i] != to[i];
            if (scale > 1) {                            /* every pixel repeated */
                if (!read_targets(3 * AREA * scale * scale, large, TW * TH * scale * scale, b_large)) return 1;
                for (int i = 0; i < TW * TH * scale * scale; i++) wrong += large[i] != to[i / (TW * scale) / scale * TW + i % (TW * scale) / scale];
                pixels += TW * TH * scale * scale;
            }
            pixels += TW * TH;
        }
        if (wrong) printf("  %s: %u pixels wrong\n", e == E_COUNT ? "mixed" : original[e].name, wrong), bad = 1;
        wrong_all += wrong;
    }
    printf("  mirror, scale %d: %d entries, %u calls, %llu pixels compared, %llu wrong, %u calls not drawn\n", scale, E_COUNT, calls, pixels, wrong_all, card.skipped);
    return bad || card.skipped;
}

/* The ripples of the zoomed town: the loop of 59e8e0 in C, but reading from a copy, is what the shader has to give.  Blocks at every edge, neighbours, steep heights */
static int compare_ripples(int scale)
{
    enum { N = 300, X0 = 3, Y0 = 42 }; static uint8_t heights[(N * 81 + 3) & ~3]; static uint32_t now[TW * TH]; uint64_t wrong = 0, pixels = 0;
    m_begin *b = (m_begin *)pk_add(sizeof *b);
    b->tag = M_BEGIN; b->fine = with_fine; b->scale = scale; b->w = W / 2; b->h = H / 2; b->targets = 5 * AREA; b->large = 3 * AREA; b->scratch = AREA; b->reference = 2 * AREA;
    for (int k = 0; k < 20; k++) {
        for (auto &p : now) p = colour();
        pk_data(M_TARGET, 3 * AREA, now, sizeof now, 1);
        const int steep = k % 2 ? 255 : 24;
        for (auto &p : heights) p = in(0, steep);
        pk_data(M_STORE, 0, heights, sizeof heights, 1);
        m_ripples *r = (m_ripples *)pk_add(sizeof *r + N * 4); int16_t *at = (int16_t *)(r + 1);
        r->tag = M_RIPPLES; r->count = N; r->dst = 3 * AREA; r->dst_w = TW; r->dst_h = TH; r->x0 = X0; r->y0 = Y0; r->x1 = TW; r->y1 = TH;
        static uint32_t want[TW * TH]; memcpy(want, now, sizeof want);
        for (int i = 0; i < N; i++) {                   /* no block twice, as in the game */
            const int all = 65 * 38, n = (i * 7 + k * 31) % all, bx = n % 65 * 8 - 5, by = n / 65 * 8 - 2;
            at[2 * i] = bx; at[2 * i + 1] = by;
            for (int y = 0; y < 8; y++) for (int x = 0; x < 8; x++) {
                const int px = bx + x, py = by + y; const uint8_t *h = heights + 81 * i + 9 * y + x;
                if (px < X0 || py < Y0 || px >= TW || py >= TH) continue;
                const int down = h[9] - h[0], right = h[1] - h[0];
                const uint32_t s = now[low(high(py + down / 2, Y0), TH - 1) * TW + low(high(px + 2 * (right / 4), X0), TW - 1)]; uint32_t d = s & 0xff000000;
                for (int c = 0; c < 24; c += 8) d |= uint32_t(low(high(int(s >> c & 255) - down, 0), 255)) << c;
                want[py * TW + px] = d;
            }
        }
        pk_send(); flush();
        if (FAILED(pk_hr) || !read_targets(3 * AREA, got, TW * TH)) { printf("  the device fails: %08lx\n", (unsigned long)pk_hr); return 1; }
        for (int i = 0; i < TW * TH; i++) wrong += got[i] != want[i];
        pixels += TW * TH;
    }
    printf("  ripples, scale %d: %llu pixels compared, %llu wrong\n", scale, pixels, wrong);
    return wrong != 0;
}

static double now_ms(void) { LARGE_INTEGER t, f; QueryPerformanceCounter(&t); QueryPerformanceFrequency(&f); return t.QuadPart * 1000.0 / f.QuadPart; }
/* a frame like those of findings/sgl-census.md at w x h: k = 1 a usual town frame, else everything is drawn in every frame */
static void town_frame(int w, int h, int full, uint32_t serial)
{
    static const struct { uint8_t e; int calls, all, cw, ch; } mix[] = { { E_BLEND_446, 98, 200, 11, 14 }, { E_PAL_KEY, 107, 640, 24, 20 }, { E_PAL_BLEND, 87, 400, 20, 16 }, { E_PAL_COPY, 6, 12, 40, 30 },
        { E_FILL, 5, 12, 16, 8 }, { E_SMOOTH_MUL2, 10, 60, 34, 30 }, { E_PAL_ADD, 1, 4, 60, 40 } };
    const uint32_t n = w * h;
    m_call c = {}; c.tag = M_CALL; c.dst = 3 * n; c.dst_w = w; c.dst_h = h; c.colour = 0xc0ffffff; c.key = 0; c.clip = 1; c.cw = w; c.ch = h; c.mode = 1; c.last_column = SW - 1; c.last_row = SH - 1;
    for (int i = 0; i < (full ? 48 : 28); i++) {        /* the ground, from another target */
        c.entry = E_COPY; c.from = FROM_TARGET; c.src = 4 * n; c.src_w = w; c.w = c.sw = full ? w / 8 : 48; c.h = c.sh = full ? h / 6 : 30; c.dx = c.sx = full ? i % 8 * c.w : in(0, w - c.w); c.dy = c.sy = full ? i / 8 * c.h : in(0, h - c.h);
        *(m_call *)pk_add(sizeof c) = c;
    }
    c.from = FROM_STORE; c.src_w = SW;
    for (auto &m : mix) for (int i = 0; i < (full ? m.all : m.calls); i++) {
        const int index = strstr(original[m.e].name, "_pal_") != NULL;
        c.entry = m.e; c.src = index ? P8 : P32; c.palette = index ? PAL : 0; c.w = c.sw = m.cw; c.h = c.sh = m.ch; c.sx = in(0, SW - c.w); c.sy = in(0, SH - c.h); c.dx = in(0, w - c.w); c.dy = in(0, h - c.h);
        *(m_call *)pk_add(sizeof c) = c;
    }
    c.entry = E_COPY; c.from = FROM_TARGET; c.src = 3 * n; c.src_w = w; c.dst = 0;
    for (int i = 0; i < (full ? 1 : 25); i++) {
        c.w = c.sw = full ? w : 64; c.h = c.sh = full ? h : 46; c.dx = c.sx = in(0, w - c.w); c.dy = c.sy = in(0, h - c.h);
        *(m_call *)pk_add(sizeof c) = c;
    }
    m_frame *f = (m_frame *)pk_add(sizeof *f); f->tag = M_FRAME; f->serial = serial;
}
static void time_frames(int w, int h, int full, int frames, int scale)
{
    const uint32_t n = w * h; uint32_t one;
    m_begin *b = (m_begin *)pk_add(sizeof *b);
    b->tag = M_BEGIN; b->scale = scale; b->w = w; b->h = h; b->targets = b->large = 5 * n; b->scratch = n; b->reference = 2 * n;
    pictures(); town_frame(w, h, full, 1); pk_send(); read_targets(0, &one, 1);
    if (FAILED(pk_hr) || card.limit) { printf("  %d x %d times %d: no room on this card\n", w, h, scale); card.limit = 0; pk_hr = S_OK; return; }
    const double t0 = now_ms(); double here = 0;
    const uint32_t d0 = card.dispatches, c0 = card.calls; const uint64_t b0 = card.bytes;
    for (int i = 0; i < frames; i++) { town_frame(w, h, full, i + 2); const double t = now_ms(); pk_send(); here += now_ms() - t; }
    read_targets(0, &one, 1);
    printf("  %4d x %4d, scale %d, %s: %.2f ms a frame until the card is done, %.2f ms of it this thread; %u calls, %u dispatches, %u KB\n", w, h, scale, full ? "all drawn " : "town frame", (now_ms() - t0) / frames, here / frames,
           (card.calls - c0) / frames, (card.dispatches - d0) / frames, unsigned((card.bytes - b0) / frames / 1024));
}
static void *args;                                      /* where the C has the arguments of the SGL: taken before anything else can lie there */
static void take_arguments(void) { args = VirtualAlloc((void *)0x5060000, 0x40000, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE); }
static int mirror(ID3D11Device *d, ID3D11DeviceContext *c, int frames)
{
    if (!pk) pk = (uint8_t *)VirtualAlloc(NULL, PK, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!args || !pk) { printf("  no memory at the address of the SGL's arguments\n"); return 1; }
    card = {}; pk_hr = S_OK; pn = 0;
    const char *no = card_open(d, c);
    if (no) { printf("  mirror: %s\n", no); card_close(); return 1; }
    int bad = 0;
    for (with_fine = 0; with_fine < 2; with_fine++) {
        if (with_fine) printf("  the shader for enlarged pictures:\n");
        for (int scale = 1; scale <= SCALES; scale++) bad += compare_calls(scale);
        for (int scale = 1; scale <= 2; scale++) bad += compare_ripples(scale);
        if (with_fine && g_fine < 1) printf("  not tested: start it in the folder with pictures.dat\n"), bad++;
    }
    static const struct { int w, h, full, scale; } t[] = { { 1280, 1024, 0, 1 }, { 1920, 1080, 0, 1 }, { 1920, 1080, 1, 1 }, { 2560, 1440, 1, 1 }, { 2048, 1152, 0, 2 }, { 1920, 1080, 0, 2 }, { 1920, 1080, 1, 2 }, { 1280, 720, 0, 3 }, { 960, 540, 0, 4 } };
    if (!bad) for (auto &k : t) time_frames(k.w, k.h, k.full, frames, k.scale);
    card_close();
    return bad;
}
