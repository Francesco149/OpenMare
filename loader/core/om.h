/* om.h: what the parts of the loader share.  The design: loader/README.md. */
#ifndef OM_H
#define OM_H
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>

#define OM_VERSION "0.2.0"

#ifdef __cplusplus
extern "C" {
#endif

/* ---- log.c: openmare\openmare.log, written line by line so that it survives a crash ---- */
void om_log(const char *fmt, ...) __attribute__((format(gnu_printf, 1, 2)));
const wchar_t *om_path(const wchar_t *name);            /* `name` in the loader's folder; the answer is good for 8 more calls */
extern wchar_t om_game_dir[MAX_PATH], om_dir[MAX_PATH]; /* both with a \ at the end */
void om_log_open(HMODULE self);                         /* finds the folders, starts the file */
void om_crash_init(void);                               /* crash.c: a report in the log for every crash */

/* ---- settings.c: openmare\settings.ini; comments and unknown lines survive a rewrite.  The game's thread only ---- */
void om_settings_load(void);
const char *om_get(const char *section, const char *key, const char *def);
int  om_get_int(const char *section, const char *key, int def);         /* also on / off, yes / no, true / false */
void om_set(const char *section, const char *key, const char *value);   /* written to the disk a moment later (om_settings_tick) */
void om_settings_tick(int now);

/* ---- edition.c: which build of the game this is.  Every address in the loader is one of GOG's English Patrician3.exe (kb/) ---- */
enum { OM_NOT_THE_GAME, OM_UNKNOWN, OM_KNOWN };
int  om_is_the_game(void);                              /* by the header alone: also true while the code is still encrypted */
int  om_edition(void);                                  /* reads the code; makes Steam's equal to GOG's */
extern const char *om_edition_name;

/* ---- winmm.c ---- */
void om_manifest_tidy(void);                            /* on Windows: the manifest for Proton goes */

/* ---- others.c: other mods in the game's folder ---- */
enum { OM_ALONE, OM_NO_DISPLAY, OM_STAY_OFF };
int  om_others(int known);                              /* tells the player, once, why the loader stays off; `known` = the build is */

/* ---- imports.c: the import tables of loaded modules ---- */
void **om_import(HMODULE m, const char *dll, const char *name);         /* the slot of an import, or NULL */
void *om_import_set(HMODULE m, const char *dll, const char *name, void *fn);    /* returns the old value, NULL = no such import */
int  om_imports_undo(HMODULE m, HMODULE by);            /* imports that `by` has redirected to itself go back to the real functions */

/* ---- hook.c: MinHook, and a write into the game's code ---- */
int  om_hook(uint32_t va, void *fn, void **orig);       /* 1 = done.  Several parts may hook one address: the last one runs first */
void om_hooks_begin(void);                              /* many at once: they act from om_hooks_end on.  Without this each one costs 45 ms on a real Windows */
void om_hooks_end(void);
int  om_patch(uint32_t va, const void *old, const void *now, int n);    /* only if `old` is there; 1 = done */

/* ---- mute.c: [dev] mute ---- */
void om_mute_init(void);

/* ---- strings.c: [dev] check_strings ---- */
void om_strings_init(void);

/* ---- frame.c: the place between two frames, on the game's thread ---- */
typedef void (*om_fn)(void);
void om_frame_init(void);
void om_on_frame(om_fn fn);                             /* at the start of every turn of the main loop, menus and dialogs included */
extern unsigned om_frame;                               /* turns so far */
extern DWORD om_thread;                                 /* the game's thread */

/* ---- pace.c: turns of the main loop per second, [display] fps ---- */
void om_pace_init(void);
void om_pace_set_auto(int hz);                          /* the rate for `fps = auto`: that of the monitor the picture is on.  The game's thread, any time */
int  om_pace_probe(int hz);
/* pad.c */
struct _XINPUT_GAMEPAD;
int  om_pad(struct _XINPUT_GAMEPAD *p);                 /* a gamepad's state; -1 = there is none.  The game's thread */
void om_pad_stop(void);                                 /* before the end of the process */
void om_press(int key, int down), om_wheel(int notches), om_nudge(double dx, double dy);
int  om_pointer(double *x, double *y), om_point(double x, double y);            /* display/window.c: the pointer in the game's pixels; puts it there.  0 = the game has no pointer now */

double om_pace_period(void);                            /* .. and as it should be, in ms */
double om_turn_ms(void);                                /* length of this turn; exact, where the game's own number is in whole ms */
extern int om_town_smooth;                              /* the town scrolls by pixels (display/scroll.c): pace.c leaves its steps alone */
int  om_pace_set(const char *fps);                      /* a new value of the setting; 0 = only the next start can use it, because this one has no hooks (it began with 50) */

/* ---- the big parts, each started once after the core, before WinMain ---- */
void om_display_init(void);                             /* display/ */
void om_mirror_host(void);                              /* display/mirror.c, in a host */
void om_zoom_host(int percent);                         /* display/zoom.c, in a host */
void om_host_init(void);                                /* host/ */
void om_ui_init(void);                                  /* ui/: settings in the game's options screen, interface in ui/ui.h */
int  om_notice(const char *text);                       /* ui/notice.c: a line at the upper left of a running game; 0 = none runs */
int  om_notice_shown(void);                             /* the last of these lines is still there */

/* Something to be drawn over the picture (display/present.cpp), on the thread that owns the device: an ID3D11Device, its context and the target, already
 * bound; its size, and where the picture lies in it.  Called for every picture shown; dp_present_wake() asks for another one */
typedef void (*om_overlay_fn)(void *device, void *context, void *target, int w, int h, const RECT *picture);
void om_overlay(om_overlay_fn fn);

/* display/scroll.c: where the town's view stands, in pixels from the corner of the map; set: goes there, as near as it can (`scroll = original`: whole cells).  0 = no town */
int om_town_place(int *x, int *y, int set);             /* while the town is zoomed (display/zoom.c): in pixels of the screen */
int om_sea_place(int *x, int *y, int set);              /* the same for the sea map (display/sea.c) */

/* display/places.c: what can be clicked there, as points of the screen in the game's pixels; the number of them.  what: a building's type (0 .. 105, the number of its tooltip),
 * 1000 + a creature's (1013: a ship), or one of these; id: ship or town; own: 1 the player's, 2 another merchant's; r: so far around it a click still hits it */
enum { PLACE_TOWN = 2000, PLACE_PORT, PLACE_HIDEOUT, PLACE_BATTLE, PLACE_SHIP, PLACE_CONVOY, PLACE_ENEMY, PLACE_WEST };
typedef struct { int x, y, r, what, id, own; } om_place;
int om_town_places(om_place *to, int most, int battle, int people);      /* battle: the ships of a sea battle that is shown; people: those who say something too */
int om_sea_places(om_place *to, int most);

#define AT(t, va) (*(t *)(uintptr_t)(va))               /* a variable of the game */

#ifdef __cplusplus
}
#endif
#endif
