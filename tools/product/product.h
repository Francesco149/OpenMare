/* product.h — openmare-standalone.exe: Patrician 3 played by the port alone (docs/standalone.md).
 *
 * The user's own Patrician3.exe and game DLLs give DATA only: map.c copies the sections that hold no code to retail's addresses, fills the
 * code sections with INT3 and puts a jump to the port at each function's entry.  Nothing in this directory can copy a code section. */
#pragma once
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { uint32_t va; void (*fn)(void); const char *name; } row_t;       /* a port function and retail's address of it */
extern const row_t g_rows[];
extern const int g_nrows;
const row_t *row_below(uint32_t va);                    /* the last row at or below va, NULL = none */
int row_first(uint32_t va);                             /* index of the first row at or above va */

typedef struct { uint32_t lo, size; int code, writable; char name[9]; uint32_t file_off, raw; } sec_t;
typedef struct {
    const char *file;                                   /* its name in the game's folder */
    uint32_t base;
    const char *sha256;                                 /* the editions we know: GOG */
    uint32_t size, entry;
    sec_t sec[16]; int nsec;
    int mapped, attached, refs, pinned;
    int jumps, traps, direct;
} mod_t;
extern mod_t g_mods[];
extern const int g_nmods;
extern char g_game[MAX_PATH];

/* map.c */
void map_check_files(void);                             /* all there, and the edition the port was made from? else says so and ends */
void map_all(void);                                     /* the exe and everything it imports */
void map_attach_all(void);                              /* the DLLs' DllMain, dependencies first */
mod_t *mod_by_addr(uint32_t a);
int in_code(uint32_t va);                               /* inside a code section of a mapped module */

/* debugwin.c */
void debugwin_init(void);                               /* --debug-window */
void *debugwin_import(const char *name);                /* what the wrapper gets for this import, NULL (always, without the switch) = as usual */

/* audit.c */
void audit_module(const mod_t *m);                      /* appends to standalone_audit.txt; ends the run when a check fails */
void audit_process(const char *when);
void audit_dep(int faults);                             /* data pages: did executing one fault? */

/* product.c */
extern uint32_t g_text_lo, g_text_hi;                   /* this program's own code */
extern int g_system_ddraw;                              /* --system-ddraw: not the ddraw.dll beside the game */
extern char *g_cmdline;                                 /* what the game sees */
extern int g_quiet;                                     /* --no-box: messages go to the log only (tests) */
extern char g_logdir[MAX_PATH];
void say(const char *fmt, ...);                         /* a line in openmare.log */
void stop(const char *fmt, ...) __attribute__((noreturn));      /* a message for the player, then the end */
