/* native.c: mods that are DLLs: the services of openmare_mod.h. */
#include "host.h"
#include <stdio.h>

static void a_log(OmMod *o, const char *text) { if (text) host_say(o - host_mods, text); }
static const char *a_dir(OmMod *o) { return o->dir; }
static const char *a_data_dir(OmMod *o)
{
    char p[MAX_PATH];
    strcpy(p, o->data);
    for (char *c = strchr(p, '\\'); c; c = strchr(c + 1, '\\')) { *c = 0; CreateDirectoryA(p, NULL); *c = '\\'; }
    return o->data;
}
static void a_main(OmMod *o, OmFn fn, void *user) { if (fn) host_main(o - host_mods, LUA_NOREF, fn, user); }
static void a_on_frame(OmMod *o, OmFn fn, void *user) { if (fn) host_on_frame(o - host_mods, LUA_NOREF, fn, user); }
static uint32_t a_frame(void) { return om_frame; }
static int a_hook_entry(OmMod *o, uint32_t va, OmEntryFn fn, void *user) { return fn ? hook_entry(o - host_mods, va, LUA_NOREF, fn, user, 0) : 0; }
static int a_hook(OmMod *o, uint32_t va, void *fn, void **orig) { return hook_function(o - host_mods, va, fn, orig); }
static int a_callsite(OmMod *o, uint32_t at, OmSiteFn before, OmSiteFn after, void *user) { return site_add(o - host_mods, at, 0, LUA_NOREF, LUA_NOREF, before, after, user, -1); }
static uint32_t a_sym_fn(const char *name) { return sym_find(name, 0, NULL); }
static uint32_t a_sym_var(const char *name) { return sym_find(name, 1, NULL); }

/* mod.config.get / set of the mod's own table, so that the types and limits of mod.toml hold here too */
static const char *config(OmMod *o, const char *fn, const char *key, const char *value)
{
    static char out[8][256]; static unsigned k; char *r = NULL;
    lua_State *L = host_L(); int top = lua_gettop(L);
    lua_rawgeti(L, LUA_REGISTRYINDEX, o->ref);
    lua_getfield(L, -1, "config"); lua_getfield(L, -1, fn);
    lua_pushstring(L, key); lua_pushstring(L, value);
    if (host_call(L, o - host_mods, 2, 1, "config") && !lua_isnil(L, -1)) {
        r = out[k++ & 7];
        snprintf(r, 256, "%s", lua_isboolean(L, -1) ? lua_toboolean(L, -1) ? "on" : "off" : lua_tostring(L, -1));
    }
    lua_settop(L, top);
    return r;
}
static const char *a_config_get(OmMod *o, const char *key) { return config(o, "get", key, NULL); }
static void a_config_set(OmMod *o, const char *key, const char *value) { config(o, "set", key, value); }

int native_start(int m, const char *dll)
{
    static OmApi api; char b[200];
    if (!api.abi) api = (OmApi){
        OM_ABI, sizeof api, OM_VERSION, OM_API_VERSION, !strcmp(om_edition_name, "Steam") ? "steam" : "gog",
        a_log, a_dir, a_data_dir, mem_readable, mem_writable, mem_read, mem_write, mem_patch, mem_scan, a_main, a_on_frame, a_frame,
        a_hook_entry, a_hook, a_callsite, hook_remove, site_calls_to, a_config_get, a_config_set, a_sym_fn, a_sym_var, sym_at };
    HMODULE h = LoadLibraryExA(dll, NULL, LOAD_WITH_ALTERED_SEARCH_PATH);
    if (!h) { snprintf(b, sizeof b, "the DLL cannot be loaded (Windows error %lu)%s", GetLastError(), GetLastError() == 193 ? ": it must be a 32-bit one" : ""); host_say(m, b); return 0; }
    OmModInit init = (OmModInit)(void *)GetProcAddress(h, "OpenMareModInit");
    if (!init) { host_say(m, "the DLL does not export OpenMareModInit"); return 0; }
    int r = init(&api, &host_mods[m]);
    if (r) { snprintf(b, sizeof b, "OpenMareModInit answered %d: not started", r); host_say(m, b); }
    return !r;
}
