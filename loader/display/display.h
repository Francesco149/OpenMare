/* display.h: what the pieces of the display part share.  Overview and settings: loader/docs/display.md. */
#ifndef DISPLAY_H
#define DISPLAY_H
#include "om.h"
#ifdef __cplusplus
extern "C" {
#endif

enum { BORDERLESS, WINDOW };
enum { SHARP, INTEGER, SMOOTH };
typedef struct {
    int mode, filter, vsync, pointer, confine, monitor, gdi, stats;     /* pointer: 1 = a cursor of Windows; monitor: 0 = the main one, else its number */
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

/* present.cpp */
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
