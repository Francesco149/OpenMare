/* sym.c: the names of kb/ in the running game.  The table is made by loader/tools/gen_sym.py. */
#include "host.h"

typedef struct { uint32_t va, name, type; } rec;        /* sorted by name; bit 31 of `name`: a variable */
#define N        (*(const uint32_t *)host_sym)
#define RECS     ((const rec *)(host_sym + 4))
#define BY_VA    ((const uint16_t *)(RECS + N))
#define STRINGS  ((const char *)(BY_VA + N))
#define NAME(r)  (STRINGS + ((r)->name & 0x7fffffff))

static const rec *find(const char *name)
{
    int lo = 0, hi = N - 1;
    while (lo <= hi) {
        int m = (lo + hi) / 2, c = strcmp(name, NAME(&RECS[m]));
        if (!c) return &RECS[m];
        if (c < 0) hi = m - 1; else lo = m + 1;
    }
    return NULL;
}
uint32_t sym_find(const char *name, int data, const char **type)
{
    const rec *r = find(name);
    if (!r || (data >= 0 && data != (int)(r->name >> 31))) return 0;
    if (type) *type = STRINGS + r->type;
    return r->va;
}
const char *sym_at(uint32_t va, uint32_t *offset)
{
    int lo = 0, hi = N;
    while (lo < hi) { int m = (lo + hi) / 2; if (RECS[BY_VA[m]].va <= va) lo = m + 1; else hi = m; }
    if (!lo || va - RECS[BY_VA[lo - 1]].va > 0x10000) return NULL;
    const rec *r = &RECS[BY_VA[lo - 1]];
    if (offset) *offset = va - r->va;
    return NAME(r);
}

static int l_sym(lua_State *L)                          /* name -> address, "func" / "data", type ("" = unknown, "this:X" = a method of X) */
{
    const rec *r = find(luaL_checkstring(L, 1));
    if (!r) { lua_pushnil(L); return 1; }
    lua_pushnumber(L, r->va); lua_pushstring(L, r->name >> 31 ? "data" : "func"); lua_pushstring(L, STRINGS + r->type);
    return 3;
}
static int l_sym_at(lua_State *L)
{
    uint32_t off; const char *n = sym_at(mem_addr(L, 1), &off);
    if (!n) { lua_pushnil(L); return 1; }
    lua_pushstring(L, n); lua_pushnumber(L, off);
    return 2;
}
static int l_sym_name(lua_State *L)                     /* the name with a number, from 1 */
{
    uint32_t i = luaL_checkint(L, 1) - 1;
    if (i < N) lua_pushstring(L, NAME(&RECS[i])); else lua_pushnil(L);
    return 1;
}
void sym_lua(lua_State *L)
{
    static const luaL_Reg fn[] = { { "sym", l_sym }, { "sym_at", l_sym_at }, { "sym_name", l_sym_name }, { NULL, NULL } };
    luaL_register(L, NULL, fn);
}
