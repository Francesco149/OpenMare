/* hook.c: changing the game's code. */
#include "om.h"
#include "MinHook.h"

int om_patch(uint32_t va, const void *old, const void *now, int n)
{
    void *p = (void *)(uintptr_t)va; DWORD prot;
    if (memcmp(p, old, n)) { om_log("%x: not the bytes that were expected, left alone", va); return 0; }
    if (!VirtualProtect(p, n, PAGE_EXECUTE_READWRITE, &prot)) return 0;
    memcpy(p, now, n);
    VirtualProtect(p, n, prot, &prot);
    FlushInstructionCache(GetCurrentProcess(), p, n);
    return 1;
}

/* MinHook allows one hook per address.  The hook it gets is a jump through a variable, so that later callers can put themselves in front:
 * `orig` is what ran there before, the game's function for the first one. */
static struct { uint32_t va; void *first; } g_at[256];
static int g_n, g_many;
/* MinHook stops every other thread for each hook, and to find them it asks Windows for all threads of the machine: 45 ms each time on an ordinary Windows 11.
 * Between om_hooks_begin and om_hooks_end that happens once for all of them; until then the hooked functions run as before. */
void om_hooks_begin(void) { g_many++; }
void om_hooks_end(void)
{
    if (--g_many || !g_n) return;
    const MH_STATUS s = MH_ApplyQueued();
    if (s != MH_OK) om_log("hooks: %s", MH_StatusToString(s));
}
int om_hook(uint32_t va, void *fn, void **orig)
{
    static uint8_t *code;
    void *p = (void *)(uintptr_t)va;
    for (int i = 0; i < g_n; i++) if (g_at[i].va == va) { *orig = g_at[i].first; g_at[i].first = fn; return 1; }
    if (!code) {
        code = VirtualAlloc(NULL, 256 * 8, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
        if (!code || MH_Initialize() != MH_OK) { om_log("hooks: no memory for them"); return 0; }
    }
    if (g_n == 256) { om_log("hook %x: no room for more", va); return 0; }
    uint8_t *jmp = code + g_n * 8;
    void **to = &g_at[g_n].first;
    jmp[0] = 0xff; jmp[1] = 0x25; memcpy(jmp + 2, &to, 4);
    *to = fn;
    MH_STATUS s = MH_CreateHook(p, jmp, orig);
    if (s == MH_OK) s = g_many ? MH_QueueEnableHook(p) : MH_EnableHook(p);
    if (s != MH_OK) { om_log("hook %x: %s", va, MH_StatusToString(s)); return 0; }
    g_at[g_n++].va = va;
    return 1;
}
