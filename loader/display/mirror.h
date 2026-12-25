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
enum { M_BEGIN = 1, M_STORE, M_TARGET, M_CALL, M_CHECK, M_FRAME, M_FONT, M_WORLD, M_RIPPLES, M_PICTURE, M_VIEW, M_GROUND };
enum { FROM_STORE, FROM_TARGET };
enum { ODD_START = 1, ODD_PITCH = 2, NEAR_ONE = 4 };    /* NEAR_ONE: of the town, a pixel of which gets less than 1.5 of the screen's, on a chip that has to save.  The others: the target's first pixel is not at an address divisible by 8; nor is the way to the next row */
typedef struct { uint8_t tag, scale, fine, unused; uint32_t w, h, targets, large, screen, scratch, reference, epoch, view; } m_begin;     /* everything anew; `targets`: pixels of room, of which those below `large` exist at scale N too.  The three places are of w x h.  All numbers in all records are those of scale 1, but `view`: pixels of room for the zoomed views at a scale of their own.  fine: pictures may be enlarged */
typedef struct { uint8_t tag, flush; uint16_t w; uint32_t at, bytes; } m_store;         /* M_STORE, M_TARGET (at: pixels; w: of a row): the bytes follow.  flush: calls before this one still read what was there */
typedef struct { uint8_t tag, font, cell_w, cell_h; uint16_t w, h; uint32_t bytes; } m_font;    /* the picture with the letters of a font, 8 bits of coverage a pixel: follows */
typedef struct {                                        /* 96 bytes */
    uint8_t tag, entry, mode, clip;                     /* mode: of fills and lines; else the font whose letters are the source, 1..6, 0 = none */
    uint32_t dst; uint16_t dst_w, dst_h;
    uint32_t src; uint16_t src_w; uint8_t from, odd;
    uint32_t palette, mask;                             /* places in the store */
    int32_t sx, sy, sw, sh, dx, dy, w, h;               /* a line: from sx, sy to sw, sh, both of them drawn */
    int32_t cx, cy, cw, ch;
    uint32_t colour, key;
    uint16_t last_column, last_row;
    uint32_t caller;                                    /* the game's return address; only with renderer = check */
} m_call;
typedef struct {                                        /* the zoomed town into its place on the screen: x, y, w, h of dst shows src from cx, cy on, `step` of its pixels for one of the game's */
    uint8_t tag, filter, unused[2];
    uint32_t dst; uint16_t dst_w, dst_h; uint32_t src; uint16_t src_w, src_h;
    int32_t x, y, w, h, x0, y0, x1, y1;                 /* x0 .. y1: the part of src that has been drawn */
    float cx, cy, step;
    uint32_t over;                                      /* not 0: src and this are the same calls over black and over white, to be laid over what dst has */
} m_world;
typedef struct {                                        /* the ripples of the zoomed town: `count` blocks of 8 x 8, their places (int16_t x, y) follow.  heights: for each 9 x 9 bytes in the store; x0 .. y1: the part of dst that is the town's */
    uint8_t tag, unused; uint16_t count; uint32_t dst; uint16_t dst_w, dst_h; uint32_t heights; int32_t x0, y0, x1, y1;
} m_ripples;
typedef struct { uint8_t tag, large, unused[2]; uint32_t serial, frame; } m_frame;        /* M_CHECK: the picture of the CPU is at `reference`; large: the picture of scale N has to be that of scale 1 as well.  M_FRAME: the screen is finished */

/* only with m_begin.fine (fine.cpp) */
typedef struct { uint8_t tag, bpp; uint16_t slot; uint32_t at; uint16_t w, h; uint32_t palette; } m_picture;       /* picture `slot` of mirror.c (1 .. 4096): the next M_STORE at `at` are this picture, then its palette of 1,024 bytes, if it has one */
typedef struct { uint8_t tag, scale, unused[2]; uint32_t world, white; uint16_t w, h; } m_view;     /* the next calls into `world` (and `white`, ~0 = none) are drawn at this scale.  1: as everything else */
typedef struct {                                        /* the town's ground: its buffer goes round.  Pixel x, y of the buffer is x + map_x, y + map_y of the map, or a whole buffer more */
    uint8_t tag, unused[3]; uint32_t at, bare, light; uint16_t w, h; int32_t map_x, map_y, left, top; uint32_t town;         /* bare, light: targets of the same size for the ground without its light, and the light.  left, top: the first pixel of the map that is there */
} m_ground;

#define M_STORE_BYTES (128u << 20)                      /* what level 11.0 allows for one buffer, on every card */

/* ---- mirror_card.cpp: needs a device of level 11.0, else nothing of the loader but om_log ---- */
typedef struct {
    int w, h, scale; uint32_t serial;                   /* the newest finished picture, of w * scale x h * scale; serial 0 = none */
    volatile int frugal;                                /* a chip that shares memory and power with the processor: a laptop's, a handheld's.  Nothing is drawn there that the screen cannot show */
    volatile int no_world;                              /* .. nor for the zoomed town */
    volatile int view_limit;                            /* the zoomed view at no larger a scale than this for now: the card is weak, or busy with something else.  0 = no limit */
    volatile int no_view;                               /* .. nor for that at a larger scale */
    volatile uint32_t late;                             /* so many packets came while the last but one was not finished: the card falls behind.  How long it draws says nothing: one that saves power takes its time */
    volatile int limit;                                 /* the card had no room for a larger scale than this; 0 = nothing is known */
    volatile uint32_t fonts;                            /* epoch << 8 | a bit for each font whose larger letters are in use */
    uint32_t frames, calls, dispatches, compared, wrong, skipped; uint64_t bytes;
    int different;                                      /* set by a comparison that failed; the picture is the CPU's then */
    uint32_t bad_pixels; int bad[4];
} card_state;
extern card_state card;
enum { CELLS_ACROSS = 3, CELLS_DOWN = 64, CELL_SIZE = 32 };
extern volatile long fine_cells[CELLS_DOWN][CELLS_ACROSS];      /* parts of the screen that have finer pictures now and have to be drawn again: a bit for each 32 x 32 pixels.  The game's thread takes them */
extern volatile int fine_wanted;                        /* [display] pictures */
extern volatile int fine_off;                           /* the card is too slow, or has no room */

/* ---- mirror_font.c: the fonts N times as large, made on a thread of its own from the game's.  For one thread at a time ---- */
enum { FONTS = 6, SCALES = 4 };
void font_want(const m_font *f, int scale);
const uint8_t *font_made(int font, int scale, uint32_t *bytes);         /* f->w * scale x f->h * scale, or NULL: not yet */
#ifdef __cplusplus
}
struct ID3D11Device; struct ID3D11DeviceContext; struct ID3D11ShaderResourceView; struct ID3D11UnorderedAccessView;
const char *card_open(ID3D11Device *d, ID3D11DeviceContext *c);     /* NULL = done, else what does not work */
void card_close(void);
void card_prepare(uint32_t targets, uint32_t large, uint32_t scale, uint32_t view, int fine);    /* the buffers for the next M_BEGIN: 0.1 s for a large screen */
int card_ready(void);                                   /* the driver has made what card_open and card_prepare want; never waits */
void card_handed(void);                                 /* a packet is complete */
int card_free(void);                                    /* at most one of the packets handed on is not finished; never waits */
long card_draw(const uint8_t *packet, uint32_t bytes);  /* < 0: the device is lost */
void card_plain(int on);                                /* a test: the picture of scale 1 in the same size; 0 = back */
ID3D11ShaderResourceView *card_picture(void);           /* w * scale x h * scale */

/* ---- fine.cpp: the game's pictures enlarged by a small network, a slice of the card's time after each picture shown.  loader/docs/display.md "Larger pictures" ---- */
struct fine_op { int x0, y0, x1, y1; int bounds[4]; uint32_t fine[4]; };                     /* a part of the call's rectangle on the target; what goes into Op */
const char *fine_open(ID3D11Device *d, ID3D11DeviceContext *c);
void fine_close(void);
int fine_ready(void);                                   /* 0: it does not work here, or the card is too slow */
ID3D11ShaderResourceView *fine_pages(void);
void fine_begin(void);                                  /* M_BEGIN: the store is empty; what is finished stays */
void fine_picture(const m_picture *p);
void fine_store(uint32_t at, const uint8_t *p, uint32_t bytes);
int fine_call(const m_call *c, int kind, int scale, int on_screen, int x0, int y0, int x1, int y1, fine_op *to, int room);     /* how many parts; 0 = as ever */
void fine_ground(const m_ground *g);
int fine_tile(const m_call *c);                         /* a call into the ground: its mark */
int fine_ground_copy(int sx, int sy, int x0, int y0, int x1, int y1, int scale, int on_screen, fine_op *to, int room);
void fine_frame(void);                                  /* M_FRAME */
void fine_work(ID3D11UnorderedAccessView *targets, ID3D11ShaderResourceView *store_view, int whole, double ms, int view_scale);     /* after a picture is shown, which took the card `ms`; view_scale: that of the zoomed view in it.  whole: nothing is half drawn at the moment, so pieces may be cut out */
void card_tell(void (*log)(const char *, ...));         /* the calls where the last comparison failed */
void card_after(void);                                  /* the picture is on its way to the screen: time for fine.cpp */
#endif
#endif
