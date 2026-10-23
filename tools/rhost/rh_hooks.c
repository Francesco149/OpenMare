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

typedef struct {
    const char *name;
    uint32_t va;
    void *shadow, *replace;          /* wrappers (same calling convention as the retail function) */
    long calls, diverged, skipped;
    int mode;                        /* 0 off, 1 shadow, 2 replace */
    char first[256];
} hook_t;

static hook_t HOOKS[] = {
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
