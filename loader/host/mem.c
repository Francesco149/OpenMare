/* mem.c: reading and writing the game's memory without ever crashing on a bad address.
 *
 * Addresses inside the program are answered from its section table.  Everything else goes through Read/WriteProcessMemory, which check and copy in one
 * step, so that another thread freeing the block in between does no harm.  The Lua side follows sotes-mod-loader (core/mem.c). */
#include "host.h"

static uint32_t g_base, g_end; static IMAGE_SECTION_HEADER *g_sec; static int g_nsec, g_addr = LUA_NOREF;

void mem_init(void)
{
    uint8_t *b = (uint8_t *)GetModuleHandleW(NULL);
    IMAGE_NT_HEADERS32 *h = (void *)(b + ((IMAGE_DOS_HEADER *)b)->e_lfanew);
    g_base = (uint32_t)(uintptr_t)b; g_end = g_base + h->OptionalHeader.SizeOfImage;
    g_sec = IMAGE_FIRST_SECTION(h); g_nsec = h->FileHeader.NumberOfSections;
}
int mem_code(uint32_t *lo, uint32_t *hi)
{
    *lo = g_base + g_sec[0].VirtualAddress; *hi = *lo + g_sec[0].Misc.VirtualSize;
    return 1;
}
static int in_program(uint32_t a, size_t n, DWORD need)
{
    for (int i = 0; i < g_nsec; i++) {
        uint32_t lo = g_base + g_sec[i].VirtualAddress, size = g_sec[i].Misc.VirtualSize;
        if (a >= lo && a - lo < size && n <= size - (a - lo)) return (g_sec[i].Characteristics & need) != 0;
    }
    return 0;
}
static int asked(const void *p, size_t n, DWORD ok)
{
    MEMORY_BASIC_INFORMATION q; const uint8_t *a = p, *e = a + n;
    if (e < a) return 0;
    while (a < e) {
        if (!VirtualQuery(a, &q, sizeof q) || q.State != MEM_COMMIT || (q.Protect & PAGE_GUARD) || !(q.Protect & ok)) return 0;
        a = (uint8_t *)q.BaseAddress + q.RegionSize;
    }
    return 1;
}
#define R (PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY)
#define W (PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY)
int mem_readable(const void *p, size_t n) { return in_program((uint32_t)(uintptr_t)p, n, IMAGE_SCN_MEM_READ) || asked(p, n, R); }
int mem_writable(const void *p, size_t n) { return in_program((uint32_t)(uintptr_t)p, n, IMAGE_SCN_MEM_WRITE) || asked(p, n, W); }
int mem_read(const void *p, void *out, size_t n)
{
    SIZE_T got;
    if (in_program((uint32_t)(uintptr_t)p, n, IMAGE_SCN_MEM_READ)) { memcpy(out, p, n); return 1; }
    return ReadProcessMemory(GetCurrentProcess(), p, out, n, &got) && got == n;
}
int mem_write(void *p, const void *from, size_t n)
{
    SIZE_T put;
    if (in_program((uint32_t)(uintptr_t)p, n, IMAGE_SCN_MEM_WRITE)) { memcpy(p, from, n); return 1; }
    return asked(p, n, W) && WriteProcessMemory(GetCurrentProcess(), p, from, n, &put) && put == n;     /* asked: this function also writes into code */
}
int mem_patch(void *p, const void *from, size_t n)
{
    DWORD old;
    if (!n || !mem_readable(p, n) || !VirtualProtect(p, n, PAGE_EXECUTE_READWRITE, &old)) return 0;
    memcpy(p, from, n);
    VirtualProtect(p, n, old, &old);
    FlushInstructionCache(GetCurrentProcess(), p, n);
    return 1;
}

static int hex(char c) { return c >= '0' && c <= '9' ? c - '0' : (c | 32) >= 'a' && (c | 32) <= 'f' ? (c | 32) - 'a' + 10 : -1; }
uint32_t mem_scan(const char *s)
{
    int16_t want[256]; int n = 0;
    while (*s) {
        if (*s == ' ') { s++; continue; }
        if (n == 256) return 0;
        if (*s == '?') { want[n++] = -1; s += 1 + (s[1] == '?'); continue; }
        if (hex(s[0]) < 0 || hex(s[1]) < 0) return 0;
        want[n++] = hex(s[0]) * 16 + hex(s[1]); s += 2;
    }
    for (int i = 0; n && i < g_nsec; i++) {
        const uint8_t *p = (void *)(uintptr_t)(g_base + g_sec[i].VirtualAddress), *e = p + g_sec[i].Misc.VirtualSize - n;
        if (!(g_sec[i].Characteristics & IMAGE_SCN_MEM_READ) || g_sec[i].Misc.VirtualSize < (DWORD)n) continue;
        for (; p <= e; p++) {
            int k = 0;
            while (k < n && (want[k] < 0 || p[k] == want[k])) k++;
            if (k == n) return (uint32_t)(uintptr_t)p;
        }
    }
    return 0;
}

/* ---- Lua ---- */
uint32_t mem_addr(lua_State *L, int i)
{
    int t = lua_type(L, i); uint32_t a;
    if (t == LUA_TNUMBER) return (uint32_t)(int64_t)lua_tonumber(L, i);
    if (t == LUA_TSTRING) {
        a = sym_find(lua_tostring(L, i), -1, NULL);
        if (!a) luaL_error(L, "no such name in the game: %s", lua_tostring(L, i));
        return a;
    }
    if (t <= LUA_TNIL) return 0;
    lua_pushvalue(L, i);                                /* a pointer of the FFI: only Lua can turn it into a number */
    lua_rawgeti(L, LUA_REGISTRYINDEX, g_addr);
    lua_insert(L, -2);
    lua_call(L, 1, 1);
    a = (uint32_t)(int64_t)lua_tonumber(L, -1);
    lua_pop(L, 1);
    return a;
}
static void *arg(lua_State *L) { return (void *)(uintptr_t)mem_addr(L, 1); }

enum { U8, U16, U32, I8, I16, I32, F32, F64 };
static const uint8_t g_size[] = { 1, 2, 4, 1, 2, 4, 4, 8 };
typedef union { uint8_t u8; uint16_t u16; uint32_t u32; int8_t i8; int16_t i16; int32_t i32; float f32; double f64; } value;

static int l_read(lua_State *L)
{
    int t = lua_tointeger(L, lua_upvalueindex(1)); value v;
    if (!mem_read(arg(L), &v, g_size[t])) { lua_pushnil(L); return 1; }
    lua_pushnumber(L, t == U8 ? v.u8 : t == U16 ? v.u16 : t == U32 ? v.u32 : t == I8 ? v.i8 : t == I16 ? v.i16 : t == I32 ? v.i32 : t == F32 ? v.f32 : v.f64);
    return 1;
}
static int l_write(lua_State *L)
{
    int t = lua_tointeger(L, lua_upvalueindex(1)); value v; double d = luaL_checknumber(L, 2);
    if (t == F32) v.f32 = d; else if (t == F64) v.f64 = d; else v.u32 = (uint32_t)(int64_t)d;
    lua_pushboolean(L, mem_write(arg(L), &v, g_size[t]));
    return 1;
}
static int l_read_bytes(lua_State *L)
{
    int n = luaL_checkint(L, 2); void *a = arg(L);
    if (n < 0 || n > 1 << 24) { lua_pushnil(L); return 1; }
    void *b = lua_newuserdata(L, n + 1);
    if (mem_read(a, b, n)) lua_pushlstring(L, b, n); else lua_pushnil(L);
    return 1;
}
static int l_read_cstr(lua_State *L)
{
    const char *a = arg(L); int max = luaL_optint(L, 2, 260); luaL_Buffer b; char c; int i;
    luaL_buffinit(L, &b);
    for (i = 0; i < max && mem_read(a + i, &c, 1) && c; i++) luaL_addchar(&b, c);
    int bad = !i && max > 0 && !mem_read(a, &c, 1);
    luaL_pushresult(&b);
    if (bad) lua_pushnil(L);
    return 1;
}
static int l_write_bytes(lua_State *L) { size_t n; const char *s = luaL_checklstring(L, 2, &n); lua_pushboolean(L, mem_write(arg(L), s, n)); return 1; }
static int l_patch(lua_State *L) { size_t n; const char *s = luaL_checklstring(L, 2, &n); lua_pushboolean(L, mem_patch(arg(L), s, n)); return 1; }
static int l_readable(lua_State *L) { lua_pushboolean(L, mem_readable(arg(L), luaL_optint(L, 2, 1))); return 1; }
static int l_writable(lua_State *L) { lua_pushboolean(L, mem_writable(arg(L), luaL_optint(L, 2, 1))); return 1; }
static int number(lua_State *L, uint32_t v) { if (v) lua_pushnumber(L, v); else lua_pushnil(L); return 1; }
static int l_scan(lua_State *L) { return number(L, mem_scan(luaL_checkstring(L, 1))); }
static int l_module(lua_State *L) { return number(L, (uint32_t)(uintptr_t)GetModuleHandleA(luaL_optstring(L, 1, NULL))); }
static int l_base(lua_State *L) { return number(L, g_base); }
static int l_set_addr(lua_State *L) { lua_settop(L, 1); g_addr = luaL_ref(L, LUA_REGISTRYINDEX); return 0; }

void mem_lua(lua_State *L)
{
    static const struct { const char *name; int t; } types[] = { { "u8", U8 }, { "u16", U16 }, { "u32", U32 }, { "ptr", U32 }, { "i8", I8 }, { "i16", I16 }, { "i32", I32 }, { "f32", F32 }, { "f64", F64 } };
    static const luaL_Reg fn[] = {
        { "read_bytes", l_read_bytes }, { "read_cstr", l_read_cstr }, { "write_bytes", l_write_bytes }, { "patch", l_patch }, { "readable", l_readable },
        { "writable", l_writable }, { "scan", l_scan }, { "module", l_module }, { "base", l_base }, { "set_addr", l_set_addr }, { NULL, NULL } };
    lua_newtable(L);
    for (size_t i = 0; i < sizeof types / sizeof *types; i++) {
        lua_pushfstring(L, "read_%s", types[i].name); lua_pushinteger(L, types[i].t); lua_pushcclosure(L, l_read, 1); lua_rawset(L, -3);
        lua_pushfstring(L, "write_%s", types[i].name); lua_pushinteger(L, types[i].t); lua_pushcclosure(L, l_write, 1); lua_rawset(L, -3);
    }
    luaL_register(L, NULL, fn);
}
