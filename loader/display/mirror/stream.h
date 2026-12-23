/* stream.h: what record.c writes and replay.cpp draws: the calls of the SGL's drawing code, with the pixels they need. Blocks of {tag, bytes}, then the bytes. */
#pragma once
#include <stdint.h>

/* the entries of the section ASSEG (docs/findings/sgl-asseg.md), in the order of their addresses */
enum {
    E_KEY, E_BLEND, E_BLEND_434, E_BLEND_446, E_PAL_KEY, E_PAL_BLEND, E_PAL_BLEND_47C, E_PAL_BLEND_48E, E_ADD_COLOUR, E_ADD, E_PAL_ADD_COLOUR, E_PAL_ADD,
    E_COPY, E_PAL_COPY, E_MUL_COLOUR, E_MUL, E_MUL2, E_PAL_MUL_COLOUR, E_PAL_MUL, E_PAL_MASK, E_PAL_MASK_578,      /* 0x508d410 + 18 i */
    E_STRETCH,          /* 0x50931ff + 18 i: the same kinds without the two of the mask */
    E_SMOOTH = E_STRETCH + 19, E_SMOOTH_MUL, E_SMOOTH_MUL2,                                                         /* 0x5097c4a + 18 i */
    E_FILL, E_LINE, E_COUNT
};
enum { T_FRAME = 1, T_PIXELS, T_PALETTE, T_OP, T_UPLOAD, T_PICTURE, T_SHIFT, T_SHOW };

typedef struct { uint32_t id, w, h, bpp; } s_pixels;                /* T_PIXELS: a picture used as a source, new or changed; rows without gaps follow. T_PICTURE: a target's true content, to compare */
typedef struct { uint32_t id; uint32_t colour[256]; } s_palette;
typedef struct {
    uint32_t entry, src, dst, mask, palette;                         /* ids: the address of the pixels */
    int32_t sx, sy, sw, sh, dx, dy, w, h;                            /* a line: from sx, sy to sw, sh, both of them drawn */
    int32_t clip, cx, cy, cw, ch;
    uint32_t colour, key, mode;                                      /* mode: of fills and lines */
    int32_t last_column, last_row;
    uint32_t odd;                                                    /* a fill: 1 = the target's first pixel is not at an address divisible by 8 */
    uint32_t caller;                                                 /* the game's return address */
} s_op;
typedef struct { uint32_t id; int32_t x, y, w, h; } s_upload;       /* T_UPLOAD: written around the entries; pixels follow */
typedef struct { int32_t sx, sy, dx, dy, w, h; } s_shift;           /* T_SHIFT: the back buffer into itself. T_SHOW: secondary to back buffer */
typedef struct { uint32_t frame, scene; } s_frame;
