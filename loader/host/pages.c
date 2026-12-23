/* pages.c: the settings of the mods on the "Enhancements" screen (ui/ui.h).  api.lua describes the pages, one per mod with a [config] and the list of all mods;
 * here they become the C records that the screen wants.  They live until the game ends. */
#include "host.h"
#include "../ui/ui.h"
#include <stdlib.h>

typedef struct { int m, ref; } owner;                   /* whose row it is, and the function that takes the new value */

static char *text(lua_State *L, int t, const char *key) /* a field that is a text, from UTF-8 into the game's character set; NULL = not there */
{
    wchar_t w[600]; char b[600], *out = NULL;
    lua_getfield(L, t, key);
    const char *s = lua_tostring(L, -1);
    if (s) {
        if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s, -1, w, 600) && WideCharToMultiByte(1252, 0, w, -1, b, 600, "?", NULL)) s = b;
        out = _strdup(s);
        for (char *p = out; *p; p++) if ((unsigned char)*p < ' ') *p = ' ';
    }
    lua_pop(L, 1);
    return out;
}
static double number(lua_State *L, int t, const char *key)
{
    lua_getfield(L, t, key);
    double v = lua_tonumber(L, -1);
    lua_pop(L, 1);
    return v;
}
static int flag(lua_State *L, int t, const char *key)
{
    lua_getfield(L, t, key);
    int v = lua_toboolean(L, -1);
    lua_pop(L, 1);
    return v;
}
static void changed(const om_row *r, const char *value)
{
    owner *o = r->user; lua_State *L = host_L();
    if (host_mods[o->m].off) return;
    lua_rawgeti(L, LUA_REGISTRYINDEX, o->ref);
    lua_pushstring(L, value);
    host_call(L, o->m, 1, 0, "mod.config.on_change");
}
static int l_page(lua_State *L)                         /* title, list of rows: { m, kind, label, help, section, key, def, min, max, step, unit, values, names, restart, changed } */
{
    static const char *const kinds[] = { "switch", "choice", "number", "slider", NULL };
    lua_settop(L, 2);
    int n = (int)lua_objlen(L, 2);
    if (!n) return 0;
    om_page *p = calloc(1, sizeof *p); om_row *rows = calloc(n, sizeof *rows);
    for (int i = 0; i < n; i++) {
        om_row *r = &rows[i];
        lua_rawgeti(L, 2, i + 1);
        lua_getfield(L, 3, "kind");
        r->kind = luaL_checkoption(L, -1, NULL, kinds);
        lua_pop(L, 1);
        r->label = text(L, 3, "label"); r->help = text(L, 3, "help"); r->unit = text(L, 3, "unit");
        r->section = text(L, 3, "section"); r->key = text(L, 3, "key"); r->def = text(L, 3, "def");
        r->min = number(L, 3, "min"); r->max = number(L, 3, "max"); r->step = number(L, 3, "step");
        r->flags = flag(L, 3, "restart") ? OM_RESTART : OM_PREVIEW;
        if (r->kind == OM_CHOICE) {
            lua_getfield(L, 3, "values"); lua_getfield(L, 3, "names");
            int k = (int)lua_objlen(L, 4);
            om_choice *c = calloc(k + 1, sizeof *c);
            lua_newtable(L);                            /* text() reads fields of a table */
            for (int j = 0; j < k; j++) {
                lua_rawgeti(L, 4, j + 1); lua_setfield(L, 6, "v");
                lua_rawgeti(L, 5, j + 1); lua_setfield(L, 6, "n");
                c[j].value = text(L, 6, "v"); c[j].name = text(L, 6, "n");
                if (!c[j].name) c[j].name = c[j].value;
            }
            r->choices = c;
            lua_settop(L, 3);
        }
        lua_getfield(L, 3, "changed");
        if (lua_isfunction(L, -1)) {
            owner *o = malloc(sizeof *o);
            o->m = (int)number(L, 3, "m"); o->ref = luaL_ref(L, LUA_REGISTRYINDEX);
            r->user = o; r->changed = changed;
        }
        lua_settop(L, 2);
    }
    lua_pushvalue(L, 1);
    lua_newtable(L); lua_pushvalue(L, 1); lua_setfield(L, -2, "t");
    p->title = text(L, lua_gettop(L), "t"); p->rows = rows; p->n = n;
    om_ui_add_page(p);
    return 0;
}
void page_lua(lua_State *L) { lua_pushcfunction(L, l_page); lua_setfield(L, -2, "page"); }
