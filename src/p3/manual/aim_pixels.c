/* aim_pixels.c — the hand-written pixel code of AIM.dll, the image library (its section ASSEG, 0x515d000..0x515dec6): halving a picture for the next
 * smaller mipmap, and converting pictures of 32 or 24 bits to 16.
 *
 * Arguments are globals the callers fill in just before.  Channels lie B G R A from the lowest byte. */
#include "../p3rt.h"

PORT_MANUAL(0x515d024)   /* halve_picture */
PORT_MANUAL(0x515d04a)   /* halve_row */
PORT_MANUAL(0x515d04f)   /* halve_column */
PORT_MANUAL(0x515d630)   /* convert_select_cpu */
PORT_MANUAL(0x515d667)   /* convert_32_to_rgb16 */
PORT_MANUAL(0x515dad7)   /* convert_32_to_argb16 */
PORT_MANUAL(0x515dbe3)   /* convert_24_to_argb16 */
PORT_MANUAL(0x515dde0)   /* convert_24_to_rgb16 */

typedef struct PACKED {
    const uint8_t *src;
    uint8_t *dst;
    int32_t src_pitch, dst_pitch;           /* bytes */
    int32_t w, h;                           /* of the smaller picture */
} halve_args;
#define HALVE (*(halve_args *)0x515d000)

/* Four pixels to one.  Alpha is the mean; a colour is the mean weighted by alpha, so that what is invisible does not bleed in, or the plain mean where
 * all four are invisible.  The order of reads and writes is retail's: source and target may be the same picture. */
void STDCALL halve_picture(void)
{
    const uint8_t *upper = HALVE.src;
    uint8_t *row = HALVE.dst;
    for (int32_t y = HALVE.h; y > 0; y--, upper += 2 * HALVE.src_pitch, row += HALVE.dst_pitch) {
        const uint8_t *a = upper, *b = upper + HALVE.src_pitch;
        uint8_t *d = row;
        for (int32_t x = HALVE.w; x > 0; x--, a += 8, b += 8, d += 4) {
            const uint32_t alpha = (uint32_t)a[3] + a[7] + b[3] + b[7];
            d[3] = (uint8_t)(alpha >> 2);
            for (int k = 2; k >= 0; k--)
                d[k] = (uint8_t)(alpha ? ((uint32_t)a[k] * a[3] + (uint32_t)a[k + 4] * a[7] + (uint32_t)b[k] * b[3] + (uint32_t)b[k + 4] * b[7]) / alpha
                                       : ((uint32_t)a[k] + a[k + 4] + b[k] + b[k + 4]) >> 2);
        }
    }
}

/* the mean of two pixels, all four channels alike; the lowest two bits of each are lost */
static inline uint32_t mean(uint32_t a, uint32_t b) { return ((a & 0xfcfcfcfc) >> 1) + ((b & 0xfcfcfcfc) >> 1); }

/* a picture that is one row high: only the width shrinks */
void STDCALL halve_row(void)
{
    const uint32_t *s = (const uint32_t *)HALVE.src; uint32_t *d = (uint32_t *)HALVE.dst;
    for (int32_t x = 0; x < HALVE.w; x++) d[x] = mean(s[2 * x], s[2 * x + 1]);
}
/* a picture that is one column wide */
void STDCALL halve_column(void)
{
    const uint8_t *s = HALVE.src; uint8_t *d = HALVE.dst;
    for (int32_t y = HALVE.h; y > 0; y--, s += 2 * HALVE.src_pitch, d += HALVE.dst_pitch) *(uint32_t *)d = mean(*(const uint32_t *)s, *(const uint32_t *)(s + HALVE.src_pitch));
}

typedef struct PACKED {
    const uint8_t *src;                     /* 515d5a0 */
    uint8_t *dst;
    int32_t w, h;
    int32_t src_pitch, dst_pitch;           /* bytes */
    uint32_t shift_r, shift_g, shift_b, shift_a;    /* 515d5b8: how far a channel in the upper byte of a word goes down */
    uint32_t mask_r, mask_g, mask_b, mask_a;        /* 515d5c8 */
} convert_args;
#define CONVERT (*(convert_args *)0x515d5a0)
#define MASK_R_565 0xf800
#define MASK_R_555 0x7c00

/* retail: chooses the MMX loop of convert_32_to_rgb16.  Its SSE variant makes the same pixels. */
void STDCALL convert_select_cpu(void) { }

/* Puts a channel into the upper byte of a register, moves it to its place and cuts it out.  Quirk: the lower byte still holds the result of the pixel
 * before, which shows only for masks wider than the 8 bits of a channel. */
static inline uint32_t place(uint32_t was, uint8_t channel, uint32_t shift, uint32_t mask) { return ((was & ~0xff00u) | (uint32_t)channel << 8) >> (shift & 31) & mask; }

/* bytes: of a source pixel.  alpha: 0 none, 1 from the source, 2 always 255.  r, g, b: what the three registers hold at the start. */
static inline __attribute__((always_inline)) void convert(int bytes, int alpha, uint32_t r, uint32_t g, uint32_t b)
{
    const convert_args c = CONVERT;
    const uint8_t *src = c.src; uint8_t *dst = c.dst;
    const int blue_first = alpha == 1;      /* this loop collects the channels the other way round */
    for (int32_t y = c.h; y > 0; y--, src += c.src_pitch, dst += c.dst_pitch) {
        const uint8_t *s = src; uint16_t *d = (uint16_t *)dst;
        uint32_t a = 0;
        for (int32_t x = c.w; x > 0; x--, s += bytes) {
            r = place(r, s[2], c.shift_r, c.mask_r);
            g = place(g, s[1], c.shift_g, c.mask_g);
            b = place(b, s[0], c.shift_b, c.mask_b);
            if (alpha) a = place(a, alpha == 1 ? s[3] : 255, c.shift_a, c.mask_a);
            const uint32_t pixel = r | g | b | a;
            if (blue_first) { g |= b; r = pixel; } else { g |= r; b = pixel; }
            *d++ = (uint16_t)pixel;
        }
    }
}

/* The common 16-bit formats 5-6-5 and 5-5-5 are known by the mask of red alone; every full four pixels of a row then go this way, the rest of the
 * row by the masks. */
static inline void convert_known(int is_565, int32_t w)
{
    const uint8_t *src = CONVERT.src; uint8_t *dst = CONVERT.dst;
    for (int32_t y = CONVERT.h; y > 0; y--, src += CONVERT.src_pitch, dst += CONVERT.dst_pitch)
        for (int32_t x = 0; x < w; x++) {
            const uint32_t p = ((const uint32_t *)src)[x];
            ((uint16_t *)dst)[x] = (uint16_t)(is_565 ? (p >> 8 & 0xf800) | (p >> 5 & 0x07e0) | (p >> 3 & 0x1f) : (p >> 9 & 0x7c00) | (p >> 6 & 0x03e0) | (p >> 3 & 0x1f));
        }
}

void STDCALL convert_32_to_rgb16(void)
{
    const int32_t fours = CONVERT.w & ~3;
    if (fours && (CONVERT.mask_r == MASK_R_565 || CONVERT.mask_r == MASK_R_555)) {
        convert_known(CONVERT.mask_r == MASK_R_565, fours);
        CONVERT.w -= fours;
        if (!CONVERT.w) return;
        CONVERT.dst += 2 * fours;
        CONVERT.src += 4 * fours;
    }
    convert(4, 0, 0, 0, 0);
}
void STDCALL convert_32_to_argb16(void) { convert(4, 1, 0, 0, 0); }
void STDCALL convert_24_to_argb16(void) { convert(3, 2, CONVERT.mask_r, CONVERT.mask_g, (uint32_t)CONVERT.h); }
void STDCALL convert_24_to_rgb16(void) { convert(3, 0, 0, 0, 0); }
