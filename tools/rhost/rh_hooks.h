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
    int dflt;                        /* from rhost.py's default list: a --port row at the VA wins */
    int logged;                      /* detail lines written to rhost.log (check modules cap it) */
} hook_t;

void rh_hook_diverged(hook_t *h, const char *fmt, ...);
hook_t *rh_hook_find(const char *name);

/* rh_wscheck.c — FUN_00549f40 (.pat main state) + its seven sub-block readers, FUN_0054da60 (.pst): asm thunks
 * (stack-transparent, rh_wscheck.c THUNK) — only their addresses are used */
void rh_ws_pat(void), rh_ws_gw(void), rh_ws_ships(void), rh_ws_pendops(void), rh_ws_blk4(void),
     rh_ws_timerops(void), rh_ws_aiplayers(void), rh_ws_names(void), rh_ws_pst(void);
/* rh_wwcheck.c — the save WRITER (src/worldwrite.c): compare-after thunks (shadow) + C replace wrappers */
#define WW_HOOKS(X) X(pat) X(pat_size) X(gw) X(gw_size) X(ships) X(ships_size) X(pendops) X(pendops_size) X(ring) \
    X(ring_size) X(sched) X(sched_size) X(aimgr) X(aimgr_size) X(names) X(names_size) X(pst) X(pst_size) X(town) \
    X(townext) X(office) X(merchant) X(ship)
#define WW_DECL(n) void rh_ww_##n(void);
WW_HOOKS(WW_DECL)
#undef WW_DECL
uint8_t *__attribute__((thiscall)) rh_wwr_pat(void *, uint8_t *), *__attribute__((thiscall)) rh_wwr_gw(void *, uint8_t *),
    *__attribute__((thiscall)) rh_wwr_ships(void *, uint8_t *), *__attribute__((thiscall)) rh_wwr_pend(void *, uint8_t *),
    *__attribute__((thiscall)) rh_wwr_ring(void *, uint8_t *), *__attribute__((thiscall)) rh_wwr_sched(void *, uint8_t *),
    *__attribute__((thiscall)) rh_wwr_aim(void *, uint8_t *), *__attribute__((thiscall)) rh_wwr_names(void *, uint8_t *),
    *__attribute__((thiscall)) rh_wwr_pst(void *, uint8_t *), *__attribute__((thiscall)) rh_wwr_town(void *, uint8_t *),
    *__attribute__((thiscall)) rh_wwr_townext(void *, uint8_t *), *__attribute__((thiscall)) rh_wwr_office(void *, uint8_t *),
    *__attribute__((thiscall)) rh_wwr_merchant(void *, uint8_t *), *__attribute__((thiscall)) rh_wwr_ship(void *, uint8_t *);
uint32_t __attribute__((thiscall)) rh_wwr_gwsz(void *), __attribute__((thiscall)) rh_wwr_shipssz(void *),
    __attribute__((thiscall)) rh_wwr_pendsz(void *), __attribute__((thiscall)) rh_wwr_ringsz(void *),
    __attribute__((thiscall)) rh_wwr_schedsz(void *), __attribute__((thiscall)) rh_wwr_aimsz(void *),
    __attribute__((thiscall)) rh_wwr_namessz(void *), __attribute__((thiscall)) rh_wwr_pstsz(void *);
uint32_t __cdecl rh_wwr_patsz(void);
#endif
