/* native.c: a mod that is a DLL, against openmare_mod.h only.  Works in the test program and in the game. */
#include "openmare_mod.h"
#include <stdio.h>

static const OmApi *A; static OmMod *me; static int g_entry;
static int (__cdecl *real)(int);
static int __cdecl mine(int x) { return real(x) + 1000; }
static void entry(const OmEntry *e, void *u) { (void)e; ++*(int *)u; }
static void frame(void *u) { static int n; char b[80]; (void)u; if (++n == 60) { sprintf(b, "60 frames, %d entries", g_entry); A->log(me, b); } }
static void once(void *u) { A->log(me, u); }

__declspec(dllimport) void *__stdcall GetModuleHandleA(const char *); __declspec(dllimport) void *__stdcall GetProcAddress(void *, const char *);
__declspec(dllexport) int OpenMareModInit(const OmApi *api, OmMod *self)
{
    char b[200]; int v;
    A = api; me = self;
    void *f = GetProcAddress(GetModuleHandleA(0), "t_twice");
    uint32_t va = f ? (uint32_t)(uintptr_t)f : api->sym_fn("frame_limiter");
    sprintf(b, "abi %u, size %s, frame_limiter %x, bad read %d, hook %d, entry %d", api->abi, api->config_get(self, "size"), api->sym_fn("frame_limiter"), api->mem_read((void *)8, &v, 4),
            f ? api->hook(self, va, mine, (void **)&real) : -1, api->hook_entry(self, va, entry, &g_entry) != 0);
    api->log(self, b);
    if (f) { int r = ((int (__cdecl *)(int))f)(1); sprintf(b, "twice of 1 is %d, entries %d", r, g_entry); api->log(self, b); }
    api->config_set(self, "size", "13");
    api->main(self, once, "main");
    api->on_frame(self, frame, 0);
    return 0;
}
