/* The smallest native mod.  i686-w64-mingw32-gcc -O2 -shared -static-libgcc -I../../host -o native-hello.dll native-hello.c   (or `make -C loader examples`) */
#include "openmare_mod.h"
#include <stdio.h>
#include <stdlib.h>

static const OmApi *api; static OmMod *self;
static int every, waits;

static void __cdecl limiter(const OmEntry *at, void *user) { (void)at; (void)user; waits++; }

static void __cdecl frame(void *user)
{
    static int n; char b[100]; uint32_t count = 0;
    (void)user;
    if (++n % every) return;
    api->mem_read((void *)(uintptr_t)api->sym_var("g_frame_count"), &count, 4);
    snprintf(b, sizeof b, "%d frames, the game counts %u, its limiter ran %d times", n, count, waits);
    api->log(self, b);
}

__declspec(dllexport) int __cdecl OpenMareModInit(const OmApi *a, OmMod *me)
{
    if (a->abi != OM_ABI) return 1;
    api = a; self = me;
    every = atoi(api->config_get(self, "frames"));
    api->hook_entry(self, api->sym_fn("frame_limiter"), limiter, NULL);
    api->on_frame(self, frame, NULL);
    return 0;
}
