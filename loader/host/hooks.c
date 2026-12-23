/* hooks.c: mod.hook.entry and the machine part of mod.hook.typed, on top of om_hook.  After recettear-mod-loader (core/hooks.c).
 *
 * An address gets one hook of ours per kind, however many mods want it; the mods stand in its list.  The code in front of each is written here: it goes to
 * the original at once if nobody listens any more, or on a thread that is not the game's (Lua has one thread). */
#include "host.h"
#include <stdlib.h>

typedef struct { int id, m, ref; OmEntryFn fn; void *user; } listener;
typedef struct hook {
    struct hook *next;
    uint32_t va; int typed;
    void *orig, *to;                                    /* what runs next; typed: the FFI's callback */
    volatile int live, busy;
    listener *at; int n;
} hook;
static hook *g_hook;

static uint8_t *code_room(int n)                        /* memory for code, never given back */
{
    static uint8_t *p; static int left;
    if (left < n) { p = VirtualAlloc(NULL, 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE); left = p ? 0x1000 : 0; }
    if (left < n) return NULL;
    p += n; left -= n;
    return p - n;
}
static uint8_t *put(uint8_t *p, const char *bytes, int n) { memcpy(p, bytes, n); return p + n; }
static uint8_t *put32(uint8_t *p, const void *v) { memcpy(p, &v, 4); return p + 4; }
#define B(s) p = put(p, s, sizeof s - 1)
#define A(v) p = put32(p, v)

/* the start of a function: flags and registers are kept, so this also works in the middle of one */
static void on_entry(hook *h, uint32_t *r)
{
    if (GetCurrentThreadId() != om_thread || h->busy) return;
    DWORD err = GetLastError();
    OmEntry e = { r[6], r[5], r[7], (uint32_t)(uintptr_t)(r + 9), r[9], h->va };
    lua_State *L = NULL; int ctx = 0;
    h->busy = 1;
    for (int i = 0; i < h->n; i++) {
        listener l = h->at[i];                          /* a copy: the list may grow meanwhile */
        if (l.id < 0) continue;
        if (l.fn) { l.fn(&e, l.user); continue; }
        if (!L) {
            static const char *const name[] = { "ecx", "edx", "eax", "esp", "ret", "va" };
            L = host_L();
            lua_createtable(L, 0, 6); ctx = lua_gettop(L);
            for (int k = 0; k < 6; k++) { lua_pushnumber(L, ((uint32_t *)&e)[k]); lua_setfield(L, ctx, name[k]); }
        }
        lua_rawgeti(L, LUA_REGISTRYINDEX, l.ref);
        lua_pushvalue(L, ctx);
        host_call(L, l.m, 1, 0, "a hook (mod.hook.entry)");
    }
    if (L) lua_settop(L, ctx - 1);
    h->busy = 0;
    SetLastError(err);
}
static uint8_t *entry_code(hook *h)
{
    uint8_t *t = code_room(48), *p = t;
    if (!t) return NULL;
    B("\x9c\x83\x3d"); A((void *)&h->live); B("\x00\x74\x10");         /* pushfd; cmp [live], 0; je end */
    B("\x60\x54\x68"); A(h); B("\xe8"); A((void *)((uintptr_t)on_entry - (uintptr_t)p - 4)); B("\x83\xc4\x08\x61");        /* pushad; push esp; push h; call; add esp, 8; popad */
    B("\x9d\xff\x25"); A(&h->orig);                                     /* end: popfd; jmp [orig] */
    return t;
}
static uint8_t *typed_code(hook *h)                     /* eax and the flags mean nothing at a call */
{
    uint8_t *t = code_room(48), *p = t;
    if (!t) return NULL;
    B("\x83\x3d"); A((void *)&h->live); B("\x00\x74\x14");              /* cmp [live], 0; je end */
    B("\x64\xa1\x24\x00\x00\x00\x3b\x05"); A(&om_thread); B("\x75\x06");        /* mov eax, fs:[24h]; cmp eax, [om_thread]; jne end */
    B("\xff\x25"); A(&h->to);                                           /* jmp [to] */
    B("\xff\x25"); A(&h->orig);                                         /* end: jmp [orig] */
    return t;
}

/* A wrong address would be written over all the same, and the crash comes later and somewhere else.  Known functions are known (kb/); of the others the
 * compiler's habits are: 16-byte steps, or right behind the end of another. */
static int is_function(uint32_t va)
{
    uint32_t lo, hi, off; const uint8_t *p = (void *)(uintptr_t)va;
    mem_code(&lo, &hi);
    if (va < lo || va >= hi) return mem_readable(p, 5);                 /* another module's: MinHook asks whether it is code */
    if (sym_at(va, &off) && !off) return 1;
    return va - lo > 3 && (!(va & 15) || p[-1] == 0xc3 || p[-1] == 0xcc || p[-1] == 0x90 || p[-3] == 0xc2);
}
static void no_hook(int m, uint32_t va, const char *why)
{
    char b[160];
    wsprintfA(b, "no hook at 0x%x: %s", va, why);
    host_say(m, b);
}
static hook *get(int m, uint32_t va, int typed, void *to, int anywhere)
{
    hook *h;
    for (h = g_hook; h; h = h->next) if (h->va == va && h->typed == typed) return h;
    if (!anywhere && !is_function(va)) { no_hook(m, va, "this is not the start of a function"); return NULL; }
    if (!(h = calloc(1, sizeof *h))) return NULL;
    h->va = va; h->typed = typed; h->to = to;
    uint8_t *code = typed ? typed_code(h) : entry_code(h);
    if (!code || !om_hook(va, code, &h->orig)) { no_hook(m, va, "the code there cannot be changed"); free(h); return NULL; }
    h->next = g_hook;
    return g_hook = h;
}

int hook_entry(int m, uint32_t va, int ref, OmEntryFn fn, void *user, int anywhere)
{
    hook *h = get(m, va, 0, NULL, anywhere);
    if (!h) return 0;
    if (!h->busy) {                                     /* dead ones go when nobody walks the list */
        int k = 0;
        for (int i = 0; i < h->n; i++) if (h->at[i].id >= 0) h->at[k++] = h->at[i];
        h->n = k;
    }
    h->at = realloc(h->at, (h->n + 1) * sizeof *h->at);
    int id = host_id();
    h->at[h->n++] = (listener){ id, m, ref, fn, user };
    h->live++;
    return id;
}
int hook_function(int m, uint32_t va, void *fn, void **orig)
{
    if (!fn || !orig || !is_function(va)) { no_hook(m, va, "this is not the start of a function"); return 0; }
    return om_hook(va, fn, orig);
}
static void drop(hook *h, listener *l)
{
    if (!l->fn) luaL_unref(host_L(), LUA_REGISTRYINDEX, l->ref);
    l->id = -1; h->live--;
}
void hook_remove(int id)
{
    if (id <= 0 || site_remove(id)) return;
    for (hook *h = g_hook; h; h = h->next) for (int i = 0; i < h->n; i++) if (h->at[i].id == id) { drop(h, &h->at[i]); return; }
}
void hook_mod_off(int m)
{
    for (hook *h = g_hook; h; h = h->next) for (int i = 0; i < h->n; i++) if (h->at[i].id >= 0 && h->at[i].m == m) drop(h, &h->at[i]);
}

static int l_entry(lua_State *L)                        /* mod, address, function, anywhere */
{
    int m = luaL_checkint(L, 1); uint32_t va = mem_addr(L, 2); int any = lua_toboolean(L, 4);
    luaL_checktype(L, 3, LUA_TFUNCTION); lua_settop(L, 3);
    int ref = luaL_ref(L, LUA_REGISTRYINDEX), id = hook_entry(m, va, ref, NULL, NULL, any);
    if (id) lua_pushinteger(L, id); else { luaL_unref(L, LUA_REGISTRYINDEX, ref); lua_pushnil(L); }
    return 1;
}
static int l_typed(lua_State *L)                        /* mod, address, the callback's address -> the address of the original, a handle for live() */
{
    hook *h = get(luaL_checkint(L, 1), mem_addr(L, 2), 1, (void *)(uintptr_t)mem_addr(L, 3), 0);
    if (!h) { lua_pushnil(L); return 1; }
    lua_pushnumber(L, (uint32_t)(uintptr_t)h->orig); lua_pushlightuserdata(L, h);
    return 2;
}
static int l_live(lua_State *L) { ((hook *)lua_touserdata(L, 1))->live = luaL_checkint(L, 2); return 0; }
static int l_remove(lua_State *L) { hook_remove(luaL_checkint(L, 1)); return 0; }
void hook_lua(lua_State *L)
{
    static const luaL_Reg fn[] = { { "entry", l_entry }, { "typed", l_typed }, { "live", l_live }, { "remove", l_remove }, { NULL, NULL } };
    luaL_register(L, NULL, fn);
}
