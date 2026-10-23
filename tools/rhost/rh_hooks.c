/* rh_hooks.c — port functions vs retail on identical state (`--hook shadow:NAME,replace:NAME` or
 * `--hook @file`).
 *
 * A row = a retail VA + a wrapper. The wrapper is installed by redirecting every direct `call` to
 * the VA in the exe's .text (redirect_calls). SHADOW runs retail, keeps its result, then runs the
 * port on the identical pre-state (rh_state.c rh_shadow_ex: retail module .data + heap arena +
 * allocator metadata + the virtual clock) and compares every state dword; retail stays
 * authoritative. REPLACE runs the port instead of retail (the hybrid). A port function never calls
 * its own retail VA. Add one = a wrapper + a table row, then add the name to VERIFY_HOOKS in
 * rhost.py. (openrecet origin, via OpenSummoners.) */
#include "rhost.h"
#include "economy.h"

typedef struct {
    const char *name;
    uint32_t va;
    void *shadow, *replace;          /* wrappers (same calling convention as the retail function) */
    long calls, diverged, skipped;
    int mode;                        /* 0 off, 1 shadow, 2 replace */
    char first[256];
} hook_t;

static hook_t HOOKS[];
static void diverged(hook_t *h, const char *fmt, ...)
{
    h->diverged++;
    if (h->first[0]) return;
    va_list ap; va_start(ap, fmt);
    int n = snprintf(h->first, sizeof h->first, "f%u ", g_frame);
    vsnprintf(h->first + n, sizeof h->first - n, fmt, ap);
    va_end(ap);
}

/* ---- the trade-price model (src/economy.c): FUN_0052e1d0 sell / FUN_0052e430 buy ----
 * __thiscall on the economy singleton 0x6de3d8 (E64 = the sell scarcity at +0x64), stack (good, town, amount);
 * pure: they only read the town record *(0x6de508) + town*0x9f8 — a return-value shadow suffices. */
typedef int (__attribute__((thiscall)) *econ_fn_t)(void *, int, int, int);
static econ_town_t town_view(int town)
{
    econ_town_t t;
    uint32_t r = G32(0x6de508) + (uint32_t)town * 0x9f8u;
    for (int g = 0; g < ECON_NGOODS; g++) {
        t.stock[g] = (int32_t)G32(r + 4 + 4 * g);
        for (int b = 0; b < ECON_NBANDS; b++) t.thr[g][b] = (int32_t)G32(r + 0x4f0 + 16 * g + 4 * b);
    }
    t.specialty = G8(r + 0x6f0);
    t.flags = G32(r + 0x76c);
    return t;
}
static int __attribute__((thiscall)) w_econ_sell(void *econ, int good, int town, int amount)
{
    hook_t *h = &HOOKS[0];
    h->calls++;
    econ_town_t t = town_view(town);
    int p = econ_price_sell(good, &t, amount, *(float *)((uint8_t *)econ + 0x64));
    if (h->mode == 2) return p;
    int r = ((econ_fn_t)(uintptr_t)0x52e1d0u)(econ, good, town, amount);
    if (r != p) diverged(h, "good %d town %d amount %d stock %d: retail %d port %d", good, town, amount, t.stock[good & 31], r, p);
    return r;
}
static int __attribute__((thiscall)) w_econ_buy(void *econ, int good, int town, int amount)
{
    hook_t *h = &HOOKS[1];
    h->calls++;
    econ_town_t t = town_view(town);
    int p = econ_price_buy(good, &t, amount);
    if (h->mode == 2) return p;
    int r = ((econ_fn_t)(uintptr_t)0x52e430u)(econ, good, town, amount);
    if (r != p) diverged(h, "good %d town %d amount %d stock %d T %d,%d,%d,%d spec %d: retail %d port %d", good, town, amount,
                         t.stock[good & 31], t.thr[good & 31][0], t.thr[good & 31][1], t.thr[good & 31][2], t.thr[good & 31][3],
                         t.specialty, r, p);
    return r;
}

static hook_t HOOKS[] = {
    { "econ_price_sell", 0x52e1d0u, (void *)w_econ_sell, (void *)w_econ_sell, 0, 0, 0, 0, "" },
    { "econ_price_buy",  0x52e430u, (void *)w_econ_buy,  (void *)w_econ_buy,  0, 0, 0, 0, "" },
    { NULL, 0, NULL, NULL, 0, 0, 0, 0, "" },
};

static hook_t *hook_by_name(const char *n)
{
    for (hook_t *h = HOOKS; h->name; h++) if (!strcmp(h->name, n)) return h;
    return NULL;
}

void rh_hooks_install(void)
{
    if (!O.hooks || !*O.hooks) return;
    static char spec[16384];
    if (O.hooks[0] == '@') {
        FILE *f = fopen(O.hooks + 1, "r");
        size_t n = f ? fread(spec, 1, sizeof spec - 1, f) : 0;
        if (f) fclose(f);
        spec[n] = 0;
    } else snprintf(spec, sizeof spec, "%s", O.hooks);
    for (char *t = strtok(spec, ", \r\n"); t; t = strtok(NULL, ", \r\n")) {
        char *c = strchr(t, ':');
        if (!c) rh_fatal("--hook %s: want shadow:NAME or replace:NAME", t);
        *c = 0;
        hook_t *h = hook_by_name(c + 1);
        if (!h) rh_fatal("--hook: unknown hook %s", c + 1);
        h->mode = !strcmp(t, "shadow") ? 1 : !strcmp(t, "replace") ? 2 : 0;
        void *w = h->mode == 1 ? h->shadow : h->mode == 2 ? h->replace : NULL;
        if (!w) rh_fatal("--hook %s:%s: no such wrapper", t, h->name);
        int n = redirect_calls(h->va, w);
        rh_log("hook %s:%s at %08x (%d call sites)\n", t, h->name, h->va, n);
    }
}

void rh_hooks_report(void)
{
    for (hook_t *h = HOOKS; h->name; h++)
        if (h->mode)
            rh_log("hook-result %s mode=%s calls=%ld diverged=%ld skipped=%ld%s%s\n", h->name, h->mode == 1 ? "shadow" : "replace",
                   h->calls, h->diverged, h->skipped, h->first[0] ? " first: " : "", h->first);
}
