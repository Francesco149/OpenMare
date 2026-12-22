// The SGL's stretching blitters: the code behind each entry and manual/sgl_stretch.c on random surfaces, magnified and shrunk.  Equal must be the whole target surface (so
// nothing is written outside the rectangle either) and the block of arguments and scratch afterwards.  ARG "speed": both sides on 256 x 256 pixels.
// images: sgl
// ports: sgl_stretch.c
#include "nrt.h"
#define ENTRIES(X) X(50931ff, stretch_key, 4) X(5093211, stretch_blend, 4) X(5093223, stretch_blend_223, 4) X(5093235, stretch_blend_235, 4)                  \
    X(5093247, stretch_pal_key, 1) X(5093259, stretch_pal_blend, 1) X(509326b, stretch_pal_blend_26b, 1) X(509327d, stretch_pal_blend_27d, 1)                      \
    X(509328f, stretch_add_colour, 4) X(50932a1, stretch_add, 4) X(50932b3, stretch_pal_add_colour, 1) X(50932c5, stretch_pal_add, 1) X(50932d7, stretch_copy, 4)  \
    X(50932e9, stretch_pal_copy, 1) X(50932fb, stretch_mul_colour, 4) X(509330d, stretch_mul, 4) X(509331f, stretch_mul2, 4) X(5093331, stretch_pal_mul_colour, 1) \
    X(5093343, stretch_pal_mul, 1) X(5097c4a, smooth_copy, 4) X(5097c5c, smooth_mul, 4) X(5097c6e, smooth_mul2, 4)
#define DECL(va, fn, n) extern void fn(void);
ENTRIES(DECL)
#define ROW(va, fn, n) { 0x##va, fn, #fn, n },
static const struct { uint32_t va; void (*port)(void); const char *name; int bytes; } E[] = { ENTRIES(ROW) };
#define N_ENTRIES (sizeof E / sizeof *E)
#define G(o) (*(uint32_t *)(0x508d000 + (o)))
#define ARGS 0x508d018
#define ARGS_SIZE 0xa0
#define SURFACE 0x8000
static uint8_t *src, *mask, *dst, *dst0, *dst1; static uint32_t palette[256];

static void retail(uint32_t va) { __asm__ volatile("call *%0" : : "r"(va) : "eax", "ecx", "edx", "memory", "cc"); }
static uint32_t pixel(void)                                  /* the ends of the range often */
{
    uint32_t p = rnd();
    if (!rnd_below(3)) for (int i = 0; i < 32; i += 8) if (rnd() & 1) p = (p & ~(255u << i)) | (rnd() & 1 ? 255u << i : 0);
    return p;
}

static int oracle(uint32_t rounds, int argc, char **argv)
{
    int bad = 0; uint32_t drawn = 0, count[N_ENTRIES] = { 0 };
    src = map_at(0, 0x100000); mask = map_at(0, 0x100000); dst = map_at(0, 0x100000); dst0 = map_at(0, 0x100000); dst1 = map_at(0, 0x100000);
    *(uint32_t *)0x506850c = 0x800000;                       /* MMX, no SSE: what the game has */
    retail(0x5092fdf); retail(0x5097bd6);
    if (argc) {
        for (uint32_t e = 0; e < N_ENTRIES; e++) {
            uint64_t t[2];
            for (int side = 0; side < 2; side++) {
                for (uint32_t i = 0; i < 0x10000; i++) ((uint32_t *)src)[i] = pixel(), ((uint32_t *)dst)[i] = pixel(), mask[i] = (uint8_t)rnd();
                memset((void *)ARGS, 0, ARGS_SIZE);
                G(0x20) = (uint32_t)mask; G(0x24) = (uint32_t)src; G(0x28) = (uint32_t)dst; G(0x2c) = 256 * E[e].bytes; G(0x30) = 1024;
                G(0x34) = E[e].bytes == 1 ? (uint32_t)palette : 0; G(0x68) = G(0x6c) = 256; G(0x60) = G(0x64) = 200; *(uint32_t *)0x508d086 = *(uint32_t *)0x508d08a = 199; G(0x80) = 0xc0ffe0ff;
                uint8_t args[ARGS_SIZE]; memcpy(args, (void *)ARGS, ARGS_SIZE);
                uint64_t t0 = now_us();
                for (int k = 0; k < 200; k++) if (memcpy((void *)ARGS, args, ARGS_SIZE), side) E[e].port(); else retail(E[e].va);
                t[side] = now_us() - t0;
            }
            out("%s: retail %u us, C %u us for 200 x 65536 pixels\n", E[e].name, (uint32_t)t[0], (uint32_t)t[1]);
        }
        return 0;
    }
    for (uint32_t r = 0; r < rounds && bad < 12; r++) {
        uint32_t e = r % N_ENTRIES, n = E[e].bytes;
        if (r % 512 == 0) for (uint32_t i = 0; i < SURFACE / 4; i++) ((uint32_t *)src)[i] = pixel(), ((uint32_t *)mask)[i] = pixel(), ((uint32_t *)dst0)[i] = pixel();
        if (r % 64 == 0) for (int i = 0; i < 256; i++) palette[i] = pixel();
        uint8_t args[ARGS_SIZE], after[ARGS_SIZE];
        for (int i = 0; i < ARGS_SIZE; i++) args[i] = (uint8_t)rnd();
        memcpy((void *)ARGS, args, ARGS_SIZE);
        uint32_t w = rnd_below(18), h = 1 + rnd_below(6);
        if (!rnd_below(8)) w = 18 + rnd_below(50);
        G(0x18) = n == 4 ? ((uint32_t *)src)[rnd_below(64)] : palette[rnd() & 255];              /* a key that occurs */
        if (rnd() & 1) { uint32_t k = rnd_below(256); palette[k] &= 0xffffff; G(0x18) = palette[k] | rnd() << 24; ((uint32_t *)src)[rnd_below(400)] = G(0x18) & 0xffffff; }
        G(0x20) = (uint32_t)mask; G(0x24) = (uint32_t)src + (n == 4 ? 4 * rnd_below(3) : rnd_below(7)); G(0x28) = (uint32_t)dst + 4 * rnd_below(4);
        G(0x2c) = n * (90 + rnd_below(9)) + (rnd_below(4) ? 0 : rnd_below(4)); G(0x30) = 4 * (90 + rnd_below(9));
        G(0x34) = n == 1 ? (uint32_t)palette : 0;
        G(0x40) = rnd_below(8); G(0x44) = rnd_below(5); G(0x38) = 1 + rnd_below(70); G(0x3c) = 1 + rnd_below(9);
        G(0x50) = 8 + rnd_below(8); G(0x54) = 8 + rnd_below(3); G(0x58) = rnd_below(18); G(0x5c) = rnd_below(12); G(0x68) = w; G(0x6c) = h;
        *(uint8_t *)0x508d084 = rnd() & 1;
        if (*(uint8_t *)0x508d084 && (rnd() & 1)) G(0x58) -= 9, G(0x5c) -= 4;                      /* may begin left of and above the clip range */
        G(0x80) = pixel();
        G(0x60) = rnd_below(4) ? 1 + rnd_below(40) : rnd() & 1 ? w : 2 * w; G(0x64) = rnd_below(4) ? 1 + rnd_below(20) : h;
        *(uint32_t *)0x508d086 = G(0x50) + G(0x60) - 1 - (rnd() & 1); *(uint32_t *)0x508d08a = G(0x54) + G(0x64) - 1 - (rnd() & 1);   /* reached and not reached */
        if (!rnd_below(16)) G(0x6c) = 0;
        memcpy(args, (void *)ARGS, ARGS_SIZE);
        memcpy(dst, dst0, SURFACE);
        retail(E[e].va);
        memcpy(dst1, dst, SURFACE); memcpy(after, (void *)ARGS, ARGS_SIZE);
        memcpy((void *)ARGS, args, ARGS_SIZE); memcpy(dst, dst0, SURFACE);
        E[e].port();
        if (memcmp(dst1, dst0, SURFACE)) drawn++, count[e]++;
        if (memcmp(dst, dst1, SURFACE)) {
            uint32_t i = 0; while (((uint32_t *)dst)[i] == ((uint32_t *)dst1)[i]) i++;
            bad++; out("DIFF %s w=%u h=%u colour %x at %u: before %x retail %x port %x\n", E[e].name, w, h, G(0x80), i, ((uint32_t *)dst0)[i], ((uint32_t *)dst1)[i], ((uint32_t *)dst)[i]);
        } else if (memcmp((void *)ARGS, after, ARGS_SIZE)) {
            uint32_t i = 0; while (((uint8_t *)ARGS)[i] == after[i]) i++;
            if (i >= 4 && i < 8 && e == 4 && !memcmp((uint8_t *)ARGS + 8, after + 8, ARGS_SIZE - 8)) continue;                  /* 0x508d01c: scratch of the plain code */
            bad++; out("DIFF %s arguments at %x\n", E[e].name, ARGS + i);
        }
    }
    for (uint32_t e = 0; e < N_ENTRIES; e++) if (rounds >= 1000 && !count[e]) { bad++; out("%s never drew\n", E[e].name); }
    out("sgl_stretch: %u blits, %u changed the target, %d differences\n", rounds, drawn, bad);
    return bad;
}
