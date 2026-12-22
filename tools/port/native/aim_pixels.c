// AIM's mipmap halving and 16-bit conversions: retail's code and manual/aim_pixels.c on random pictures; the 16-bit formats the game knows and random
// ones; halving also in place.  Compared: the whole target and the argument blocks.
// images: aim
// ports: aim_pixels.c
#include "nrt.h"
#define ENTRIES(X) X(24, halve_picture) X(4a, halve_row) X(4f, halve_column) X(667, convert_32_to_rgb16) X(ad7, convert_32_to_argb16) X(be3, convert_24_to_argb16) X(de0, convert_24_to_rgb16)
#define DECL(va, fn) extern void fn(void) __asm__(#fn);
ENTRIES(DECL)
#define ROW(va, fn) { 0x515d000 + 0x##va, fn, #fn },
static const struct { uint32_t va; void (*port)(void); const char *name; } E[] = { ENTRIES(ROW) };
#define N_ENTRIES (sizeof E / sizeof *E)
#define G(o) (*(uint32_t *)(0x515d000 + (o)))
#define SURFACE 0x4000
static uint8_t *src, *dst, *dst0, *dst1;
static void retail(uint32_t va) { __asm__ volatile("call *%0" : : "r"(va) : "eax", "ecx", "edx", "memory", "cc"); }

static int oracle(uint32_t rounds, int argc, char **argv)
{
    static const uint32_t format[][8] = { { 0, 5, 11, 0, 0xf800, 0x7e0, 0x1f, 0 }, { 1, 6, 11, 0, 0x7c00, 0x3e0, 0x1f, 0x8000 }, { 4, 8, 12, 0, 0xf00, 0xf0, 0xf, 0xf000 } };
    int bad = 0; uint32_t drawn[N_ENTRIES] = { 0 };
    src = map_at(0, 0x100000); dst = map_at(0, 0x100000); dst0 = map_at(0, 0x100000); dst1 = map_at(0, 0x100000);
    G(-0x1c40) = 0x800000;                                   /* 0x515b3c0: MMX, no SSE */
    retail(0x515d630);
    for (uint32_t r = 0; r < rounds && bad < 12; r++) {
        const uint32_t e = r % N_ENTRIES;
        if (r % 256 == 0) for (uint32_t i = 0; i < SURFACE / 4; i++) {
            ((uint32_t *)src)[i] = rnd(); ((uint32_t *)dst0)[i] = rnd();
            if (rnd() & 1) { src[4 * i + 3] = rnd() & 1 ? 0 : 255; dst0[4 * i + 3] = rnd() & 3 ? 0 : 1; }
        }
        uint32_t args[14], w = 1 + rnd_below(18), h = 1 + rnd_below(8), at, n;
        if (e < 3) {
            at = 0; n = 6;
            const int in_place = !rnd_below(4);
            args[0] = in_place ? (uint32_t)dst + 64 : (uint32_t)src + rnd_below(8); args[1] = (uint32_t)dst + 64 + (in_place ? 0 : rnd_below(8));
            args[2] = in_place ? 8 * w : 8 * w + rnd_below(9); args[3] = 4 * w + (in_place ? 0 : rnd_below(9)); args[4] = w; args[5] = h;
        } else {
            at = 0x5a0; n = 14;
            const uint32_t *f = format[rnd_below(3)];
            args[0] = (uint32_t)src + rnd_below(8); args[1] = (uint32_t)dst + 64 + 2 * rnd_below(4); args[2] = w; args[3] = h;
            args[4] = 4 * w + rnd_below(9); args[5] = 2 * w + 2 * rnd_below(5);
            for (int i = 0; i < 8; i++) args[6 + i] = f[i];
            if (!rnd_below(3)) for (int i = 0; i < 8; i++) args[6 + i] = i < 4 ? rnd() & 0x8000001f : rnd() & 0xffff;
            if (!rnd_below(8)) args[10] = rnd() & 1 ? 0xf800 : 0x7c00;
        }
        uint32_t after[14];
        memcpy(&G(at), args, 4 * n); memcpy(dst, dst0, SURFACE);
        retail(E[e].va);
        memcpy(dst1, dst, SURFACE); memcpy(after, &G(at), 4 * n);
        memcpy(&G(at), args, 4 * n); memcpy(dst, dst0, SURFACE);
        E[e].port();
        if (memcmp(dst1, dst0, SURFACE)) drawn[e]++;
        if (memcmp(dst, dst1, SURFACE) || memcmp(&G(at), after, 4 * n)) {
            uint32_t i = 0; while (i < SURFACE && dst[i] == dst1[i]) i++;
            bad++; out("DIFF %s w=%u h=%u masks %x %x %x %x at byte %u: retail %x port %x\n", E[e].name, w, h, args[10], args[11], args[12], args[13], i - 64, dst1[i & 0x3fff], dst[i & 0x3fff]);
        }
    }
    for (uint32_t e = 0; e < N_ENTRIES; e++) if (rounds >= 1000 && !drawn[e]) { bad++; out("%s never drew\n", E[e].name); }
    out("aim_pixels: %u pictures, %d differences\n", rounds, bad);
    return bad;
}
