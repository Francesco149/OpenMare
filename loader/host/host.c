/* host.c: the mods: start, frames, errors.
 *
 * All Lua runs on the game's thread, in one state (LuaJIT, interpreter and FFI only).  The state exists only if there is a mod to run or the
 * developers' server is on: a player without mods pays nothing.  What a mod's `mod` table does is in lua/api.lua; the C files give it primitives.
 * Error handling after recettear-mod-loader and sotes-mod-loader (core/executor.c, lua_host.c, bootguard.c). */
#include "host.h"
#include <math.h>
#include <xinput.h>
#include "lualib.h"
#include "luajit.h"
#include "lj_obj.h"
#include "lj_ctype.h"
#include <stdio.h>
#include <stdlib.h>

#define ERRORS 10                                       /* so many within a minute, and a mod is switched off */
#define STUCK 10                                        /* seconds in one piece of Lua without a frame */
#define GOOD_START 300                                  /* turns of the main loop */

OmMod host_mods[HOST_MODS]; int host_nmods;
host_watch host_w;
static lua_State *g_L;
static int g_mods, g_start = LUA_NOREF, g_off = LUA_NOREF;      /* api.lua's start(), its table of mods that are off */
static volatile int g_stuck;

/* ---- the state ---- */

/* The game's functions can be called from a coroutine through the FFI and run into a hook.  The hook has to go on on that coroutine's stack, as the FFI's own
 * callbacks do; both follow the thread that used the FFI last (api.lua sets it back after each resume). */
lua_State *host_L(void)
{
    CTState *c = ctype_ctsG(G(g_L));
    lua_State *L = c && c->L ? c->L : g_L;
    lua_checkstack(L, 40);
    return L;
}

const char *host_ansi(const wchar_t *path, char *out)
{
    BOOL lost = FALSE; wchar_t s[MAX_PATH];
    WideCharToMultiByte(CP_ACP, WC_NO_BEST_FIT_CHARS, path, -1, out, MAX_PATH, NULL, &lost);
    if (lost && GetShortPathNameW(path, s, MAX_PATH)) WideCharToMultiByte(CP_ACP, 0, s, -1, out, MAX_PATH, NULL, NULL);
    return out;
}

int host_id(void) { static int id; return ++id; }

/* ---- errors ---- */
void host_say(int m, const char *text)
{
    OmMod *o = &host_mods[m];
    if (o->lines >= 3000) return;
    while (*text) {
        int n = strcspn(text, "\n");
        if (!strncmp(text, "\tloader:", 8) || !strncmp(text, "\t[C]:", 5)) { text += n + (text[n] == '\n'); continue; }       /* a traceback's lines that are ours */
        om_log("[%s] %.*s", o->id, n > 900 ? 900 : n, text);
        text += n + (text[n] == '\n');
        if (++o->lines == 3000) { om_log("[%s] writes too much: the rest is left out", o->id); return; }
    }
}
static void switch_off(int m, const char *why)
{
    lua_State *L = host_L();
    if (host_mods[m].off) return;
    host_mods[m].off = 1;
    lua_rawgeti(L, LUA_REGISTRYINDEX, g_off);
    lua_pushboolean(L, 1);
    lua_rawseti(L, -2, m);
    lua_pop(L, 1);
    hook_mod_off(m); site_mod_off(m);
    om_log("mod %s is switched off until the next start: %s", host_mods[m].id, why);
}
void host_error(int m, const char *what, const char *msg)
{
    OmMod *o = &host_mods[m]; DWORD now = GetTickCount(); char b[1500];
    if (g_stuck) { g_stuck = 0; lua_sethook(g_L, NULL, 0, 0); if (m) o->errors = ERRORS; }
    if (o->off) return;
    if (!o->errors || (now - o->first > 60000 && o->errors < ERRORS)) { o->errors = 0; o->first = now; }
    if (++o->errors <= 3 || o->errors > ERRORS || !strcmp(what, "its start")) {        /* why a mod did not start is always said */
        snprintf(b, sizeof b, "error in %s: %s", what, msg ? msg : "?");
        host_say(m, b);
    }
    if (m && o->errors >= ERRORS) switch_off(m, "too many errors");
}
static int traceback(lua_State *L)
{
    const char *s = lua_tostring(L, 1);
    luaL_traceback(L, L, s ? s : "(an error that is no text)", 1);
    const char *t = lua_tostring(L, -1), *e = t;         /* the message and the first calls */
    for (int i = 0; i < 8 && e; i++) if ((e = strchr(e, '\n'))) e++;
    if (e) lua_pushlstring(L, t, e - t - 1);
    return 1;
}
int host_call(lua_State *L, int m, int args, int results, const char *what)
{
    int at = lua_gettop(L) - args, in = host_w.in, game = host_w.game;
    lua_pushcfunction(L, traceback);
    lua_insert(L, at);
    host_w.in = m + 1; host_w.serial++; host_w.game = 0;
    int bad = lua_pcall(L, args, results, at);
    host_w.in = in; host_w.serial++; host_w.game = game;
    lua_remove(L, at);
    if (bad) { host_error(m, what, lua_tostring(L, -1)); lua_pop(L, 1); }
    return !bad;
}

/* A loop without an end in a mod would hold the game for ever.  This thread sees that the same piece of Lua runs on and on, and makes the interpreter
 * raise an error in it. */
static void stop_it(lua_State *L, lua_Debug *d)
{
    (void)d;
    static unsigned n;
    if (host_w.in && !host_w.game) lua_sethook(L, stop_it, LUA_MASKCOUNT, 1 + n++ % 97);        /* again and again, never in step: the mod may catch the error in its loop */
    if (host_w.in && !host_w.game) luaL_error(L, "ran for %d seconds without an end", STUCK);
    g_stuck = 0; lua_sethook(L, NULL, 0, 0);
}
static DWORD WINAPI watchdog(void *u)
{
    int serial = 0, n = 0; unsigned frame = 0; (void)u;
    for (;;) {
        Sleep(500);
        if (!host_w.in || host_w.game || serial != host_w.serial || frame != om_frame || IsDebuggerPresent()) n = 0;
        else if (++n == STUCK * 2) { g_stuck = 1; lua_sethook(g_L, stop_it, LUA_MASKCOUNT, 1000); }
        serial = host_w.serial; frame = om_frame;
    }
    return 0;
}

/* ---- frames ---- */
typedef struct { int m, ref; OmFn fn; void *user; } job;
typedef struct { job *at; int n, cap; } jobs;
static jobs g_frame, g_main;
static CRITICAL_SECTION g_cs;
static LONGLONG g_time, g_most; static unsigned g_frames;

static void add(jobs *q, job j)
{
    if (q->n == q->cap) q->at = realloc(q->at, (q->cap = q->cap * 2 + 16) * sizeof *q->at);
    q->at[q->n++] = j;
}
void host_main(int m, int ref, OmFn fn, void *user)
{
    EnterCriticalSection(&g_cs);
    add(&g_main, (job){ m, ref, fn, user });
    LeaveCriticalSection(&g_cs);
}
void host_on_frame(int m, int ref, OmFn fn, void *user) { add(&g_frame, (job){ m, ref, fn, user }); }

static void run(job j, const char *what)
{
    if (host_mods[j.m].off) return;
    if (j.fn) { j.fn(j.user); return; }
    lua_State *L = host_L();
    lua_rawgeti(L, LUA_REGISTRYINDEX, j.ref);
    host_call(L, j.m, 0, 0, what);
}
static LONGLONG ticks(void) { LARGE_INTEGER t; QueryPerformanceCounter(&t); return t.QuadPart; }

/* ---- a start that does not come to its end: openmare\start.state counts them ---- */
static int g_fails, g_counted;
static char g_stage[100];

static void state_write(int fails, const char *stage)
{
    FILE *f = _wfopen(om_path(L"start.state"), L"w");
    if (!f) return;
    fprintf(f, "%d %s\n", fails, stage);
    fclose(f);
}
static void stage(const char *what) { if (g_counted) state_write(g_fails + 1, what); }
static void good_start(void)
{
    if (!g_counted) return;
    g_counted = 0;
    DeleteFileW(om_path(L"start.state"));
}
static int may_start(void)                              /* asks the player after two bad starts */
{
    FILE *f = _wfopen(om_path(L"start.state"), L"r");
    if (f) { if (fscanf(f, "%d %99[^\n]", &g_fails, g_stage) < 1) g_fails = 0; fclose(f); }
    if (g_fails > 0) om_log("the last %d start(s) with mods did not come to their end; the last one stopped at: %s", g_fails, g_stage);
    if (g_fails >= 2) {
        char b[600];
        snprintf(b, sizeof b, "The last %d starts of the game with mods failed.\nThe last one stopped at: %s\n\nStart with the mods again?\n\n"
                 "\"No\" starts the game without them. A single mod is switched off in openmare\\settings.ini: [mods], NAME = off", g_fails, g_stage);
        const char *how = om_get("loader", "safe_start", "ask");
        if (!strcmp(how, "skip") || (strcmp(how, "off") && MessageBoxA(NULL, b, "OpenMare", MB_YESNO | MB_ICONWARNING | MB_SETFOREGROUND | MB_DEFBUTTON2) != IDYES)) {
            om_log("this start is without mods, because of that");
            return 0;
        }
    }
    g_counted = 1;
    return 1;
}

static void WINAPI my_ExitProcess(UINT code)
{
    static void (WINAPI *real)(UINT);
    if (!real) real = (void *)GetProcAddress(GetModuleHandleA("kernel32.dll"), "ExitProcess");
    if (GetCurrentThreadId() == om_thread) {
        om_pad_stop();
        LARGE_INTEGER hz;
        if (code != 3 && code < 0xc0000000) good_start();       /* 3 = abort(), others = the crash's own number */
        om_settings_tick(1);
        QueryPerformanceFrequency(&hz);
        double us = 1e6 / hz.QuadPart;
        if (g_frames) om_log("mods: %u frames, %.1f us each, the longest %.1f", g_frames, g_time * us / g_frames, g_most * us);
        for (int i = 1; i < host_nmods; i++) if (g_frames && host_mods[i].time) om_log("  %s: %.1f us a frame", host_mods[i].id, host_mods[i].time * us / g_frames);
        om_log("the game ends, code %u", code);
    }
    real(code);
}

static void start_mods(int early)
{
    lua_State *L = host_L();
    if (!g_mods) return;
    lua_rawgeti(L, LUA_REGISTRYINDEX, g_start);
    lua_pushboolean(L, early);
    host_call(L, 0, 1, 0, "the start of the mods");
}

static void frame(void)
{
    static int started, good;
    LONGLONG t0 = ticks(), t;
    if (!started) { started = 1; start_mods(0); stage("the first frames"); t0 = ticks(); }
    if (g_counted && ++good == GOOD_START) good_start();
    if (g_main.n) {
        EnterCriticalSection(&g_cs);
        jobs q = g_main;                                /* what a job asks for comes with the next frame */
        memset(&g_main, 0, sizeof g_main);
        LeaveCriticalSection(&g_cs);
        for (int i = 0; i < q.n; i++) {
            run(q.at[i], "mod.main");
            if (!q.at[i].fn) luaL_unref(g_L, LUA_REGISTRYINDEX, q.at[i].ref);
        }
        free(q.at);
    }
    t = ticks();
    for (int i = 0; i < g_frame.n; i++) {
        run(g_frame.at[i], "mod.on_frame");
        LONGLONG now = ticks();
        host_mods[g_frame.at[i].m].time += now - t;
        t = now;
    }
    t = ticks() - t0;
    g_time += t; g_frames++;
    if (t > g_most) g_most = t;
}

/* ---- what api.lua gets ---- */
static int l_log(lua_State *L) { host_say(luaL_checkint(L, 1), luaL_checkstring(L, 2)); return 0; }
static int l_error(lua_State *L) { host_error(luaL_checkint(L, 1), luaL_checkstring(L, 2), lua_tostring(L, 3)); return 0; }
static int l_loader_log(lua_State *L) { om_log("%.900s", luaL_checkstring(L, 1)); return 0; }
static int l_main(lua_State *L)
{
    int m = luaL_checkint(L, 1);
    luaL_checktype(L, 2, LUA_TFUNCTION); lua_settop(L, 2);
    host_main(m, luaL_ref(L, LUA_REGISTRYINDEX), NULL, NULL);
    return 0;
}
static int l_on_frame(lua_State *L)
{
    int m = luaL_checkint(L, 1);
    luaL_checktype(L, 2, LUA_TFUNCTION); lua_settop(L, 2);
    host_on_frame(m, luaL_ref(L, LUA_REGISTRYINDEX), NULL, NULL);
    return 0;
}
static int l_frame(lua_State *L) { lua_pushnumber(L, om_frame); return 1; }
static int l_id(lua_State *L) { lua_pushinteger(L, host_id()); return 1; }
static int l_get(lua_State *L) { lua_pushstring(L, om_get(luaL_checkstring(L, 1), luaL_checkstring(L, 2), luaL_optstring(L, 3, NULL))); return 1; }
static int l_get_on(lua_State *L) { lua_pushboolean(L, om_get_int(luaL_checkstring(L, 1), luaL_checkstring(L, 2), luaL_optint(L, 3, 0))); return 1; }
static int l_set(lua_State *L) { om_set(luaL_checkstring(L, 1), luaL_checkstring(L, 2), luaL_checkstring(L, 3)); return 0; }
static int l_stage(lua_State *L) { stage(luaL_checkstring(L, 1)); return 0; }
static int l_new_mod(lua_State *L)                      /* id, folder -> number, its folder, its data folder */
{
    if (host_nmods == HOST_MODS) return luaL_error(L, "too many mods");
    OmMod *o = &host_mods[host_nmods];
    char base[MAX_PATH];
    host_ansi(om_dir, base);
    const char *id = luaL_checkstring(L, 1), *folder = luaL_checkstring(L, 2);
    if (strlen(base) > 200) return luaL_error(L, "the path of the game's folder is too long");
    snprintf(o->id, sizeof o->id, "%s", id);
    snprintf(o->dir, sizeof o->dir, "%.200smods\\%.40s\\", base, folder);
    snprintf(o->data, sizeof o->data, "%.200sdata\\%.40s\\", base, id);
    lua_pushinteger(L, host_nmods++);
    lua_pushstring(L, o->dir); lua_pushstring(L, o->data);
    return 3;
}
static int l_keep(lua_State *L) { lua_settop(L, 2); host_mods[luaL_checkint(L, 1)].ref = luaL_ref(L, LUA_REGISTRYINDEX); return 0; }  /* number, its `mod` table */
static int l_switch_off(lua_State *L) { switch_off(luaL_checkint(L, 1), luaL_checkstring(L, 2)); return 0; }
static int l_call(lua_State *L)                         /* number, what, function: runs it as that mod; true = no error */
{
    lua_settop(L, 3);
    lua_pushboolean(L, host_call(L, lua_tointeger(L, 1), 0, 0, lua_tostring(L, 2)));
    return 1;
}
static int l_native(lua_State *L) { lua_pushboolean(L, native_start(luaL_checkint(L, 1), luaL_checkstring(L, 2))); return 1; }
static int l_folders(lua_State *L)                      /* the folders in openmare\mods */
{
    WIN32_FIND_DATAW d; char b[MAX_PATH]; int n = 0;
    lua_newtable(L);
    HANDLE h = FindFirstFileW(om_path(L"mods\\*"), &d);
    if (h == INVALID_HANDLE_VALUE) return 1;
    do {
        if (!(d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || d.cFileName[0] == L'.') continue;
        WideCharToMultiByte(CP_ACP, 0, d.cFileName, -1, b, sizeof b, NULL, NULL);
        lua_pushstring(L, b);
        lua_rawseti(L, -2, ++n);
    } while (FindNextFileW(h, &d));
    FindClose(h);
    return 1;
}

static int panic(lua_State *L) { om_log("Lua: %s", lua_tostring(L, -1)); return 0; }

static int l_place(lua_State *L, int (*fn)(int *, int *, int))      /* [x, y] -> x, y; nothing without a town / a sea map */
{
    int x = 0, y = 0, set = lua_gettop(L) >= 2;
    if (set) x = (int)floor(luaL_checknumber(L, 1)), y = (int)floor(luaL_checknumber(L, 2));
    if (!fn(&x, &y, set)) return 0;
    lua_pushinteger(L, x); lua_pushinteger(L, y);
    return 2;
}

static int l_town_place(lua_State *L) { return l_place(L, om_town_place); }
static int l_sea_place(lua_State *L) { return l_place(L, om_sea_place); }
static int l_places(lua_State *L)                       /* "town" | "battle" | "sea", f(x, y, r, what, id, own)[, people] for each thing that can be clicked (core/om.h) -> their number */
{
    static om_place p[300];
    const char *where = luaL_checkstring(L, 1);
    luaL_checktype(L, 2, LUA_TFUNCTION);
    const int n = *where == 's' ? om_sea_places(p, 300) : om_town_places(p, 300, *where == 'b', lua_toboolean(L, 3));
    for (int i = 0; i < n; i++) {
        const om_place q = p[i];                        /* f may ask again */
        lua_pushvalue(L, 2);
        lua_pushinteger(L, q.x); lua_pushinteger(L, q.y); lua_pushinteger(L, q.r); lua_pushinteger(L, q.what); lua_pushinteger(L, q.id); lua_pushinteger(L, q.own);
        lua_call(L, 6, 0);
    }
    lua_pushinteger(L, n);
    return 1;
}
static int l_pad(lua_State *L)                          /* -> number, buttons, the sticks -1 .. 1 (up is +), the triggers 0 .. 1; nothing without a pad */
{
    XINPUT_GAMEPAD p;
    const int n = om_pad(&p);
    if (n < 0) return 0;
    const double s[4] = { p.sThumbLX, p.sThumbLY, p.sThumbRX, p.sThumbRY };
    lua_pushinteger(L, n); lua_pushinteger(L, p.wButtons);
    for (int i = 0; i < 4; i += 2) {                    /* a dead zone round the middle, and from its edge on from 0 */
        const double len = sqrt(s[i] * s[i] + s[i + 1] * s[i + 1]), k = len > 8000 ? min((len - 8000) / 24000, 1) / len : 0;
        lua_pushnumber(L, s[i] * k); lua_pushnumber(L, s[i + 1] * k);
    }
    lua_pushnumber(L, p.bLeftTrigger / 255.0); lua_pushnumber(L, p.bRightTrigger / 255.0);
    return 8;
}
static int l_press(lua_State *L) { om_press(luaL_checkint(L, 1), lua_toboolean(L, 2)); return 0; }
static int l_wheel(lua_State *L) { om_wheel(luaL_checkint(L, 1)); return 0; }
static int l_nudge(lua_State *L) { om_nudge(luaL_checknumber(L, 1), luaL_checknumber(L, 2)); return 0; }
static int l_pointer(lua_State *L)                      /* -> x, y in the game's pixels, with fractions; nothing while it is not ours */
{
    double x, y;
    if (!om_pointer(&x, &y)) return 0;
    lua_pushnumber(L, x); lua_pushnumber(L, y);
    return 2;
}
static int l_point(lua_State *L) { lua_pushboolean(L, om_point(luaL_checknumber(L, 1), luaL_checknumber(L, 2))); return 1; }
static int l_notice(lua_State *L) { lua_pushboolean(L, om_notice(luaL_checkstring(L, 1))); return 1; }
static int l_notice_shown(lua_State *L) { lua_pushboolean(L, om_notice_shown()); return 1; }

static int lua_start(void)
{
    static const luaL_Reg fn[] = {
        { "log", l_log }, { "loader_log", l_loader_log }, { "error", l_error }, { "main", l_main }, { "on_frame", l_on_frame }, { "frame", l_frame }, { "id", l_id },
        { "get", l_get }, { "get_on", l_get_on }, { "set", l_set }, { "stage", l_stage }, { "new_mod", l_new_mod }, { "keep", l_keep }, { "call", l_call },
        { "switch_off", l_switch_off }, { "native", l_native }, { "folders", l_folders }, { "town_place", l_town_place }, { "sea_place", l_sea_place }, { "places", l_places },
        { "notice", l_notice }, { "notice_shown", l_notice_shown }, { "pad", l_pad }, { "press", l_press }, { "wheel", l_wheel }, { "nudge", l_nudge },
        { "pointer", l_pointer }, { "point", l_point }, { NULL, NULL } };
    lua_State *L = g_L = luaL_newstate();
    if (!L) { om_log("mods: no memory for Lua"); return 0; }
    lua_atpanic(L, panic);
    luaL_openlibs(L);
    luaJIT_setmode(L, 0, LUAJIT_MODE_ENGINE | LUAJIT_MODE_OFF);
    lua_newtable(L);
    luaL_register(L, NULL, fn);
    hook_lua(L); site_lua(L); sym_lua(L); fs_lua(L); page_lua(L);
    mem_lua(L); lua_setfield(L, -2, "mem");
    lua_pushstring(L, host_game_lua); lua_setfield(L, -2, "game_lua");
    lua_pushstring(L, host_window_lua); lua_setfield(L, -2, "window_lua");
    lua_pushstring(L, host_targets_lua); lua_setfield(L, -2, "targets_lua");
    lua_pushstring(L, host_rows_lua); lua_setfield(L, -2, "rows_lua");
    lua_pushstring(L, host_places_lua); lua_setfield(L, -2, "places_lua");
    window_lua(L); lua_setfield(L, -2, "window");
    lua_pushstring(L, host_types); lua_setfield(L, -2, "types");
    lua_pushnumber(L, (uint32_t)(uintptr_t)&host_w); lua_setfield(L, -2, "watch");
    lua_pushstring(L, OM_VERSION); lua_setfield(L, -2, "version");
    lua_pushstring(L, OM_API_VERSION); lua_setfield(L, -2, "api");
    lua_pushstring(L, om_edition_name); lua_setfield(L, -2, "edition");
    lua_newtable(L);
    lua_pushvalue(L, -1); g_off = luaL_ref(L, LUA_REGISTRYINDEX);
    lua_setfield(L, -2, "off");
    if (luaL_loadbuffer(L, host_api_lua, strlen(host_api_lua), "=loader") || (lua_insert(L, -2), lua_pcall(L, 1, 1, 0))) {
        om_log("mods: %s", lua_tostring(L, -1));
        return 0;
    }
    g_start = luaL_ref(L, LUA_REGISTRYINDEX);
    return 1;
}

static int any_mod(void)
{
    WIN32_FIND_DATAW d; int n = 0;
    HANDLE h = FindFirstFileW(om_path(L"mods\\*"), &d);
    if (h == INVALID_HANDLE_VALUE) return 0;
    do n += (d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && d.cFileName[0] != L'.'; while (FindNextFileW(h, &d));
    FindClose(h);
    return n;
}

void om_host_init(void)
{
    int dev = om_get_int("dev", "server", 0), mods = any_mod();
    if (mods && !om_get_int("loader", "mods", 1)) { om_log("mods: switched off in the settings"); mods = 0; }
    if (mods && !may_start()) mods = 0;
    g_mods = mods;
    if (!mods && !dev) return;
    InitializeCriticalSection(&g_cs);
    mem_init();
    if (!lua_start()) return;
    if (!om_import_set(GetModuleHandleW(NULL), "KERNEL32.dll", "ExitProcess", (void *)my_ExitProcess)) om_log("no import ExitProcess");
    CloseHandle(CreateThread(NULL, 0, watchdog, NULL, 0, NULL));
    om_on_frame(frame);
    start_mods(1);
    if (dev) dev_start();
}
