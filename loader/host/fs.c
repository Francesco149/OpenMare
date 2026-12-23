/* fs.c: mod.fs: files in the mod's own folder and in its data folder, nowhere else.
 *
 * Not a prison (a mod is a program: the FFI can do all that Windows can), but it keeps honest mods from writing over the game by a wrong path. */
#include "host.h"
#include <stdio.h>
#include <stdlib.h>

/* `p` as a full path in `out`.  A path that begins with one of the two folders stays in it; any other is in the data folder (writing), or where it is found,
 * the data folder first (reading): so a file a mod ships can be replaced by one it writes. */
static int resolve(const OmMod *o, const char *p, int writing, char *out)
{
    const char *root[2] = { o->data, o->dir }; char rest[MAX_PATH], full[MAX_PATH]; int in = -1;
    snprintf(rest, sizeof rest, "%s", p);
    for (char *c = rest; *c; c++) if (*c == '/') *c = '\\';
    for (int i = 0; i < 2 && in < 0; i++) {
        size_t n = strlen(root[i]);
        if (!_strnicmp(rest, root[i], n)) { in = i; memmove(rest, rest + n, strlen(rest + n) + 1); }
        else if (strlen(rest) == n - 1 && !_strnicmp(rest, root[i], n - 1)) { in = i; *rest = 0; }
    }
    if (*rest == '\\' || strchr(rest, ':')) return 0;
    for (int i = in < 0 ? 0 : in; i < 2; i++) {
        if (snprintf(out, MAX_PATH, "%s%s", root[i], rest) >= MAX_PATH || !GetFullPathNameA(out, MAX_PATH, full, NULL)) return 0;
        size_t n = strlen(root[i]);
        if (_strnicmp(full, root[i], n) && !(strlen(full) == n - 1 && !_strnicmp(full, root[i], n - 1))) return 0;     /* .. */
        strcpy(out, full);
        if (in >= 0 || writing || GetFileAttributesA(out) != INVALID_FILE_ATTRIBUTES) return 1;
    }
    return 1;
}
static int place(lua_State *L, int writing, char *out)  /* 1 = fine, else nil and a text are pushed */
{
    if (resolve(&host_mods[luaL_checkint(L, 1)], luaL_checkstring(L, 2), writing, out)) return 1;
    lua_pushnil(L); lua_pushfstring(L, "not in the mod's folders: %s", lua_tostring(L, 2));
    return 0;
}
static int failed(lua_State *L, const char *what) { lua_pushnil(L); lua_pushfstring(L, "%s (Windows error %d)", what, (int)GetLastError()); return 2; }
static int parents(char *p, int all)                    /* makes the folders above p, or p too */
{
    for (char *c = strchr(p, '\\'); c; c = strchr(c + 1, '\\')) { *c = 0; CreateDirectoryA(p, NULL); *c = '\\'; }
    return !all || CreateDirectoryA(p, NULL) || GetLastError() == ERROR_ALREADY_EXISTS;
}

static int l_size(lua_State *L)                         /* -> size, or false for a folder, or nil */
{
    char p[MAX_PATH]; WIN32_FILE_ATTRIBUTE_DATA d;
    if (!place(L, 0, p)) return 2;
    if (!GetFileAttributesExA(p, GetFileExInfoStandard, &d)) { lua_pushnil(L); return 1; }
    if (d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) lua_pushboolean(L, 0); else lua_pushnumber(L, d.nFileSizeHigh * 4294967296.0 + d.nFileSizeLow);
    return 1;
}
static int l_read(lua_State *L)
{
    char p[MAX_PATH]; double off = luaL_optnumber(L, 3, 0), len = luaL_optnumber(L, 4, 1e9); LARGE_INTEGER size, at; DWORD got = 0;
    if (!place(L, 0, p)) return 2;
    HANDLE f = CreateFileA(p, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE || !GetFileSizeEx(f, &size)) return failed(L, "cannot be read");
    double left = size.QuadPart - off;
    if (len > left) len = left;
    if (len < 0) len = 0;
    char *b = len < 1 << 28 ? malloc((size_t)len + 1) : NULL;
    at.QuadPart = (LONGLONG)off;
    int ok = b && SetFilePointerEx(f, at, NULL, FILE_BEGIN) && ReadFile(f, b, (DWORD)len, &got, NULL);
    if (ok) lua_pushlstring(L, b, got);
    int n = ok ? 1 : failed(L, "cannot be read");
    free(b); CloseHandle(f);
    return n;
}
static int l_write(lua_State *L)                        /* whole or not at all: into a new file that takes the old one's place */
{
    char p[MAX_PATH], t[MAX_PATH + 8]; size_t n; DWORD w = 0; const char *s = luaL_checklstring(L, 3, &n);
    if (!place(L, 1, p)) return 2;
    parents(p, 0);
    snprintf(t, sizeof t, "%s.new", p);
    HANDLE f = CreateFileA(t, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return failed(L, "cannot be written");
    int ok = WriteFile(f, s, n, &w, NULL) && w == n;
    CloseHandle(f);
    if (!ok || !MoveFileExA(t, p, MOVEFILE_REPLACE_EXISTING)) { int k = failed(L, "cannot be written"); DeleteFileA(t); return k; }
    lua_pushboolean(L, 1);
    return 1;
}
static void list(lua_State *L, const char *dir)         /* adds to { name = size or false } on the top */
{
    char p[MAX_PATH + 4]; WIN32_FIND_DATAA d; size_t n = strlen(dir);
    snprintf(p, sizeof p, "%s%s*", dir, n && dir[n - 1] == '\\' ? "" : "\\");
    HANDLE h = FindFirstFileA(p, &d);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (!strcmp(d.cFileName, ".") || !strcmp(d.cFileName, "..")) continue;
        lua_pushstring(L, d.cFileName);
        if (d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) lua_pushboolean(L, 0); else lua_pushnumber(L, d.nFileSizeLow);
        lua_rawset(L, -3);
    } while (FindNextFileA(h, &d));
    FindClose(h);
}
static int l_list(lua_State *L)                         /* a path of its own: from both folders, the data folder's files win */
{
    const OmMod *o = &host_mods[luaL_checkint(L, 1)]; char p[MAX_PATH], q[MAX_PATH]; const char *s = luaL_checkstring(L, 2);
    if (!place(L, 1, p)) return 2;
    lua_newtable(L);
    snprintf(q, sizeof q, "%s%s", o->dir, s);
    if (_strnicmp(s, o->dir, strlen(o->dir) - 1) && _strnicmp(s, o->data, strlen(o->data) - 1)) list(L, q);
    list(L, p);
    return 1;
}
static int l_mkdir(lua_State *L)
{
    char p[MAX_PATH];
    if (!place(L, 1, p)) return 2;
    if (!parents(p, 1)) return failed(L, "cannot be made");
    lua_pushboolean(L, 1);
    return 1;
}
static int l_remove(lua_State *L)                       /* a file, or a folder that is empty */
{
    char p[MAX_PATH];
    if (!place(L, 1, p)) return 2;
    lua_pushboolean(L, DeleteFileA(p) || RemoveDirectoryA(p));
    return 1;
}
void fs_lua(lua_State *L)
{
    static const luaL_Reg fn[] = { { "fs_size", l_size }, { "fs_read", l_read }, { "fs_write", l_write }, { "fs_list", l_list }, { "fs_mkdir", l_mkdir }, { "fs_remove", l_remove }, { NULL, NULL } };
    luaL_register(L, NULL, fn);
}
