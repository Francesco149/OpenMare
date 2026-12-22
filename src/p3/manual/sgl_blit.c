/* sgl_blit.c — the SGL's rectangle blitters (section ASSEG, 0x508d0c8..0x50910c9): 21 entries, one per kind of drawing.
 *
 * Retail has each one up to three times: plain assembler, MMX and SSE; the entries are jumps whose target sub_508D1E1 rewrites at the start after a
 * look at the processor.  The game takes the SSE bit away (0x5002560), so MMX is what runs, on every machine since 1997; the plain code only when the
 * options switch MMX off.  The variants differ in the low bit of a result and in the alpha byte.  Here is one body per entry, equal to the MMX one
 * (or to the only one, for the copies with a key and through a palette).
 *
 * Pixels are 32 bits, B G R A from the lowest byte.  A source is the same, or 8 bits through a palette of such pixels.  In the formulas s, d, c are
 * one channel of the source, the target and the colour of the blit; the alpha channel goes through the same formula as the others.
 *
 * The arguments are globals; the caller (sgl_Blit.. in 0x500xxxx) fills them in and calls the entry through a table. */
#include "sgl_blit.h"

PORT_MANUAL(0x508d0c8)   /* clip_blit */
PORT_MANUAL(0x508d1e1)   /* blit_select_cpu */
PORT_MANUAL(0x508d410)   /* blit_key */
PORT_MANUAL(0x508d422)   /* blit_blend */
PORT_MANUAL(0x508d434)   /* blit_blend_434 */
PORT_MANUAL(0x508d446)   /* blit_blend_446 */
PORT_MANUAL(0x508d458)   /* blit_pal_key */
PORT_MANUAL(0x508d46a)   /* blit_pal_blend */
PORT_MANUAL(0x508d47c)   /* blit_pal_blend_47c */
PORT_MANUAL(0x508d48e)   /* blit_pal_blend_48e */
PORT_MANUAL(0x508d4a0)   /* blit_add_colour */
PORT_MANUAL(0x508d4b2)   /* blit_add */
PORT_MANUAL(0x508d4c4)   /* blit_pal_add_colour */
PORT_MANUAL(0x508d4d6)   /* blit_pal_add */
PORT_MANUAL(0x508d4e8)   /* blit_copy */
PORT_MANUAL(0x508d4fa)   /* blit_pal_copy */
PORT_MANUAL(0x508d50c)   /* blit_mul_colour */
PORT_MANUAL(0x508d51e)   /* blit_mul */
PORT_MANUAL(0x508d530)   /* blit_mul2 */
PORT_MANUAL(0x508d542)   /* blit_pal_mul_colour */
PORT_MANUAL(0x508d554)   /* blit_pal_mul */
PORT_MANUAL(0x508d566)   /* blit_pal_mask */
PORT_MANUAL(0x508d578)   /* blit_pal_mask_578 */

/* clips the rectangle and finds its first pixels; 0 = nothing to draw */
static inline int clip_blit(const uint8_t **s, uint8_t **d)
{
    if (B.clip && !(clip_axis(&B.sx, &B.dx, &B.w, B.clip_x, B.clip_w) && clip_axis(&B.sy, &B.dy, &B.h, B.clip_y, B.clip_h))) return 0;
    if (B.w <= 0 || B.h <= 0) return 0;
    *s = B.src + B.src_pitch * B.sy + (B.palette ? B.sx : B.sx * 4);
    *d = B.dst + B.dst_pitch * B.dy + B.dx * 4;
    B.rows_left = B.h;
    return 1;
}

/* retail: puts the code for this processor behind the entries.  There is one body per entry now. */
void blit_select_cpu(void) { }

#pragma GCC push_options
#pragma GCC target("sse2")
/* A blitter: AT(x) gives a pixel of the source, RESULT is what becomes of two target pixels d under the source pixels s and the colour c. */
#define BLIT(NAME, AT, RESULT)                                                                                              \
    void NAME(void)                                                                                                         \
    {                                                                                                                       \
        const uint8_t *src; uint8_t *dst;                                                                                   \
        if (!clip_blit(&src, &dst)) return;                                                                                 \
        const uint32_t *palette = B.palette;                                                                                \
        const two c = widen(pair(B.colour, B.colour));                                                                            \
        const int32_t w = B.w, src_pitch = B.src_pitch, dst_pitch = B.dst_pitch, mask = B.mask - B.src;                      \
        (void)palette; (void)c; (void)mask;                                                                                 \
        do {                                                                                                                \
            uint32_t *out = (uint32_t *)dst;                                                                                \
            int32_t x = 0;                                                                                                  \
            for (; x < w - 1; x += 2) {                                                                                     \
                two s = widen(TWO_##AT(x)), d = widen(load_pair(out + x));                                                  \
                *(uint64_t *)(out + x) = (uint64_t)((dwords2)narrow(RESULT))[0];                                             \
            }                                                                                                               \
            if (x < w) {                                                                                                    \
                two s = widen(pair(AT(x), 0)), d = widen(pair(out[x], 0));                                                  \
                out[x] = (uint32_t)((dwords2)narrow(RESULT))[0];                                                            \
            }                                                                                                               \
            src += src_pitch;                                                                                               \
            dst += dst_pitch;                                                                                               \
        } while (--B.rows_left);                                                                                            \
    }
#define TWO_PIXEL(x) load_pair((const uint32_t *)src + (x))
#define TWO_INDEXED(x) pair(INDEXED(x), INDEXED((x) + 1))
#define TWO_MASKED(x) pair(MASKED(x), MASKED((x) + 1))
#define MASKED(x) ((palette[src[x]] & 0xffffff) | (uint32_t)src[mask + (x)] << 24)

BLIT(blit_blend, PIXEL, blend(mul(s, c), d))
BLIT(blit_add_colour, PIXEL, add(mul(s, c), d))
BLIT(blit_add, PIXEL, add(s, d))
BLIT(blit_mul_colour, PIXEL, mul(mul(s, c), d))
BLIT(blit_mul, PIXEL, mul(s, d))
BLIT(blit_mul2, PIXEL, mul2(s, d))
BLIT(blit_pal_blend, INDEXED, blend(mul(s, c), d))
BLIT(blit_pal_add_colour, INDEXED, add(mul(s, c), d))
BLIT(blit_pal_add, INDEXED, add(s, d))
BLIT(blit_pal_mul_colour, INDEXED, mul(mul(s, c), d))
BLIT(blit_pal_mul, INDEXED, mul(s, d))
BLIT(blit_pal_mask_pixels, MASKED, blend(mul(s, c), d))
#pragma GCC pop_options

/* The copies: a pixel goes over whole, or stays out when it equals the key in all 32 bits. */
#define COPY(NAME, AT, WHEN)                                                                                                \
    void NAME(void)                                                                                                         \
    {                                                                                                                       \
        const uint8_t *src; uint8_t *dst;                                                                                   \
        if (!clip_blit(&src, &dst)) return;                                                                                 \
        const uint32_t *palette = B.palette;                                                                                \
        const uint32_t key = B.key & 0xffffff;                                                                              \
        (void)palette; (void)key;                                                                                           \
        do {                                                                                                                \
            for (int32_t x = 0, w = B.w; x < w; x++) {                                                                      \
                uint32_t s = AT(x);                                                                                         \
                if (WHEN) ((uint32_t *)dst)[x] = s;                                                                         \
            }                                                                                                               \
            src += B.src_pitch;                                                                                             \
            dst += B.dst_pitch;                                                                                             \
        } while (--B.rows_left);                                                                                            \
    }
COPY(blit_key, PIXEL, s != key)
COPY(blit_pal_key_pixels, INDEXED, s != key)
COPY(blit_pal_copy_pixels, INDEXED, 1)

void blit_pal_key(void) { blit_pal_key_pixels(); if (!B.rows_left) B.columns_left = 0; }
void blit_pal_copy(void) { blit_pal_copy_pixels(); if (!B.rows_left) B.columns_left = 0; }
void blit_pal_mask(void) { blit_pal_mask_pixels(); if (!B.rows_left) B.mask_offset = B.mask - B.src; }

/* unchanged pixels, forward */
void blit_copy(void)
{
    const uint8_t *src; uint8_t *dst;
    if (!clip_blit(&src, &dst)) return;
    for (int32_t y = B.h; y > 0; y--, src += B.src_pitch, dst += B.dst_pitch) {
        const uint8_t *from = src; uint8_t *to = dst; uint32_t n = (uint32_t)B.w;
        __asm__ volatile("rep movsl" : "+S"(from), "+D"(to), "+c"(n) : : "memory");
    }
}

/* The table has separate entries for "alpha only", "colour only" and "both"; under MMX the three share the code of "both". */
#define SAME(fn, va) extern __typeof__(fn) fn##_##va __attribute__((alias(#fn)));
SAME(blit_blend, 434)
SAME(blit_blend, 446)
SAME(blit_pal_blend, 47c)
SAME(blit_pal_blend, 48e)
SAME(blit_pal_mask, 578)
