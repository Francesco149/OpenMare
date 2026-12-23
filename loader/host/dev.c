/* dev.c: Lua from the command line, for people who write mods.  Off unless settings.ini says [dev] server = on; `loader/tools/ml.py lua` is the other end.
 * After recettear-mod-loader (core/devserver.c).
 *
 * Only this computer can connect.  A web page open in a browser is on this computer too, and can send a request here: its first line is "POST / HTTP/1.1",
 * which is no command, and after a line that is no command the connection is closed.
 *   request: `ping` or `lua HEX`     answer: `ok TEXT` or `err TEXT`, with \n and \\ in it */
#include <winsock2.h>
#include "host.h"
#include <stdio.h>
#include <stdlib.h>

typedef struct { char *code; size_t n; char *out; int ok; HANDLE done; volatile LONG state; } job;   /* state: 1 = finished, 2 = nobody waits any more */
static void job_free(job *j) { free(j->code); free(j->out); CloseHandle(j->done); free(j); }

static void __cdecl run(void *user)                     /* on the game's thread */
{
    job *j = user; lua_State *L = host_L(); int top = lua_gettop(L);
    lua_rawgeti(L, LUA_REGISTRYINDEX, host_mods[0].ref);
    lua_getfield(L, -1, "run");
    lua_pushlstring(L, j->code, j->n);
    if (host_call(L, 0, 1, 2, "the console")) { j->ok = lua_toboolean(L, -2); j->out = _strdup(lua_tostring(L, -1)); }
    else j->out = _strdup("failed: see the log");
    lua_settop(L, top);
    if (InterlockedExchange(&j->state, 1) == 2) job_free(j); else SetEvent(j->done);
}

static void answer(SOCKET s, int ok, const char *t)
{
    size_t n = strlen(t); char *b = malloc(n * 2 + 8), *o = b + sprintf(b, ok ? "ok " : "err ");
    for (; *t; t++) if (*t == '\\' || *t == '\n') { *o++ = '\\'; *o++ = *t == '\n' ? 'n' : '\\'; } else *o++ = *t;
    *o++ = '\n';
    for (char *p = b; p < o; ) { int k = send(s, p, o - p, 0); if (k <= 0) break; p += k; }
    free(b);
}
static int nibble(char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1; }
static int line(SOCKET s, char *l)                      /* 0 = close the connection */
{
    char b[100];
    if (!strcmp(l, "ping")) { snprintf(b, sizeof b, "frame=%u edition=%s mods=%d", om_frame, om_edition_name, host_nmods - 1); answer(s, 1, b); return 1; }
    if (strncmp(l, "lua ", 4)) return 0;
    l += 4;
    job *j = calloc(1, sizeof *j);
    j->n = strlen(l) / 2; j->code = malloc(j->n + 1); j->done = CreateEventA(NULL, TRUE, FALSE, NULL);
    for (size_t i = 0; i < j->n; i++) {
        int hi = nibble(l[2 * i]), lo = nibble(l[2 * i + 1]);
        if (hi < 0 || lo < 0) { job_free(j); return 0; }
        j->code[i] = hi * 16 + lo;
    }
    host_main(0, LUA_NOREF, run, j);
    if (WaitForSingleObject(j->done, 20000) != WAIT_OBJECT_0 && InterlockedExchange(&j->state, 2) != 1) { answer(s, 0, "no frame of the game in 20 seconds"); return 1; }
    answer(s, j->ok, j->out ? j->out : "");
    job_free(j);
    return 1;
}
static DWORD WINAPI server(void *u)
{
    WSADATA w; struct sockaddr_in a = { .sin_family = AF_INET }; BOOL one = TRUE;
    int port = (int)(intptr_t)u, last = port + 20;
    if (WSAStartup(MAKEWORD(2, 2), &w)) return 0;
    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP), c;
    setsockopt(s, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, (const char *)&one, sizeof one);
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    while (a.sin_port = htons(port), bind(s, (struct sockaddr *)&a, sizeof a)) if (++port > last) { om_log("dev server: no free port"); return 0; }     /* a second game */
    if (listen(s, 2)) return 0;
    om_log("dev server on 127.0.0.1:%d", port);
    while ((c = accept(s, NULL, NULL)) != INVALID_SOCKET) {
        size_t cap = 65536, n = 0; char *b = malloc(cap), *e; int k, open = 1;
        while (open && (k = recv(c, b + n, cap - n - 1, 0)) > 0) {
            n += k;
            while (open && (e = memchr(b, '\n', n))) { *e = 0; if (e > b && e[-1] == '\r') e[-1] = 0; open = line(c, b); n -= e + 1 - b; memmove(b, e + 1, n); }
            if (n + 1 >= cap) { if (cap >= 1 << 24) break; b = realloc(b, cap *= 2); }
        }
        free(b); closesocket(c);
    }
    return 0;
}
void dev_start(void) { CloseHandle(CreateThread(NULL, 0, server, (void *)(intptr_t)om_get_int("dev", "port", 27300), 0, NULL)); }
