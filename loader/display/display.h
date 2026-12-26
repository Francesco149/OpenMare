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
extern char dp_card[128], dp_slow_card[128];             /* the graphics card's name; the one that was too slow for the mirror, from settings.ini: it is not tried again until the player touches the setting */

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
void dp_mouse_again(void);                              /* the game hears once more where the mouse is */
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
int dp_mirror_asked(uint32_t *targets, uint32_t *large, uint32_t *scale, uint32_t *view, int *fine); /* the game's thread needs buffers of this size; the answer is .. */
void dp_mirror_ready(int number);                       /* .. the number from there, once the card has them */
void dp_mirror_want(int on);                            /* everything anew, please; 0 = no more */
extern int dp_mirror_off;                               /* the card takes no part any more, until the next start */
void dp_mirror_trust(void);                             /* a comparison was right */
void dp_mirror_redraw(void);                            /* everything on the screen is drawn in this turn */
void dp_mirror_back(void);                              /* .. because a zoom has ended: the CPU draws the view again, and the card goes on from its surface */
void dp_mirror_forgive(void);                           /* the player wants it tried again */
unsigned dp_mirror_troubles(void);                      /* so many times the card has failed */
int dp_mirror_alive(void);                              /* it listens */
int dp_mirror_trusted(void);                            /* .. and is shown */
void dp_mirror_world(int begin);                        /* around the drawing of the town, while dp_zoom.on */
enum { SEA_END, SEA_GROUND, SEA_MARKS, SEA_ABOVE };     /* the sea map, while dp_sea.on: what is zoomed, what keeps its size, what is zoomed and lies over that */
void dp_mirror_sea(int layer);
void dp_mirror_flat(int on);                            /* the next marks are where they belong on the screen already */
int dp_mirror_mark_at(int x, int y);                    /* the last picture has such a mark there */

/* present.cpp */
void dp_present_mirror_only(void);                      /* a device and the thread, no window: for tests */
void dp_present_start(HWND h);
void dp_present_stop(void);
void dp_present_picture(const void *bits, int pitch, int w, int h);     /* copies; never waits for the screen */
void dp_present_wake(void);                             /* draw again: another size, uncovered .. */
void dp_present_counts(LONG *made, LONG *shown);         /* pictures since the start */
DWORD dp_present_held(void);                            /* for so many ms the screen has not taken a picture: it changes its mode, sleeps .. */
void dp_present_black(int on);
void dp_present_again(void);                            /* a new swap chain: vsync has changed */

/* pointer.c, film.c */
void dp_pointer_init(void);
void dp_film_init(void);

/* size.c: the size of a running game */
void dp_size_init(void);

/* scroll.c: the town by the pixel */
int dp_scroll_set(const char *value);                   /* smooth | original */
void dp_scroll_place(int *view, double x, double y);    /* the origin there, or as near as the map allows */

/* zoom.c: the town larger or smaller than drawn */
typedef struct {
    int enabled;                                        /* the setting, and everything is hooked */
    int need;                                           /* the card has to listen, even where the picture is not enlarged */
    int on;                                             /* in this turn the view has a target of its own; everything below is about it */
    int test;                                           /* .. at zoom 1, and the CPU draws too */
    int drawing;                                        /* the town is being drawn, zoomed or not */
    int world, label;                                   /* the view is being drawn at the moment; a label of a ship */
    int x, y, w, h;                                     /* the view's place on the screen */
    double z, cx, cy;                                   /* zoom; the corner of what is seen, from the view's own, in its pixels */
    uint32_t sprite[4], arrow; int bob;                 /* sea map: pictures of the ships and of the arrow above a chosen one; how high that is just now */
} dp_zoom_state;
extern dp_zoom_state dp_zoom, dp_sea;                   /* never both `on` */
int dp_zoom_set(int on);
int dp_zoom_wheel(POINT game, int delta);
int dp_zoom_key(int key);
int dp_zoom_click(POINT game);
void dp_zoom_point(int *x, int *y);                     /* a pixel of the screen -> of the view */
void dp_zoom_moved(int *view, double x, double y);
int dp_zoom_gliding(void);
int dp_zoom_hide(void);
int dp_zoom_tooltip(int x, int y, int w, int h);
void dp_zoom_tell(double want);
int dp_zoom_anew(void);                                 /* the ground is drawn from its tiles again */
void dp_zoom_gives_up(const char *why);                  /* a line for the player and the log */
int dp_zoom_blind(void);                                /* a host: nothing is drawn */

/* sea.c: the same for the sea map */
void dp_sea_set(int on);
void dp_sea_turn(double want);
int dp_sea_wheel(POINT game, int delta);
int dp_sea_key(void);
int dp_sea_click(POINT game);
int dp_sea_zoom(double *z, int set);
int dp_sea_hide(void);
void dp_sea_point(int *x, int *y);                      /* a pixel of the screen -> of the view, as the sea map's code gets it */
void dp_sea_screen(int mx, int my, int *x, int *y);     /* a point of the map -> of the screen */

#ifdef __cplusplus
}
#endif
#endif
