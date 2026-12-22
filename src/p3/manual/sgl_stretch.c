/* sgl_stretch.c — the SGL's stretching blitters (section ASSEG): 19 entries that repeat or leave out pixels (0x5092dd0..0x50979a0) and 3 that
 * interpolate between four (0x50979a0..0x5099049).
 *
 * Same scheme as sgl_blit.c, same arguments plus the size in the source (sw, sh): positions run in 16.16 fixed point, begin half a step in, and are
 * cut, not rounded.  One body per entry, equal to what runs in the game: the MMX one, or the plain one for the four copies (with a key, through a
 * palette), whose faster variants need the SSE bit that 0x5002560 clears.  The SSE bodies would draw the same pixels: they only prefetch and write past the cache.
 *
 * Retail keeps its loop counters in words of its own between the two groups of code (0x5092e04.., 0x50979b0..); nothing else reads them and they are
 * not kept here. */
#include "sgl_blit.h"

PORT_MANUAL(0x5092dd0)   /* stretch_nothing */
PORT_MANUAL(0x5092e18)   /* clip_stretch */
PORT_MANUAL(0x5092fdf)   /* stretch_select_cpu */
PORT_MANUAL(0x50931ff)   /* stretch_key */
PORT_MANUAL(0x5093211)   /* stretch_blend */
PORT_MANUAL(0x5093223)   /* stretch_blend_223 */
PORT_MANUAL(0x5093235)   /* stretch_blend_235 */
PORT_MANUAL(0x5093247)   /* stretch_pal_key */
PORT_MANUAL(0x5093259)   /* stretch_pal_blend */
PORT_MANUAL(0x509326b)   /* stretch_pal_blend_26b */
PORT_MANUAL(0x509327d)   /* stretch_pal_blend_27d */
PORT_MANUAL(0x509328f)   /* stretch_add_colour */
PORT_MANUAL(0x50932a1)   /* stretch_add */
PORT_MANUAL(0x50932b3)   /* stretch_pal_add_colour */
PORT_MANUAL(0x50932c5)   /* stretch_pal_add */
PORT_MANUAL(0x50932d7)   /* stretch_copy */
PORT_MANUAL(0x50932e9)   /* stretch_pal_copy */
PORT_MANUAL(0x50932fb)   /* stretch_mul_colour */
PORT_MANUAL(0x509330d)   /* stretch_mul */
PORT_MANUAL(0x509331f)   /* stretch_mul2 */
PORT_MANUAL(0x5093331)   /* stretch_pal_mul_colour */
PORT_MANUAL(0x5093343)   /* stretch_pal_mul */
PORT_MANUAL(0x5097bd6)   /* smooth_select_cpu */
PORT_MANUAL(0x5097c4a)   /* smooth_copy */
PORT_MANUAL(0x5097c5c)   /* smooth_mul */
PORT_MANUAL(0x5097c6e)   /* smooth_mul2 */

/* one axis of the target: what lies before the clip range goes to *skip, the length ends with the range.  0 = nothing left. */
static inline int clip_target(int32_t *target, int32_t *length, int32_t *skip, int32_t clip_at, int32_t clip_length)
{
    int32_t off = *target - clip_at, n = *length, room = clip_length - off;
    if (off < 0) {
        *target = clip_at;
        *skip = -off;
    }
    if (room <= 0) return 0;
    if (room < n) n = room;
    if (off < 0) n += off;
    if (n <= 0) return 0;
    *length = n;
    return 1;
}

/* Steps, clipping, first position in the source (sx and sy become 16.16) and first target pixel; 0 = nothing to draw.  The steps come from the size
 * before clipping.  Retail also draws "negative" sizes, until it leaves the memory; here they are nothing. */
static inline int clip_stretch(uint8_t **d)
{
    if (B.w <= 0 || B.h <= 0) return 0;
    B.step_y = (int32_t)(((uint32_t)B.sh << 16) / (uint32_t)B.h);
    B.step_x = (int32_t)(((uint32_t)B.sw << 16) / (uint32_t)B.w);
    B.skip_x = B.skip_y = 0;
    if (B.clip && !(clip_target(&B.dy, &B.h, &B.skip_y, B.clip_y, B.clip_h) && clip_target(&B.dx, &B.w, &B.skip_x, B.clip_x, B.clip_w))) return 0;
    B.sy = B.step_y * B.skip_y + (int32_t)((uint32_t)B.sy << 16) + (int32_t)((uint32_t)B.step_y >> 1);
    B.sx = B.step_x * B.skip_x + (int32_t)((uint32_t)B.sx << 16) + (int32_t)((uint32_t)B.step_x >> 1);
    *d = B.dst + B.dst_pitch * B.dy + B.dx * 4;
    return 1;
}

/* retail: an empty function next to the family (0x5092dd0), and the two that put the code for this processor behind the entries */
void stretch_nothing(void) { }
void stretch_select_cpu(void) { }
void smooth_select_cpu(void) { }

#pragma GCC push_options
#pragma GCC target("sse2")

/* A stretching blitter: AT(x) gives a pixel of the source, RESULT is what becomes of two target pixels d under the source pixels s and the colour c. */
#define STRETCH(NAME, AT, RESULT)                                                                                           \
    void NAME(void)                                                                                                         \
    {                                                                                                                       \
        uint8_t *dst;                                                                                                       \
        if (!clip_stretch(&dst)) return;                                                                                    \
        const uint32_t *palette = B.palette;                                                                                \
        const two c = widen(pair(B.colour, B.colour));                                                                      \
        const int32_t w = B.w;                                                                                              \
        const uint32_t step = (uint32_t)B.step_x;                                                                           \
        uint32_t v = (uint32_t)B.sy;                                                                                        \
        (void)palette; (void)c;                                                                                             \
        for (int32_t y = B.h; y > 0; y--, v += (uint32_t)B.step_y, dst += B.dst_pitch) {                                    \
            const uint8_t *src = B.src + (int32_t)(v >> 16) * B.src_pitch;                                                  \
            uint32_t *out = (uint32_t *)dst, u = (uint32_t)B.sx;                                                            \
            int32_t x = 0;                                                                                                  \
            for (; x < w - 1; x += 2, u += 2 * step) {                                                                      \
                two s = widen(pair(AT(u >> 16), AT((u + step) >> 16))), d = widen(load_pair(out + x));                      \
                *(uint64_t *)(out + x) = (uint64_t)((dwords2)narrow(RESULT))[0];                                            \
            }                                                                                                               \
            if (x < w) {                                                                                                    \
                two s = widen(pair(AT(u >> 16), 0)), d = widen(pair(out[x], 0));                                            \
                out[x] = (uint32_t)((dwords2)narrow(RESULT))[0];                                                            \
            }                                                                                                               \
        }                                                                                                                   \
    }

STRETCH(stretch_blend, PIXEL, blend(mul(s, c), d))
STRETCH(stretch_add_colour, PIXEL, add(mul(s, c), d))
STRETCH(stretch_add, PIXEL, add(s, d))
STRETCH(stretch_mul_colour, PIXEL, mul(mul(s, c), d))
STRETCH(stretch_mul, PIXEL, mul(s, d))
STRETCH(stretch_mul2, PIXEL, mul2(s, d))
STRETCH(stretch_pal_blend, INDEXED, blend(mul(s, c), d))
STRETCH(stretch_pal_add_colour, INDEXED, add(mul(s, c), d))
STRETCH(stretch_pal_add, INDEXED, add(s, d))
STRETCH(stretch_pal_mul_colour, INDEXED, mul(mul(s, c), d))
STRETCH(stretch_pal_mul, INDEXED, mul(s, d))

/* The smoothing blitters.  Positions have 15 bits of fraction here, so that a fraction fits a signed word; a channel is held times 128 (corners),
 * 64 (between two rows), 32 (the pixel), and every product is rounded down.  The four corners are the pixel, its right and lower neighbours; the last
 * column and row (last_column, last_row) are their own neighbours. */
static inline shorts8 times(shorts8 a, shorts8 fraction) { return __builtin_ia32_pmulhw128(a, fraction); }        /* a x fraction / 2 */
static inline shorts8 corners(const uint32_t *at, int inside) { return (shorts8)(widen(inside ? load_pair(at) : pair(at[0], at[0])) << 7); }
static inline shorts8 all(uint32_t fraction) { short f = (short)(fraction & 0x7fff); return (shorts8){ f, f, f, f, f, f, f, f }; }

/* RESULT: what becomes of the target pixel d under the interpolated pixel s.  A channel of s can be -1 (two roundings down); a copy makes 0 of it,
 * a product takes it for 65535, as retail does.
 * Quirk: the corners are only fetched again when the fraction did not grow.  When the picture shrinks (step of 1 or more) it can grow although the
 * column changed, and the pixel is then drawn from the corners of the column before. */
#define SMOOTH(NAME, RESULT)                                                                                                \
    void NAME(void)                                                                                                         \
    {                                                                                                                       \
        uint8_t *dst;                                                                                                       \
        if (!clip_stretch(&dst)) return;                                                                                    \
        uint32_t v = (uint32_t)B.sy >> 1;                                                                                   \
        const uint32_t step = B.step_x = (int32_t)((uint32_t)B.step_x >> 1), first = B.sx = (int32_t)((uint32_t)B.sx >> 1); \
        B.step_y = (int32_t)((uint32_t)B.step_y >> 1);                                                                      \
        do {                                                                                                                \
            const int32_t row = (int32_t)(v >> 15);                                                                         \
            const uint8_t *upper = B.src + row * B.src_pitch, *lower = row < B.last_row ? upper + B.src_pitch : upper;      \
            const shorts8 down = all(v);                                                                                    \
            uint32_t *out = (uint32_t *)dst, u = first, before;                                                             \
            int32_t left = B.w;                                                                                             \
            do {                                                                                                            \
                const int32_t column = (int32_t)(u >> 15);                                                                  \
                const shorts8 above = corners((const uint32_t *)upper + column, column != B.last_column),                   \
                              below = corners((const uint32_t *)lower + column, column != B.last_column),                   \
                              edges = times(below - above, down) + (shorts8)((two)above >> 1),                              \
                              slope = __builtin_shufflevector(edges, edges, 4, 5, 6, 7, 4, 5, 6, 7) - edges,                \
                              start = (shorts8)((two)edges >> 1);                                                           \
                do {                                                                                                        \
                    const two s = (two)((times(slope, all(u)) + start) >> 5), d = widen(pair(*out, 0));                     \
                    (void)d;                                                                                                \
                    *out++ = (uint32_t)((ints4)narrow(RESULT))[0];                                                          \
                    before = u & 0x7fff;                                                                                    \
                    u += step;                                                                                              \
                } while (--left && (u & 0x7fff) > before);                                                                  \
            } while (left);                                                                                                 \
            v += (uint32_t)B.step_y;                                                                                        \
            dst += B.dst_pitch;                                                                                             \
        } while (--B.h);                                                                                                    \
    }

SMOOTH(smooth_copy, s)
SMOOTH(smooth_mul, mul(s, d))
SMOOTH(smooth_mul2, mul2(s, d))
#pragma GCC pop_options

/* The copies: a pixel goes over whole, or stays out when it equals the key in all 32 bits. */
#define STRETCH_COPY(NAME, AT, WHEN)                                                                                        \
    static inline void NAME(uint32_t key)                                                                                   \
    {                                                                                                                       \
        uint8_t *dst;                                                                                                       \
        if (!clip_stretch(&dst)) return;                                                                                    \
        const uint32_t *palette = B.palette, step = (uint32_t)B.step_x;                                                     \
        const int32_t w = B.w;                                                                                              \
        uint32_t v = (uint32_t)B.sy;                                                                                        \
        (void)palette; (void)key;                                                                                           \
        for (int32_t y = B.h; y > 0; y--, v += (uint32_t)B.step_y, dst += B.dst_pitch) {                                    \
            const uint8_t *src = B.src + (int32_t)(v >> 16) * B.src_pitch;                                                  \
            uint32_t u = (uint32_t)B.sx;                                                                                    \
            for (int32_t x = 0; x < w; x++, u += step) {                                                                    \
                const uint32_t s = AT(u >> 16);                                                                             \
                if (WHEN) ((uint32_t *)dst)[x] = s;                                                                         \
            }                                                                                                               \
        }                                                                                                                   \
    }
STRETCH_COPY(copy_pixels, PIXEL, 1)
STRETCH_COPY(copy_indexed, INDEXED, 1)
STRETCH_COPY(copy_pixels_but, PIXEL, s != key)
STRETCH_COPY(copy_indexed_but, INDEXED, s != key)

void stretch_copy(void) { copy_pixels(0); }
void stretch_pal_copy(void) { copy_indexed(0); }
void stretch_key(void) { copy_pixels_but(B.key & 0xffffff); }
void stretch_pal_key(void) { copy_indexed_but(B.key & 0xffffff); }

/* The table has separate entries for "alpha only", "colour only" and "both"; under MMX the three share the code of "both". */
#define SAME(fn, va) extern __typeof__(fn) fn##_##va __attribute__((alias(#fn)));
SAME(stretch_blend, 223)
SAME(stretch_blend, 235)
SAME(stretch_pal_blend, 26b)
SAME(stretch_pal_blend, 27d)
