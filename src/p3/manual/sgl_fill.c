/* sgl_fill.c — filled rectangles (0x5092174..0x5092b48) and lines (0x5091154..0x50920c0) of the SGL, both in one colour (section ASSEG).
 *
 * One body each, equal to the MMX code that runs in the game.  The plain code would differ in "add" (it scales the colour by its alpha first) and in
 * the alpha byte; the SSE code only prefetches and writes past the cache. */
#include "sgl_blit.h"

PORT_MANUAL(0x5091154)   /* sgl_line_run */
PORT_MANUAL(0x5091490)   /* set_up_line */
PORT_MANUAL(0x50920c0)   /* clip_fill */
PORT_MANUAL(0x5092174)   /* fill_select_cpu */
PORT_MANUAL(0x50921fb)   /* sgl_rect_run */

typedef struct PACKED { uint8_t *dst; int32_t pitch, x0, y0, x1, y1; } line_args;
#define LINE (*(line_args *)0x50910d0)
typedef struct PACKED { int32_t y, x, h, w; } fill_args;
#define FILL (*(fill_args *)0x5063de0)

enum { MODE_MULTIPLY = 2, MODE_ADD = 3 };
#define OPAQUE 0xff000000u

/* retail: puts the code for this processor behind the jumps of sgl_rect_run */
int32_t fill_select_cpu(void) { return 0; }

#pragma GCC push_options
#pragma GCC target("sse2")

/* Every mode is one formula: a channel becomes d scale / 256 + plus, at most 255. */
typedef struct { two scale, plus; } ink;

static inline ink mix_ink(void)
{
    const two c = widen(pair(B.colour, B.colour));
    if (B.fill_mode == MODE_MULTIPLY) return (ink){ c, c ^ c };
    if (B.fill_mode == MODE_ADD) return (ink){ (c ^ c) + 256, widen(pair(B.colour | OPAQUE, B.colour | OPAQUE)) };
    const uint16_t alpha = (uint16_t)(B.colour >> 24);
    two plus = mul(c, (c ^ c) + alpha);
    plus[3] = plus[7] = 255;
    return (ink){ (c ^ c) + (uint16_t)(255 - alpha), plus };
}
static inline bytes16 paint(ink i, bytes16 d) { return narrow(add(mul(widen(d), i.scale), i.plus)); }
static inline int is_opaque(void) { return B.fill_mode != MODE_MULTIPLY && B.fill_mode != MODE_ADD && B.colour >> 24 == 255; }

/* Retail bug, visible in every multiplied rectangle: its loop does four pixels at a time, from an address divisible by 8 on, and packs them in the order
 * 0 2 1 3: the two in the middle of each four change places.  Rows with four or fewer left go pixel by pixel. */
static inline void swap_middles(uint32_t *out, int32_t w)
{
    if ((uintptr_t)out & 7) out++, w--;
    if (w <= 4) return;
    for (; w >= 4; w -= 4, out += 4) {
        const uint32_t t = out[1]; out[1] = out[2]; out[2] = t;
    }
}

/* A rectangle.  Quirk: without clipping an empty one still draws: one row for no rows, and "add" a
 * slanted line for no columns (a pixel per row, and the width it thinks it drew is missing from the way to the next row). */
void sgl_rect_run(void)
{
    int32_t unused = 0;
    if (B.clip) {
        if (!clip_axis(&unused, &FILL.y, &FILL.h, B.clip_y, B.clip_h) || !clip_axis(&unused, &FILL.x, &FILL.w, B.clip_x, B.clip_w)) return;
        if (FILL.h <= 0 || FILL.w <= 0) return;
    }
    const ink i = mix_ink();
    const int opaque = is_opaque();
    const int32_t w = FILL.w < 1 && B.fill_mode == MODE_ADD ? 1 : FILL.w;
    uint8_t *row = B.dst + FILL.y * B.dst_pitch + FILL.x * 4;
    if (w <= 0) return;
    for (int32_t left = FILL.h; ; row += B.dst_pitch + (w - FILL.w) * 4) {
        uint32_t *out = (uint32_t *)row;
        if (opaque) {
            uint32_t n = (uint32_t)w;
            __asm__ volatile("rep stosl" : "+D"(out), "+c"(n) : "a"(B.colour | OPAQUE) : "memory");
        } else {
            int32_t x = 0;
            for (; x < w - 1; x += 2) *(uint64_t *)(out + x) = (uint64_t)((dwords2)paint(i, load_pair(out + x)))[0];
            if (x < w) out[x] = (uint32_t)((ints4)paint(i, pair(out[x], 0)))[0];
            if (B.fill_mode == MODE_MULTIPLY) swap_middles(out, w);
        }
        if (--left <= 0) return;
    }
}

/* Where a line begins and how it goes on.  It has a main axis, on which every pixel is a step; the other one moves when a 32-bit fraction overflows. */
typedef struct {
    int32_t x, y, count;
    uint32_t fraction, step;                /* of the minor axis */
    int32_t straight, sideways;             /* bytes to the next pixel without and with the overflow */
} line_run;

#define HALF 0x80000000u

/* (high : low) / by; the quotient must fit, here as in retail */
static inline uint32_t divide(uint32_t high, uint32_t low, uint32_t by) { __asm__("divl %2" : "+a"(low), "+d"(high) : "rm"(by) : "cc"); return low; }

/* begins n main steps in: returns how far the minor axis is by then */
static inline int32_t skip_steps(line_run *r, int32_t n)
{
    const uint64_t moved = (uint64_t)(uint32_t)n * r->step + HALF;
    r->fraction = (uint32_t)moved;
    return (int32_t)(moved >> 32);
}
static inline int32_t steps_to(uint32_t minor, uint32_t rounding, uint32_t step) { return (int32_t)divide(minor, rounding, step); }

/* Clips the line and sets up the walk; always from left to right.  count <= 0 = nothing to draw.
 * Quirk: with clipping on, a line begins with half a step in the fraction (rounded to the nearest pixel), without it with 0 (cut): the two differ by a
 * pixel here and there. */
static inline line_run set_up_line(void)
{
    int32_t x0 = LINE.x0, y0 = LINE.y0, x1 = LINE.x1, y1 = LINE.y1;
    line_run r = { 0 };
    if (x0 > x1) {
        int32_t t = x0; x0 = x1; x1 = t;
        t = y0; y0 = y1; y1 = t;
    }
    const int up = y0 > y1;
    const int32_t dx = x1 - x0, dy = up ? y0 - y1 : y1 - y0, down_pitch = up ? -LINE.pitch : LINE.pitch;
    const int steep = dy > dx, diagonal = dx == dy;
    const int32_t main = steep ? dy : dx, minor = steep ? dx : dy;

    r.straight = diagonal ? down_pitch + 4 : steep ? down_pitch : 4;
    r.sideways = diagonal ? 0 : down_pitch + 4;
    r.step = diagonal ? 0 : divide((uint32_t)minor, 0, (uint32_t)main);
    r.x = x0; r.y = y0; r.count = main + 1;
    if (!B.clip) return r;

    /* pixels that lie outside of the clip range, at each end, on each axis */
    const int32_t right = B.clip_right - 1, bottom = B.clip_bottom - 1;
    const int32_t begin_x = B.clip_x - x0, begin_y = up ? y0 - bottom : B.clip_y - y0;
    const int32_t end_x = x1 - right, end_y = up ? B.clip_y - y1 : y1 - bottom;
    if (begin_x > dx || end_x > dx || begin_y > dy || end_y > dy) { r.count = 0; return r; }
    const int32_t begin_main = steep ? begin_y : begin_x, begin_minor = steep ? begin_x : begin_y;
    const int32_t end_main = steep ? end_y : end_x, end_minor = steep ? end_x : end_y;

    int32_t skip = 0, aside = 0, cut = 0;
    if (diagonal) {
        skip = begin_x > begin_y ? begin_x : begin_y;
        cut = end_x > end_y ? end_x : end_y;
        if (skip < 0) skip = 0;
        if (cut < 0) cut = 0;
        aside = skip;
    } else {
        r.fraction = HALF;
        /* retail looks at the x axis first, but for steep lines downwards; the order shows when both ends of a rounding meet */
        if (!(steep && up) && begin_main > 0) aside = skip_steps(&r, skip = begin_main);
        if (begin_minor > aside) aside = skip_steps(&r, skip = steps_to((uint32_t)begin_minor - 1, HALF, r.step) + 1);
        if (steep && up && begin_main > skip) aside = skip_steps(&r, skip = begin_main);
        if (end_minor > 0) cut = main - steps_to((uint32_t)(minor - end_minor), HALF - 1, r.step);
        if (end_main > cut) cut = end_main;
    }
    const int32_t skip_y = steep ? skip : aside;
    r.x += steep ? aside : skip;
    r.y += up ? -skip_y : skip_y;
    r.count = main - skip - cut + 1;
    return r;
}

void sgl_line_run(void)
{
    line_run r = set_up_line();
    uint8_t *at = LINE.dst + r.y * LINE.pitch + r.x * 4;
    const ink i = mix_ink();
    const int opaque = is_opaque();
    const uint32_t colour = B.colour;
    for (; r.count > 0; r.count--) {
        uint32_t *out = (uint32_t *)at;
        *out = opaque ? colour : (uint32_t)((ints4)paint(i, pair(*out, 0)))[0];
        const uint32_t before = r.fraction;
        r.fraction += r.step;
        at += r.fraction < before ? r.sideways : r.straight;
    }
}
#pragma GCC pop_options
