/* sgl_blit.h: what the hand-written drawing code of the SGL shares: its arguments (globals at the start of the section ASSEG) and the arithmetic of
 * two pixels at a time.  Used by sgl_blit.c, sgl_stretch.c and sgl_fill.c. */
#pragma once
#include "../p3rt.h"

typedef struct PACKED {
    uint32_t key;                       /* 508d018: the colour a keyed copy leaves out (without its top byte) */
    uint32_t unused_1c;
    const uint8_t *mask;                /* 508d020: 8 bits of alpha per pixel, laid out like the source */
    const uint8_t *src;                 /* 508d024 */
    uint8_t *dst;                       /* 508d028 */
    int32_t src_pitch, dst_pitch;       /* 508d02c, in bytes */
    const uint32_t *palette;            /* 508d034: 0 = the source has 32 bits */
    int32_t clip_w, clip_h;             /* 508d038 */
    int32_t clip_x, clip_y;             /* 508d040 */
    int32_t clip_right, clip_bottom;    /* 508d048: first column and row behind the clip range, for the lines */
    int32_t sx, sy, dx, dy;             /* 508d050 */
    int32_t sw, sh;                     /* 508d060: size in the source, for the stretching blitters */
    int32_t w, h;                       /* 508d068 */
    int32_t skip_x, skip_y;             /* 508d070: target pixels cut off at the left and the top */
    int32_t step_x, step_y;             /* 508d078: source pixels per target pixel, 16.16 */
    uint32_t colour;                    /* 508d080 */
    uint8_t clip;                       /* 508d084: clip against clip_x .. first */
    uint8_t fill_mode;                  /* 508d085: of the lines and filled rectangles: 2 multiply, 3 add, else blend by the alpha of the colour */
    int32_t last_column, last_row;      /* 508d086: of the source, for the smoothing blitters */
    uint8_t unused_8e[0x10];
    int32_t columns_left;               /* 508d09e: these four are retail's scratch, left behind as it leaves them */
    int32_t rows_left;                  /* 508d0a2 */
    uint32_t saved_edi, saved_esi, unused_ae;
    int32_t mask_offset;                /* 508d0b2: mask - src */
} blit_args;
_Static_assert(offsetof(blit_args, colour) == 0x68 && offsetof(blit_args, rows_left) == 0x8a && offsetof(blit_args, mask_offset) == 0x9a, "retail's layout");
#define B (*(blit_args *)0x508d018)

/* one axis: moves the start into the clip range, shortens the length.  0 = nothing left. */
static inline int clip_axis(int32_t *source, int32_t *target, int32_t *length, int32_t clip_at, int32_t clip_length)
{
    int32_t off = *target - clip_at, n = *length;
    if (off < 0) {
        n += off;
        if (n <= 0) return 0;
        *source -= off;
        *target = clip_at;
        *length = n;
        off = 0;
    }
    int32_t over = off + n - clip_length;
    if (over > 0) {
        n -= over;
        if (n <= 0) return 0;
        *length = n;
    }
    return 1;
}

/* a pixel of a row that begins at src: 32 bits, or 8 bits through the palette */
#define PIXEL(x) ((const uint32_t *)src)[x]
#define INDEXED(x) palette[src[x]]

/* --- two pixels at a time, a channel in 16 bits.  Integers only, so SSE2 does not touch the rules for floats (-mno-sse everywhere else). --- */
#pragma GCC push_options
#pragma GCC target("sse2")

typedef char bytes16 __attribute__((vector_size(16)));
typedef int32_t ints4 __attribute__((vector_size(16)));
typedef long long dwords2 __attribute__((vector_size(16)));
typedef short shorts8 __attribute__((vector_size(16)));
typedef uint16_t two __attribute__((vector_size(16)));

static inline bytes16 pair(uint32_t first, uint32_t second) { return (bytes16)(ints4){ (int32_t)first, (int32_t)second, 0, 0 }; }
static inline bytes16 load_pair(const void *p) { return (bytes16)(dwords2){ *(const long long *)p, 0 }; }
static inline two widen(bytes16 pixels) { return (two)__builtin_ia32_punpcklbw128(pixels, (bytes16){ 0 }); }
static inline bytes16 narrow(two v) { return __builtin_ia32_packuswb128((shorts8)v, (shorts8)v); }        /* a channel above 255 becomes 255 */
static inline two mul(two s, two c) { return s * c >> 8; }                                 /* s c / 256 */
static inline two mul2(two s, two d) { return s * d >> 7; }                                /* 2 s d / 256 */
static inline two add(two s, two d) { return s + d; }
static inline two blend(two s, two d)                                                      /* d + (s - d) a / 256, rounded down; a = the source's alpha */
{
    two a = __builtin_shufflevector(s, s, 3, 3, 3, 3, 7, 7, 7, 7);
    return (s * a + d * (256 - a)) >> 8;
}
#pragma GCC pop_options
