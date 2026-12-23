/* display.h: what the pieces of the display part share.  Overview and settings: loader/docs/display.md. */
#ifndef DISPLAY_H
#define DISPLAY_H
#include "om.h"
#ifdef __cplusplus
extern "C" {
#endif

enum { BORDERLESS, WINDOW };
enum { SHARP, INTEGER, SMOOTH };
enum { ORIGINAL, MIRROR, CHECK, AUTO };
typedef struct {
    int mode, filter, vsync, pointer, confine, monitor, gdi, stats, renderer;     /* pointer: 1 = a cursor of Windows; monitor: 0 = the main one, else its number */
    HWND hwnd;                                          /* the game's window, NULL before it exists */
    int w, h;                                           /* the size the game draws at, as it asked for it */
    int focus;
} display;
extern display dp;

RECT dp_view(int cw, int ch, int w, int h);             /* where a picture of w x h lies in a client area of cw x ch */

/* ddraw.c */
HRESULT WINAPI dp_DirectDrawCreate(GUID *g, void **out, void *outer);
HRESULT WINAPI dp_DirectDrawEnumerateA(void *cb, void *ctx);

/* window.c: all on the game's thread */
void dp_window_init(void);
void dp_window_imports(HMODULE m);                      /* the game's coordinates for this module */
void dp_set_mode(int w, int h);                         /* the game asks for another size */
void dp_toggle(void);                                   /* borderless <-> window */
void dp_confine(void);
void dp_cursor(HCURSOR c);                              /* what the pointer looks like above the picture */
void dp_area(int *w, int *h);                          /* what a picture can fill: the monitor, or the client area of the window */
extern int dp_film;                                     /* a film is running: its window belongs above ours */

/* mirror.c: the renderer library's drawing again on the graphics card.  The first group: the game's thread */
void dp_mirror_init(void);
void dp_mirror_sgl(HMODULE sgl);                        /* it is loaded */
void dp_mirror_hook(void);                              /* the renderer library is ready: listen, if the settings want it */
int dp_mirror_frame(const void *bits, int pitch, int w, int h, unsigned serial);         /* a picture is finished; 1 = the card shows it, no copy is needed */
void dp_mirror_moved(const void *bits, int sx, int sy, int dx, int dy, int w, int h);    /* a part of the back buffer to another place in it, before or after it is done */
void dp_mirror_written(const void *bits);               /* the back buffer was changed in a way nobody describes */
int dp_mirror_next(const uint8_t **p, uint32_t *n);     /* the thread with the device: the next packet .. */
void dp_mirror_drawn(void);                             /* .. is done */
int dp_mirror_asked(uint32_t *targets, uint32_t *scale); /* the game's thread needs buffers of this size; the answer is .. */
void dp_mirror_ready(int number);                       /* .. the number from there, once the card has them */
void dp_mirror_want(int on);                            /* everything anew, please; 0 = no more */
void dp_mirror_trust(void);                             /* a comparison was right */

/* present.cpp */
void dp_present_mirror_only(void);                      /* a device and the thread, no window: for tests */
void dp_present_start(HWND h);
void dp_present_stop(void);
void dp_present_picture(const void *bits, int pitch, int w, int h);     /* copies; never waits for the screen */
void dp_present_wake(void);                             /* draw again: another size, uncovered .. */
void dp_present_black(int on);
void dp_present_again(void);                            /* a new swap chain: vsync has changed */

/* pointer.c, film.c */
void dp_pointer_init(void);
void dp_film_init(void);

/* size.c: the size of a running game */
void dp_size_init(void);

/* scroll.c: the town by the pixel */
int dp_scroll_set(const char *value);                   /* smooth | original */

#ifdef __cplusplus
}
#endif
#endif
