/* callsite.c: mod.hook.callsite: a hook on one call instruction instead of a whole function.  After recettear-mod-loader (core/callsite.c).
 *
 * The call (e8, relative) is pointed at code of ours, which asks the mods, calls the real target or not, and asks them again. */
#include "host.h"
#include "hde/hde32.h"
#include <stdlib.h>

typedef struct { int id, m, prio, pre, post; OmSiteFn cpre, cpost; void *user; } listener;
typedef struct site { struct site *next; uint32_t at, target, pop; listener *l; int n, busy; } site;
static site *g_site;
static const char *const REG[8] = { "edi", "esi", "ebp", "esp", "ebx", "edx", "ecx", "eax" };

static int lua_side(site *s, listener *l, uint32_t *r, int after)
{
    lua_State *L = host_L(); int top = lua_gettop(L), skip = 0;
    lua_createtable(L, 0, 12);
    for (int i = 0; i < 8; i++) { lua_pushnumber(L, r[i]); lua_setfield(L, -2, REG[i]); }
    lua_pushnumber(L, s->at); lua_setfield(L, -2, "site");
    lua_pushnumber(L, s->target); lua_setfield(L, -2, "target");
    lua_pushboolean(L, 0); lua_setfield(L, -2, "skip");
    lua_rawgeti(L, LUA_REGISTRYINDEX, after ? l->post : l->pre);
    lua_pushvalue(L, -2);
    if (host_call(L, l->m, 1, 0, "a hook (mod.hook.callsite)")) {
        for (int i = 0; i < 8; i++) {
            if (i == 3) continue;                       /* the stack is not a script's business */
            lua_getfield(L, top + 1, REG[i]);
            if (lua_isnumber(L, -1)) r[i] = (uint32_t)(int64_t)lua_tonumber(L, -1);
            lua_pop(L, 1);
        }
        lua_getfield(L, top + 1, "skip"); skip = lua_toboolean(L, -1);
    }
    lua_settop(L, top);
    return skip;
}
static int before(site *s, uint32_t *r)
{
    int skip = 0;
    if (GetCurrentThreadId() != om_thread) return 0;
    s->busy++;
    for (int i = 0; i < s->n; i++) {
        listener l = s->l[i];
        if (l.id < 0) continue;
        if (l.cpre && l.cpre((OmRegs *)r, l.user)) skip = 1;
        if (l.pre != LUA_NOREF && lua_side(s, &l, r, 0)) skip = 1;
    }
    s->busy--;
    return skip;
}
static void after(site *s, uint32_t *r)
{
    if (GetCurrentThreadId() != om_thread) return;
    s->busy++;
    for (int i = s->n; i-- > 0; ) {
        listener l = s->l[i];
        if (l.id < 0) continue;
        if (l.cpost) l.cpost((OmRegs *)r, l.user);
        if (l.post != LUA_NOREF) lua_side(s, &l, r, 1);
    }
    s->busy--;
}

static uint8_t *put(uint8_t *p, const char *bytes, int n) { memcpy(p, bytes, n); return p + n; }
static uint8_t *put32(uint8_t *p, uint32_t v) { memcpy(p, &v, 4); return p + 4; }
#define B(s) p = put(p, s, sizeof s - 1)
#define A(v) p = put32(p, (uint32_t)(uintptr_t)(v))
#define CALL(f) B("\xe8"); A((uintptr_t)(f) - (uintptr_t)p - 4)
static uint8_t *site_code(site *s)
{
    static uint8_t *room; static int left;
    if (left < 80) { room = VirtualAlloc(NULL, 0x4000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE); left = room ? 0x4000 : 0; if (!room) return NULL; }
    uint8_t *t = room, *p = t;
    room += 80; left -= 80;
    B("\x8d\x64\x24\x04\x60\x54\x68"); A(s); CALL(before);              /* the return address goes (it is always the same); pushad; push esp; push s */
    B("\x85\xc0\x8d\x64\x24\x08\x61\x75\x07");                          /* test eax, eax; lea esp, [esp+8]; popad; jne skip */
    CALL(s->target); B("\xeb\x06");
    B("\x03\x25"); A(&s->pop);                                          /* skip: add esp, [pop]: what the target would have taken off */
    B("\x60\x54\x68"); A(s); CALL(after); B("\x83\xc4\x08\x61\x68"); A(s->at + 5); B("\xc3");
    return t;
}
static uint32_t pops(uint32_t va)                       /* the N of the target's first `ret N` */
{
    hde32s h;
    for (int i = 0; i < 4000; i++) {
        const uint8_t *p = (void *)(uintptr_t)va;
        if (!mem_readable(p, 16)) return 0;
        if (*p == 0xc3) return 0;
        if (*p == 0xc2) return p[1] | p[2] << 8;
        if (i == 0 && *p == 0xe9) { va += 5 + *(const int32_t *)(p + 1); continue; }
        int n = hde32_disasm(p, &h);
        if (h.flags & F_ERROR) return 0;
        va += n;
    }
    return 0;
}
int site_calls_to(uint32_t target, uint32_t *out, int max)
{
    uint32_t lo, hi; int n = 0;
    mem_code(&lo, &hi);
    for (uint32_t a = lo; a + 5 <= hi; a++) {
        const uint8_t *p = (void *)(uintptr_t)a;
        if (*p != 0xe8) continue;
        uint32_t t = a + 5 + *(const uint32_t *)(p + 1);
        if (t - lo >= hi - lo) for (site *s = g_site; s; s = s->next) if (s->at == a) t = s->target;    /* one of ours by now */
        if (t == target) { if (n < max) out[n] = a; n++; }
    }
    return n;
}

int site_add(int m, uint32_t at, int prio, int pre, int post, OmSiteFn cpre, OmSiteFn cpost, void *user, int pop)
{
    site *s; uint32_t lo, hi; char b[120];
    for (s = g_site; s && s->at != at; s = s->next) {}
    if (!s) {
        const uint8_t *p = (void *)(uintptr_t)at;
        mem_code(&lo, &hi);
        uint32_t target = at >= lo && at + 5 <= hi && *p == 0xe8 ? at + 5 + *(const uint32_t *)(p + 1) : 0;
        if (target < lo || target >= hi) { wsprintfA(b, "no hook at 0x%x: this is not a call instruction", at); host_say(m, b); return 0; }
        if (!(s = calloc(1, sizeof *s))) return 0;
        s->at = at; s->target = target; s->pop = pops(target);
        uint8_t *code = site_code(s); uint32_t rel = (uint32_t)(uintptr_t)code - at - 5;
        if (!code || !om_patch(at + 1, p + 1, &rel, 4)) { free(s); return 0; }
        s->next = g_site; g_site = s;
    }
    if (pop >= 0) s->pop = pop;
    s->l = realloc(s->l, (s->n + 1) * sizeof *s->l);
    int i = s->n++, id = host_id();
    for (; i > 0 && s->l[i - 1].prio > prio && !s->busy; i--) s->l[i] = s->l[i - 1];
    s->l[i] = (listener){ id, m, prio, pre, post, cpre, cpost, user };
    return id;
}
static void drop(listener *l)
{
    luaL_unref(host_L(), LUA_REGISTRYINDEX, l->pre); luaL_unref(host_L(), LUA_REGISTRYINDEX, l->post);
    l->id = -1;
}
int site_remove(int id)
{
    for (site *s = g_site; s; s = s->next) for (int i = 0; i < s->n; i++) if (s->l[i].id == id) { drop(&s->l[i]); return 1; }
    return 0;
}
void site_mod_off(int m)
{
    for (site *s = g_site; s; s = s->next) for (int i = 0; i < s->n; i++) if (s->l[i].id >= 0 && s->l[i].m == m) drop(&s->l[i]);
}

static int field(lua_State *L, const char *name)
{
    lua_getfield(L, 3, name);
    if (lua_isfunction(L, -1)) return luaL_ref(L, LUA_REGISTRYINDEX);
    lua_pop(L, 1);
    return LUA_NOREF;
}
static int l_callsite(lua_State *L)                     /* mod, address, { pre, post, prio, pop } */
{
    int m = luaL_checkint(L, 1); uint32_t at = mem_addr(L, 2);
    luaL_checktype(L, 3, LUA_TTABLE);
    lua_getfield(L, 3, "prio"); lua_getfield(L, 3, "pop");
    int prio = lua_tointeger(L, -2), pop = lua_isnumber(L, -1) ? lua_tointeger(L, -1) : -1;
    int pre = field(L, "pre"), post = field(L, "post"), id = site_add(m, at, prio, pre, post, NULL, NULL, NULL, pop);
    if (id) lua_pushinteger(L, id);
    else { luaL_unref(L, LUA_REGISTRYINDEX, pre); luaL_unref(L, LUA_REGISTRYINDEX, post); lua_pushnil(L); }
    return 1;
}
static int l_calls_to(lua_State *L)
{
    static uint32_t at[4096];
    int n = site_calls_to(mem_addr(L, 1), at, 4096);
    lua_newtable(L);
    for (int i = 0; i < n && i < 4096; i++) { lua_pushnumber(L, at[i]); lua_rawseti(L, -2, i + 1); }
    return 1;
}
void site_lua(lua_State *L)
{
    static const luaL_Reg fn[] = { { "callsite", l_callsite }, { "calls_to", l_calls_to }, { NULL, NULL } };
    luaL_register(L, NULL, fn);
}
