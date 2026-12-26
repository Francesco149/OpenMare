/* host.h: what the files of the mod host share.  What a mod sees: openmare_mod.h, loader/docs/mods.md. */
#ifndef HOST_H
#define HOST_H
#include "om.h"
#include "openmare_mod.h"
#include "lua.h"
#include "lauxlib.h"

struct OmMod {
    char id[48], dir[MAX_PATH], data[MAX_PATH];         /* folders in the ANSI code page, as Lua's io and the game use them, with a \ at the end */
    int ref;                                            /* its `mod` table */
    int off, errors, lines;                             /* errors of the last minute, lines written to the log */
    DWORD first;
    LONGLONG time;                                      /* spent in its on_frame functions */
};
extern OmMod host_mods[]; extern int host_nmods;        /* number 0 is the developers' console */
#define HOST_MODS 128
#define OM_API_VERSION "1.4"

/* Shared with api.lua, for the watchdog: which mod is running (number + 1), a count of entries, and how deep the game itself runs inside one */
typedef struct { volatile int in, serial, game; } host_watch;
extern host_watch host_w;

lua_State *host_L(void);                                /* the Lua thread to run on now; the game's thread only */
int  host_call(lua_State *L, int m, int args, int results, const char *what);  /* lua_pcall for mod m; an error is logged and counted, 0 = there was one */
void host_error(int m, const char *what, const char *msg);
void host_say(int m, const char *text);                 /* into the log, with the mod's name */
const char *host_ansi(const wchar_t *path, char *out);  /* MAX_PATH */
void host_main(int m, int ref, OmFn fn, void *user);    /* once, at the next frame; with fn: from any thread */
void host_on_frame(int m, int ref, OmFn fn, void *user);
int  host_id(void);                                     /* a new handle for a hook */

/* mem.c */
void mem_init(void);
int  mem_readable(const void *p, size_t n), mem_writable(const void *p, size_t n), mem_read(const void *p, void *out, size_t n);
int  mem_write(void *p, const void *from, size_t n), mem_patch(void *p, const void *from, size_t n);
uint32_t mem_scan(const char *pattern);
int  mem_code(uint32_t *lo, uint32_t *hi);              /* the code of the program */
uint32_t mem_addr(lua_State *L, int i);                 /* an argument that is an address: a number, a pointer, a name of kb/ */
void mem_lua(lua_State *L);                             /* pushes the table */

/* hooks.c, callsite.c: each lua function gets the mod's number first */
int  hook_entry(int m, uint32_t va, int ref, OmEntryFn fn, void *user, int anywhere);
int  hook_function(int m, uint32_t va, void *fn, void **orig);
void hook_remove(int id), hook_mod_off(int m);
int  site_add(int m, uint32_t site, int prio, int pre, int post, OmSiteFn cpre, OmSiteFn cpost, void *user, int pop);
int  site_remove(int id), site_calls_to(uint32_t target, uint32_t *out, int max);
void site_mod_off(int m);
void hook_lua(lua_State *L), site_lua(lua_State *L);    /* add their functions to the table on the top */

/* sym.c */
uint32_t sym_find(const char *name, int data, const char **type);       /* data: 0 a function, 1 a variable, -1 either */
const char *sym_at(uint32_t va, uint32_t *offset);      /* the name before it */
void sym_lua(lua_State *L);

void fs_lua(lua_State *L);                              /* fs.c */
void page_lua(lua_State *L);                            /* pages.c */
void window_lua(lua_State *L);                          /* window.c: pushes its table */
int  native_start(int m, const char *dll);              /* native.c: 1 = started */
void dev_start(void);                                   /* dev.c */

extern const char host_api_lua[], host_game_lua[], host_window_lua[], host_targets_lua[], host_rows_lua[], host_places_lua[], host_types[];         /* embed.S */
extern const uint8_t host_sym[];
#endif
