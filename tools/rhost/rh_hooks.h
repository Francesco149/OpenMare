/* rh_hooks.h — the hook registry's row (rh_hooks.c) and the compare-after check wrappers that live in their own
 * modules (rh_wscheck.c: the save loader). A row with no replace wrapper is shadow-only: `--hook replace:NAME`
 * refuses it, and rhost.py lists it in CHECK_HOOKS (verify) rather than VERIFY_HOOKS (verify + hybrid). */
#ifndef RH_HOOKS_H
#define RH_HOOKS_H
#include <stdint.h>

typedef struct {
    const char *name;
    uint32_t va;
    void *shadow, *replace;          /* wrappers (same calling convention as the retail function) */
    long calls, diverged, skipped;
    int mode;                        /* 0 off, 1 shadow, 2 replace */
    char first[256];
    int logged;                      /* detail lines written to rhost.log (check modules cap it) */
} hook_t;

void rh_hook_diverged(hook_t *h, const char *fmt, ...);
hook_t *rh_hook_find(const char *name);

/* rh_wscheck.c — FUN_00549f40 (.pat main state) + its seven sub-block readers, FUN_0054da60 (.pst): asm thunks
 * (stack-transparent, rh_wscheck.c THUNK) — only their addresses are used */
void rh_ws_pat(void), rh_ws_gw(void), rh_ws_ships(void), rh_ws_pendops(void), rh_ws_blk4(void),
     rh_ws_timerops(void), rh_ws_aiplayers(void), rh_ws_names(void), rh_ws_pst(void);
#endif
