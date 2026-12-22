// The SGL's filled rectangles and lines: retail's MMX code and manual/sgl_fill.c on random surfaces, every mode and every alpha, clipped and not.
// Compared: the whole target surface.
// images: sgl
// ports: sgl_fill.c
#include "nrt.h"
extern void sgl_rect_run(void), sgl_line_run(void);
#define G(va) (*(int32_t *)(va))
#define SURFACE 0x10000
#define W 100
static uint8_t *dst, *dst0, *dst1;
static void retail(uint32_t va) { __asm__ volatile("call *%0" : : "r"(va) : "eax", "ecx", "edx", "memory", "cc"); }

static int oracle(uint32_t rounds, int argc, char **argv)
{
    int bad = 0; uint32_t drawn[2][4] = { { 0 } };
    dst = map_at(0, 0x100000); dst0 = map_at(0, 0x100000); dst1 = map_at(0, 0x100000);
    G(0x506850c) = 0x800000;                                 /* MMX, no SSE: what the game has */
    retail(0x5092174);
    for (uint32_t r = 0; r < rounds && bad < 12; r++) {
        const int line = rnd() & 1; const uint32_t mode = rnd_below(4);
        int32_t a[6];
        if (r % 512 == 0) for (uint32_t i = 0; i < SURFACE / 4; i++) ((uint32_t *)dst0)[i] = rnd();
        uint32_t colour = rnd(); if (!rnd_below(3)) colour |= 0xff000000;
        G(0x508d080) = (int32_t)colour; *(uint8_t *)0x508d085 = (uint8_t)mode;
        int32_t pitch = 4 * W + (rnd_below(4) ? 0 : (int32_t)rnd_below(4)), odd = 4 * (int32_t)rnd_below(3);
        int clip = rnd() & 1;
        *(uint8_t *)0x508d084 = (uint8_t)clip;
        int32_t cx = (int32_t)rnd_below(30), cy = (int32_t)rnd_below(30), cw = 1 + (int32_t)rnd_below(60), ch = 1 + (int32_t)rnd_below(60);
        G(0x508d040) = cx; G(0x508d044) = cy; G(0x508d038) = cw; G(0x508d03c) = ch; G(0x508d048) = cx + cw; G(0x508d04c) = cy + ch;
        G(0x509110c) = cx + cw - 1; G(0x5091110) = cy + ch - 1;
        G(0x508d028) = G(0x50910d0) = (int32_t)(dst + 0x1000 + odd); G(0x508d030) = G(0x50910d4) = pitch;
        uint32_t va = line ? 0x50910d8 : 0x5063de0;
        if (line) {
            int32_t span = rnd_below(8) ? 100 : 3000;
            for (int i = 0; i < 4; i++) a[i] = clip ? (int32_t)rnd_below(2 * span) - span + 30 : (int32_t)rnd_below(90);
            if (!rnd_below(6)) a[2] = a[0]; if (!rnd_below(6)) a[3] = a[1];
            if (!rnd_below(6)) a[3] = a[1] + (rnd() & 1 ? a[2] - a[0] : a[0] - a[2]);                /* diagonals */
            if (!clip && (a[3] < 0 || a[3] > 100)) a[3] = a[1];
        } else {
            a[0] = clip ? (int32_t)rnd_below(100) - 20 : (int32_t)rnd_below(40); a[1] = clip ? (int32_t)rnd_below(100) - 20 : (int32_t)rnd_below(40);
            a[2] = (int32_t)rnd_below(clip ? 90 : 18); a[3] = (int32_t)rnd_below(rnd() & 1 ? 18 : 50);
            if (!clip && !a[3] && mode == 2) a[3] = 1;       /* retail runs away: no columns, multiply, an odd start */
        }
        memcpy((void *)va, a, 16); memcpy(dst, dst0, SURFACE);
        retail(line ? 0x5091154 : 0x50921fb);
        memcpy(dst1, dst, SURFACE);
        memcpy((void *)va, a, 16); memcpy(dst, dst0, SURFACE);
        if (line) sgl_line_run(); else sgl_rect_run();
        if (memcmp(dst1, dst0, SURFACE)) drawn[line][mode]++;
        if (memcmp(dst, dst1, SURFACE)) {
            uint32_t i = 0; while (((uint32_t *)dst)[i] == ((uint32_t *)dst1)[i]) i++;
            bad++; out("DIFF %s mode %u clip %d (%d %d %d %d) in %d %d %d %d, colour %x at %d: before %x retail %x port %x\n", line ? "line" : "fill", mode, clip, a[0], a[1], a[2], a[3],
                       cx, cy, cw, ch, colour, (int32_t)i - 0x400, ((uint32_t *)dst0)[i], ((uint32_t *)dst1)[i], ((uint32_t *)dst)[i]);
        }
    }
    for (int i = 0; i < 8; i++) if (rounds >= 1000 && !drawn[i / 4][i % 4]) { bad++; out("kind %d never drew\n", i); }
    out("sgl_fill: %u shapes, %u + %u opaque / blended changed the target, %d differences\n", rounds, drawn[0][0] + drawn[0][1], drawn[1][0] + drawn[1][1], bad);
    return bad;
}
