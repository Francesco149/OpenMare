/* rh_wwcheck.c — the save WRITER vs retail (src/worldwrite.c): FUN_00549cc0 (.pat main state), its seven block
 * writers + sizers, the per-record writers (town / townext / office / merchant / ship) and FUN_0054d870 / FUN_0054d7f0
 * (.pst).
 *
 * Shadow = compare-after, stack-transparent (the rh_wscheck.c THUNK pattern): retail runs exactly as in a pure run;
 * when it returns, the port runs on the SAME objects (retail memory, identity seam) into a scratch buffer and the
 * hook compares
 *   - a writer: the byte count (eax - dst) and every byte of retail's [dst, eax) — the writers fill their output
 *     without gaps, so nothing of the buffer's earlier content survives inside it;
 *   - a sizer: the returned size.
 * The writers / sizers mutate (worldwrite.h), but every mutation is idempotent — re-running the port on the
 * post-state rewrites the values retail just wrote (the free office tags, the names' NULs, the blob slots already
 * dropped) — so the check leaves retail's state as a pure run has it.
 * Replace = the port INSTEAD of retail (C thiscall wrappers), for corpus --check --hybrid. */
#include "rhost.h"
#include "rh_hooks.h"
#include "worldwrite.h"
#include <stdlib.h>

/* ---- the seam: rhost's records ARE retail memory ---- */
static uint8_t *ww_mem(void *c, uint32_t a) { (void)c; return (uint8_t *)(uintptr_t)a; }
static void ww_free(void *c, uint32_t a) { (void)c; ((void (__cdecl *)(void *))(uintptr_t)0x64f7e2u)((void *)(uintptr_t)a); }
static ww_env_t env_new(void) { ww_env_t e = { 0 }; e.mem = ww_mem; e.free = ww_free; return e; }

/* ---- the hooked functions ---- */
typedef enum { K_W, K_S } kind_t;    /* writer thiscall(obj, dst) -> end / sizer thiscall(obj) -> size */
typedef struct {
    const char *name; uint32_t va; kind_t k;
    uint8_t *(*w)(ww_env_t *, uint32_t, uint8_t *);
    uint32_t (*s)(ww_env_t *, uint32_t);
} fn_t;
static uint32_t pat_size(ww_env_t *e, uint32_t o) { (void)o; return ww_pat_size(e); }
enum { F_PAT, F_PATSZ, F_GW, F_GWSZ, F_SHIPS, F_SHIPSSZ, F_PEND, F_PENDSZ, F_RING, F_RINGSZ, F_SCHED, F_SCHEDSZ,
       F_AIM, F_AIMSZ, F_NAMES, F_NAMESSZ, F_PST, F_PSTSZ, F_TOWN, F_TOWNEXT, F_OFFICE, F_MERCHANT, F_SHIP, F_N };
static const fn_t FN[F_N] = {
    { "ww_pat",          0x549cc0u, K_W, ww_pat, NULL },
    { "ww_pat_size",     0x549c60u, K_S, NULL, pat_size },
    { "ww_gw",           0x52f870u, K_W, ww_gw, NULL },
    { "ww_gw_size",      0x52f760u, K_S, NULL, ww_gw_size },
    { "ww_ships",        0x504010u, K_W, ww_ships, NULL },
    { "ww_ships_size",   0x503f70u, K_S, NULL, ww_ships_size },
    { "ww_pendops",      0x4d62b0u, K_W, ww_pendops, NULL },
    { "ww_pendops_size", 0x4d6270u, K_S, NULL, ww_pendops_size },
    { "ww_ring",         0x4d4b60u, K_W, ww_ring, NULL },
    { "ww_ring_size",    0x4d4b40u, K_S, NULL, ww_ring_size },
    { "ww_sched",        0x4d80f0u, K_W, ww_sched, NULL },
    { "ww_sched_size",   0x4d8080u, K_S, NULL, ww_sched_size },
    { "ww_aimgr",        0x611950u, K_W, ww_aimgr, NULL },
    { "ww_aimgr_size",   0x6118f0u, K_S, NULL, ww_aimgr_size },
    { "ww_names",        0x511c60u, K_W, ww_names, NULL },
    { "ww_names_size",   0x511b90u, K_S, NULL, ww_names_size },
    { "ww_pst",          0x54d870u, K_W, ww_pst, NULL },
    { "ww_pst_size",     0x54d7f0u, K_S, NULL, ww_pst_size },
    { "ww_town",         0x51b330u, K_W, ww_town, NULL },
    { "ww_townext",      0x6335a0u, K_W, ww_townext, NULL },
    { "ww_office",       0x4fed50u, K_W, ww_office, NULL },
    { "ww_merchant",     0x4f4010u, K_W, ww_merchant, NULL },
    { "ww_ship",         0x5177d0u, K_W, ww_ship, NULL },
};

/* ---- stack-transparent call thunks (rh_wscheck.c's, with only a post-check) ---- */
typedef struct { uint32_t va, ret, ecx, a0, a1, eax, esp, pad; } ts_t;   /* 32 bytes: the asm's offsets */
ts_t rh_wwc_ts[F_N] = {
    { 0x549cc0u }, { 0x549c60u }, { 0x52f870u }, { 0x52f760u }, { 0x504010u }, { 0x503f70u }, { 0x4d62b0u }, { 0x4d6270u },
    { 0x4d4b60u }, { 0x4d4b40u }, { 0x4d80f0u }, { 0x4d8080u }, { 0x611950u }, { 0x6118f0u }, { 0x511c60u }, { 0x511b90u },
    { 0x54d870u }, { 0x54d7f0u }, { 0x51b330u }, { 0x6335a0u }, { 0x4fed50u }, { 0x4f4010u }, { 0x5177d0u },
};
void rh_wwc_post(ts_t *t);
#define TS(I, OFF) "_rh_wwc_ts+(" #I "*32+" #OFF ")"
#define ON_SYS_STACK(I, FN) "  movl _rh_scrub_systop_p, %eax\n  movl (%eax), %esp\n  subl $64, %esp\n" \
    "  pushl $" TS(I, 0) "\n  call _" #FN "\n"
#define THUNK(NAME, I, DISP) __asm__(".text\n.globl _" #NAME "\n_" #NAME ":\n" \
    "  movl %ecx, " TS(I, 8) "\n" \
    "  movl (%esp), %eax\n  movl %eax, " TS(I, 4) "\n" \
    "  movl 4(%esp), %eax\n  movl %eax, " TS(I, 12) "\n" \
    "  movl " TS(I, 8) ", %ecx\n" \
    "  movl $_" #NAME "_post, (%esp)\n  jmp *" TS(I, 0) "\n" \
    "_" #NAME "_post:\n" \
    "  movl %eax, " TS(I, 20) "\n" \
    "  movl " TS(I, 4) ", %eax\n  movl %eax, -" #DISP "(%esp)\n" \
    "  movl %esp, " TS(I, 24) "\n" ON_SYS_STACK(I, rh_wwc_post) \
    "  movl " TS(I, 24) ", %esp\n  movl " TS(I, 20) ", %eax\n" \
    "  jmp *" TS(I, 4) "\n");
THUNK(rh_ww_pat, 0, 8)
THUNK(rh_ww_pat_size, 1, 4)
THUNK(rh_ww_gw, 2, 8)
THUNK(rh_ww_gw_size, 3, 4)
THUNK(rh_ww_ships, 4, 8)
THUNK(rh_ww_ships_size, 5, 4)
THUNK(rh_ww_pendops, 6, 8)
THUNK(rh_ww_pendops_size, 7, 4)
THUNK(rh_ww_ring, 8, 8)
THUNK(rh_ww_ring_size, 9, 4)
THUNK(rh_ww_sched, 10, 8)
THUNK(rh_ww_sched_size, 11, 4)
THUNK(rh_ww_aimgr, 12, 8)
THUNK(rh_ww_aimgr_size, 13, 4)
THUNK(rh_ww_names, 14, 8)
THUNK(rh_ww_names_size, 15, 4)
THUNK(rh_ww_pst, 16, 8)
THUNK(rh_ww_pst_size, 17, 4)
THUNK(rh_ww_town, 18, 8)
THUNK(rh_ww_townext, 19, 8)
THUNK(rh_ww_office, 20, 8)
THUNK(rh_ww_merchant, 21, 8)
THUNK(rh_ww_ship, 22, 8)

static uint8_t *g_scr; static size_t g_scr_n;
static uint8_t *scratch(size_t n)
{
    if (n > g_scr_n) { free(g_scr); g_scr_n = n + (n >> 1); g_scr = malloc(g_scr_n); if (!g_scr) rh_fatal("ww scratch %zu", g_scr_n); }
    return g_scr;
}

void rh_wwc_post(ts_t *t)
{
    int i = (int)(t - rh_wwc_ts);
    const fn_t *f = &FN[i];
    static hook_t *hc[F_N];
    if (!hc[i]) hc[i] = rh_hook_find(f->name);
    hook_t *h = hc[i];
    h->calls++;
    ww_env_t e = env_new();
    if (f->k == K_S) {
        uint32_t p = f->s(&e, t->ecx);
        if (p != t->eax) rh_hook_diverged(h, "f%u this %08x: size retail %u port %u", g_frame, t->ecx, t->eax, p);
        return;
    }
    const uint8_t *dst = (const uint8_t *)(uintptr_t)t->a0;
    uint32_t rn = t->eax - t->a0;
    if (t->eax < t->a0 || rn > 0x4000000u) { rh_hook_diverged(h, "f%u: retail end %08x before dst %08x", g_frame, t->eax, t->a0); return; }
    uint8_t *s = scratch((size_t)rn * 2 + 0x100000);
    uint8_t *pe = f->w(&e, t->ecx, s);
    uint32_t pn = (uint32_t)(pe - s);
    if (e.err) rh_hook_diverged(h, "f%u this %08x: unknown AI-player vtable", g_frame, t->ecx);
    uint32_t n = pn < rn ? pn : rn, o = 0;
    while (o < n && s[o] == dst[o]) o++;
    if (o < n) {
        char hr[33] = "", hp[33] = "";
        for (uint32_t k = 0; k < 16 && o + k < n; k++) { sprintf(hr + 2 * k, "%02x", dst[o + k]); sprintf(hp + 2 * k, "%02x", s[o + k]); }
        uint32_t nd = 0;
        for (uint32_t k = o; k < n; k++) nd += s[k] != dst[k];
        rh_hook_diverged(h, "f%u this %08x: byte +0x%x of 0x%x differs (%u bytes): retail %s port %s", g_frame, t->ecx, o, rn, nd, hr, hp);
        if (h->logged++ < 50) rh_log("ww-diff %s f%u this %08x +0x%x retail %s port %s\n", f->name, g_frame, t->ecx, o, hr, hp);
    } else if (pn != rn) {
        rh_hook_diverged(h, "f%u this %08x: length retail 0x%x port 0x%x", g_frame, t->ecx, rn, pn);
    }
}

/* ---- replace: the port instead of retail ---- */
#define RW(NAME, FNI) uint8_t *__attribute__((thiscall)) NAME(void *obj, uint8_t *dst) \
    { rh_hook_find(FN[FNI].name)->calls++; ww_env_t e = env_new(); \
      uint8_t *r = FN[FNI].w(&e, (uint32_t)(uintptr_t)obj, dst); \
      if (e.err) { rh_hook_diverged(rh_hook_find(FN[FNI].name), "f%u: unknown AI-player vtable", g_frame); } return r; }
#define RS(NAME, FNI) uint32_t __attribute__((thiscall)) NAME(void *obj) \
    { rh_hook_find(FN[FNI].name)->calls++; ww_env_t e = env_new(); return FN[FNI].s(&e, (uint32_t)(uintptr_t)obj); }
RW(rh_wwr_pat, F_PAT) RW(rh_wwr_gw, F_GW) RW(rh_wwr_ships, F_SHIPS) RW(rh_wwr_pend, F_PEND) RW(rh_wwr_ring, F_RING) RW(rh_wwr_sched, F_SCHED)
RW(rh_wwr_aim, F_AIM) RW(rh_wwr_names, F_NAMES) RW(rh_wwr_pst, F_PST) RW(rh_wwr_town, F_TOWN) RW(rh_wwr_townext, F_TOWNEXT)
RW(rh_wwr_office, F_OFFICE) RW(rh_wwr_merchant, F_MERCHANT) RW(rh_wwr_ship, F_SHIP)
RS(rh_wwr_gwsz, F_GWSZ) RS(rh_wwr_shipssz, F_SHIPSSZ) RS(rh_wwr_pendsz, F_PENDSZ) RS(rh_wwr_ringsz, F_RINGSZ) RS(rh_wwr_schedsz, F_SCHEDSZ)
RS(rh_wwr_aimsz, F_AIMSZ) RS(rh_wwr_namessz, F_NAMESSZ) RS(rh_wwr_pstsz, F_PSTSZ)
uint32_t __cdecl rh_wwr_patsz(void) { rh_hook_find(FN[F_PATSZ].name)->calls++; ww_env_t e = env_new(); return ww_pat_size(&e); }

