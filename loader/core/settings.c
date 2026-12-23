/* settings.c: openmare\settings.ini.  The file is kept as lines, so whatever a player wrote into it stays. */
#include "om.h"
#include <stdio.h>
#include <stdlib.h>

static char **g_line; static int g_n;
static DWORD g_changed;

static void put(int at, const char *s)                  /* a new line before number `at` */
{
    g_line = realloc(g_line, (g_n + 1) * sizeof *g_line);
    memmove(g_line + at + 1, g_line + at, (g_n++ - at) * sizeof *g_line);
    g_line[at] = _strdup(s);
}
static int section_is(const char *l, const char *s)
{
    size_t n = strlen(s);
    while (*l == ' ' || *l == '\t') l++;
    return *l == '[' && !_strnicmp(l + 1, s, n) && l[n + 1] == ']';
}
static int find(const char *section, const char *key, int *end)         /* the line of a key, or -1; *end = where a new one goes, -1 = no such section */
{
    int in = 0; size_t n = strlen(key);
    *end = -1;
    for (int i = 0; i < g_n; i++) {
        const char *l = g_line[i];
        while (*l == ' ' || *l == '\t') l++;
        if (*l == '[') in = section_is(l, section);
        if (!in) continue;
        if (*l) *end = i + 1;
        if (_strnicmp(l, key, n)) continue;
        for (l += n; *l == ' ' || *l == '\t'; l++) {}
        if (*l == '=') return i;
    }
    return -1;
}

void om_settings_load(void)
{
    char b[1024];
    FILE *f = _wfopen(om_path(L"settings.ini"), L"r");
    if (!f) return;
    while (fgets(b, sizeof b, f)) { b[strcspn(b, "\r\n")] = 0; put(g_n, b); }
    fclose(f);
}
const char *om_get(const char *section, const char *key, const char *def)
{
    static char out[8][256]; static unsigned k;
    int e, i = find(section, key, &e);
    if (i < 0) return def;
    const char *v = strchr(g_line[i], '=') + 1;
    while (*v == ' ' || *v == '\t') v++;
    char *o = out[k++ & 7];
    snprintf(o, 256, "%s", v);
    char *c = strstr(o, " ;");                          /* a remark behind the value */
    if (c) *c = 0;
    for (size_t n = strlen(o); n && (o[n - 1] == ' ' || o[n - 1] == '\t'); ) o[--n] = 0;
    return *o ? o : def;
}
int om_get_int(const char *section, const char *key, int def)
{
    const char *v = om_get(section, key, NULL); char *e;
    if (!v) return def;
    if (!_stricmp(v, "on") || !_stricmp(v, "yes") || !_stricmp(v, "true")) return 1;
    if (!_stricmp(v, "off") || !_stricmp(v, "no") || !_stricmp(v, "false")) return 0;
    long n = strtol(v, &e, 0);
    return e == v ? def : n;
}
void om_set(const char *section, const char *key, const char *value)
{
    char b[512]; int e, i = find(section, key, &e);
    snprintf(b, sizeof b, "%s = %s", key, value);
    if (i >= 0) {
        if (!strcmp(om_get(section, key, ""), value)) return;
        char *c = strstr(strchr(g_line[i], '='), " ;");
        if (c) snprintf(b + strlen(b), sizeof b - strlen(b), "%s", c);
        free(g_line[i]); g_line[i] = _strdup(b);
    } else {
        if (e < 0) {
            char s[128];
            snprintf(s, sizeof s, "[%s]", section);
            if (g_n) put(g_n, "");
            put(g_n, s);
            e = g_n;
        }
        put(e, b);
    }
    g_changed = GetTickCount() | 1;
}
void om_settings_tick(int now)
{
    if (!g_changed || (!now && GetTickCount() - g_changed < 500)) return;
    g_changed = 0;
    FILE *f = _wfopen(om_path(L"settings.new"), L"w");
    if (!f) return;
    for (int i = 0; i < g_n; i++) fprintf(f, "%s\n", g_line[i]);
    if (!fclose(f)) MoveFileExW(om_path(L"settings.new"), om_path(L"settings.ini"), MOVEFILE_REPLACE_EXISTING);
}
