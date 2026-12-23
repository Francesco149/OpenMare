/* mirror.h: the SGL's drawing again on the graphics card.  mirror.c listens on the game's thread and writes packets; mirror_card.cpp draws them on the thread
 * that owns the device.  What and why: docs/plans/gpu-renderer.md, how it is used: loader/docs/display.md. */
#ifndef MIRROR_H
#define MIRROR_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

/* the entries of the SGL's section ASSEG (docs/findings/sgl-asseg.md), in the order of their addresses */
enum {
    E_KEY, E_BLEND, E_BLEND_434, E_BLEND_446, E_PAL_KEY, E_PAL_BLEND, E_PAL_BLEND_47C, E_PAL_BLEND_48E, E_ADD_COLOUR, E_ADD, E_PAL_ADD_COLOUR, E_PAL_ADD,
    E_COPY, E_PAL_COPY, E_MUL_COLOUR, E_MUL, E_MUL2, E_PAL_MUL_COLOUR, E_PAL_MUL, E_PAL_MASK, E_PAL_MASK_578,      /* 0x508d410 + 18 i */
    E_STRETCH,          /* 0x50931ff + 18 i: the same kinds without the two of the mask */
    E_SMOOTH = E_STRETCH + 19, E_SMOOTH_MUL, E_SMOOTH_MUL2,                                                         /* 0x5097c4a + 18 i */
    E_FILL, E_LINE, E_COUNT
};

/* A packet is a row of records, each with its tag in the first byte and a size divisible by 4.  Two buffers on the card: the store (pictures, palettes; places in
 * bytes) and the targets (surfaces that are drawn into, 32 bits, no gaps between the rows; places in pixels).  mirror.c hands out the places in both. */
enum { M_BEGIN = 1, M_STORE, M_TARGET, M_CALL, M_CHECK, M_FRAME };
enum { FROM_STORE, FROM_TARGET };
enum { ODD_START = 1, ODD_PITCH = 2 };                  /* the target's first pixel is not at an address divisible by 8; nor is the way to the next row */
typedef struct { uint8_t tag, unused[3]; uint32_t w, h, targets, screen, scratch, reference; } m_begin;     /* everything anew; `targets`: pixels of room.  The three places are of w x h */
typedef struct { uint8_t tag, flush, unused[2]; uint32_t at, bytes; } m_store;          /* M_STORE, M_TARGET (at: pixels): the bytes follow.  flush: calls before this one still read what was there */
typedef struct {                                        /* 96 bytes */
    uint8_t tag, entry, mode, clip;                     /* mode: of fills and lines */
    uint32_t dst; uint16_t dst_w, dst_h;
    uint32_t src; uint16_t src_w; uint8_t from, odd;
    uint32_t palette, mask;                             /* places in the store */
    int32_t sx, sy, sw, sh, dx, dy, w, h;               /* a line: from sx, sy to sw, sh, both of them drawn */
    int32_t cx, cy, cw, ch;
    uint32_t colour, key;
    uint16_t last_column, last_row;
    uint32_t caller;                                    /* the game's return address; only with renderer = check */
} m_call;
typedef struct { uint8_t tag, unused[3]; uint32_t serial, frame; } m_frame;       /* M_CHECK: the picture of the CPU is at `reference`.  M_FRAME: the screen is finished */

#define M_STORE_BYTES (128u << 20)                      /* what level 11.0 allows for one buffer, on every card */

/* ---- mirror_card.cpp: needs a device of level 11.0, else nothing of the loader but om_log ---- */
typedef struct {
    int w, h; uint32_t serial;                          /* the newest finished picture; serial 0 = none */
    uint32_t frames, calls, dispatches, compared, wrong, skipped; uint64_t bytes;
    int different;                                      /* set by a comparison that failed; the picture is the CPU's then */
    uint32_t bad_pixels; int bad[4];
} card_state;
extern card_state card;
#ifdef __cplusplus
}
struct ID3D11Device; struct ID3D11DeviceContext; struct ID3D11ShaderResourceView;
const char *card_open(ID3D11Device *d, ID3D11DeviceContext *c);     /* NULL = done, else what does not work */
void card_close(void);
int card_ready(void);                                   /* the driver has made the shaders and drawn with them; never waits */
long card_draw(const uint8_t *packet, uint32_t bytes);  /* < 0: the device is lost */
ID3D11ShaderResourceView *card_picture(void);
void card_tell(void (*log)(const char *, ...));         /* the calls where the last comparison failed */
#endif
#endif
