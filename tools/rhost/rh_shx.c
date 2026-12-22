/* rh_shx.c — the generic shadow: any port function (rh_port.c's rows) against retail on the same state.
 *
 * A row's thunk lands here when the row is due (rh_port.c shadow_thunk). The compare is a state machine without a frame on
 * the game's stack: three asm entries (due call, a return, an abort) save the registers and the x87 state, switch to a
 * private stack, let C decide what runs next, and resume there.
 *   shx_enter    memory's mirror is brought up to date, the frame saved, our label put in place of the return address →
 *                retail's body runs with ESP, registers and stack exactly as called
 *   shx_return   (1) retail returned: what it wrote is kept aside and rolled back → the port runs from the same ESP
 *                (2) the port returned: compared, retail's results put in place → the caller goes on, none the wiser
 *
 * What is compared: every dword of the retail modules' .data and of the heap arena (headless: also the DEV region, i.e. the
 * fake device's surfaces), the caller's stack above the arguments up to the stack's top, the return value by its kind, the
 * bytes popped, ebx / esi / edi / ebp (ecx / edx where callers count on them), x87 depth and control word, the virtual clock, the regions the CRT gives back.
 * Equal by rule: two values that both point into the stack (call-depth residue), a thunk and its function's VA, volatile.txt, and
 * the bytes that retail itself copies from a local it never set (unset_bytes: field by field, as in rhs.py).
 * Rolled back but not compared: allocator tables, the Miles pool, handle numbers, open files' positions, rhost's host
 * tables and the wrapper's own .data, the dead stack below ESP (retail's is put back: its later uninitialized reads).
 *
 * COST follows the pages written. The arena and DEV regions are reserved with MEM_WRITE_WATCH; g_mir holds a copy of every
 * page as of the last sync, so a snapshot = copy the pages written since; a rollback = copy back the pages the call wrote.
 * The modules' .data (image pages: no write watch) are ~0.6 MB, copied / compared whole.
 *
 * EFFECTS. Every external call goes through rh_scrub.c's thunks, which report here while a compare runs (rh_shx_extern).
 * By import name: harmless (queries, strings, critical sections) / restorable (heap, registry, Miles, device and COM calls
 * when headless: the state they touch is saved first) / final: presents, message pumps, threads, file writes, windows, anything not
 * listed. A final effect in retail's run ends the compare there ("not compared: WHAT": retail just goes on, once), and the functions
 * called inside it can be compared again. In the port's run it is a divergence: retail did not do it.
 * A fault, a C++ throw retail did not make, or HANG_MS without a return in the port's run end that run: a divergence too, and
 * the game goes on with retail's result. A call retail leaves by an exception is noticed at the next due call and given up. */
#include "rhost.h"
#include "rh_port.h"

#define PG 4096u
#define SYS_LO  0x58600000u
#define SHX_LO  0x58700000u          /* between rh_scrub's system stack and retail's: ours */
#define SHX_TOP 0x587fff00u
static uint32_t g_slo = 0x58800000u, g_shi = RH_MAIN_STACK_HI;       /* the stack compares run on: retail's main one, or a worker fiber's (shx_enter) */
#define GSTK_LO g_slo
#define GSTK_HI g_shi
#define GSTK_BASE (g_shi == RH_MAIN_STACK_HI ? RH_MAIN_STACK_LO : g_slo)
#define DEAD 16384u
#define STK_MAX 0x100000u
#define HANG_MS 5000u
#define MAX_WRITTEN 16384u           /* pages (64 MB) one call may write */

typedef struct { uint32_t eax, ecx, edx, ebx, esi, edi, ebp, esp, eip; } regs_t;
regs_t g_shx_s, g_shx_r;             /* saved at an entry; what to resume with */
uint8_t g_shx_fs[108], g_shx_fr[108];
volatile uint32_t g_shx_phase, g_shx_active_esp = 0xffffffffu;

/* ---- the asm entries ---- */
#define SAVE_REGS \
    "movl %eax, _g_shx_s\n\t movl %ecx, _g_shx_s+4\n\t movl %edx, _g_shx_s+8\n\t movl %ebx, _g_shx_s+12\n\t" \
    "movl %esi, _g_shx_s+16\n\t movl %edi, _g_shx_s+20\n\t movl %ebp, _g_shx_s+24\n\t"
#define RESUME \
    "frstor _g_shx_fr\n\t" \
    "movl _g_shx_r, %eax\n\t movl _g_shx_r+4, %ecx\n\t movl _g_shx_r+8, %edx\n\t movl _g_shx_r+12, %ebx\n\t" \
    "movl _g_shx_r+16, %esi\n\t movl _g_shx_r+20, %edi\n\t movl _g_shx_r+24, %ebp\n\t movl _g_shx_r+28, %esp\n\t" \
    "jmp *_g_shx_r+32"
__attribute__((naked)) void rh_shx_slow(void)          /* [esp] = the row's index, then the caller's frame */
{
    __asm__(SAVE_REGS "popl _g_shx_s+32\n\t movl %esp, _g_shx_s+28\n\t fnsave _g_shx_fs\n\t cld\n\t"
            "movl $0x587fff00, %esp\n\t call _shx_enter\n\t" RESUME);
}
__attribute__((naked)) static void shx_label(void)     /* retail's body or the port returned here */
{
    __asm__(SAVE_REGS "movl %esp, _g_shx_s+28\n\t fnsave _g_shx_fs\n\t cld\n\t"
            "movl $0x587fff00, %esp\n\t call _shx_return\n\t" RESUME);
}
__attribute__((naked)) static void shx_abort_entry(void)
{
    __asm__("fninit\n\t cld\n\t movl $0x587fff00, %esp\n\t call _shx_aborted\n\t" RESUME);
}

/* ---- the memory mirror ---- */
static uint8_t **g_mir;              /* [1M pages] → its copy as of the last sync; NULL = zeros (or never committed) */
static uint8_t g_zero[PG];
static uint8_t *g_slab; static uint32_t g_slab_left; static uint8_t **g_slab_free; static uint32_t g_nsfree, g_csfree;
static uint8_t *slab(void)
{
    if (g_nsfree) return g_slab_free[--g_nsfree];
    if (!g_slab_left) { g_slab = malloc(4095u * PG); g_slab_left = 4095; }
    uint8_t *p = g_slab; g_slab += PG; g_slab_left--;
    return p;
}
static uint8_t *mir_page(uint32_t pg) { return g_mir[pg] ? g_mir[pg] : g_zero; }
static uint32_t g_regions[8][2]; static int g_nregions, g_ndevfrom;
static void **g_ww; static uint32_t *g_wp; static uint32_t g_nwp, g_cwp;      /* the page list of the last watch read */
static uint64_t g_t_watch;
static uint64_t tsc(void) { uint32_t a, d; __asm__ volatile("rdtsc" : "=a"(a), "=d"(d)); return ((uint64_t)d << 32) | a; }
static void regions(void)
{
    g_nregions = rh_heap_watch_ranges(g_regions, 4);
    g_ndevfrom = g_nregions;
    g_nregions += rh_dev_ranges(g_regions + g_nregions, 2);
}
#define WWN 65536u
/* the pages written since the last reset → g_wp[0..g_nwp); the watch starts over */
static void watch_read(int dev)                  /* dev: the DEV region too */
{
    uint64_t t0 = tsc();
    regions();
    g_nwp = 0;
    for (int i = 0; i < (dev ? g_nregions : g_ndevfrom); i++) {
        uint32_t lo = g_regions[i][0], hi = g_regions[i][1];
        while (lo < hi) {
            ULONG_PTR n = WWN; DWORD gran = 0;
            UINT r = GetWriteWatch(WRITE_WATCH_FLAG_RESET, (void *)(uintptr_t)lo, hi - lo, g_ww, &n, &gran);
            if (r) rh_fatal("rh_shx: GetWriteWatch(%08x..%08x) failed (err %lu)", lo, hi, GetLastError());
            if (g_nwp + n > g_cwp) { g_cwp = (g_nwp + (uint32_t)n) * 2; g_wp = realloc(g_wp, g_cwp * 4); }
            for (ULONG_PTR k = 0; k < n; k++) g_wp[g_nwp++] = (uint32_t)(uintptr_t)g_ww[k] >> 12;
            if (n < WWN) break;
            lo = ((uint32_t)(uintptr_t)g_ww[n - 1] & ~(PG - 1)) + PG;
        }
    }
    g_t_watch += tsc() - t0;
}

/* pages the CRT gives back (VirtualFree MEM_DECOMMIT of a small-block region) while a compare runs stay committed until
 * its end: their bytes may have to come back */
static uint8_t *g_pend;              /* [1M pages] 1 = given back in the present run */
static uint32_t *g_pl; static uint32_t g_npl, g_cpl;
static uint32_t *g_pl1; static uint32_t g_npl1, g_cpl1;                 /* retail's run's list */
int rh_shx_defer_decommit(uint32_t lo, uint32_t hi)
{
    if (!g_shx_phase) return 0;
    for (uint32_t pg = lo >> 12; pg < hi >> 12; pg++) {
        if (g_pend[pg]) continue;
        MEMORY_BASIC_INFORMATION mi;
        if (!VirtualQuery((void *)(uintptr_t)(pg << 12), &mi, sizeof mi)) continue;
        if (mi.State != MEM_COMMIT) { pg += (uint32_t)(((uint32_t)(uintptr_t)mi.BaseAddress + mi.RegionSize) >> 12) - pg - 1; continue; }
        g_pend[pg] = 1;
        if (g_npl == g_cpl) { g_cpl = g_cpl ? g_cpl * 2 : 1024; g_pl = realloc(g_pl, g_cpl * 4); }
        g_pl[g_npl++] = pg;
    }
    return 1;
}
void rh_shx_committed(uint32_t lo, uint32_t hi)        /* a commit: pages given back earlier in this run read as zeros again */
{
    if (!g_shx_phase || !g_npl) return;
    for (uint32_t pg = lo >> 12; pg < (hi + PG - 1) >> 12; pg++)
        if (g_pend[pg] == 1) { memset((void *)(uintptr_t)(pg << 12), 0, PG); g_pend[pg] = 2; }
}
void rh_shx_decommitted(uint32_t lo, uint32_t hi)      /* outside a compare: the mirror forgets the pages */
{
    if (!g_mir || g_shx_phase) return;
    for (uint32_t pg = lo >> 12; pg < (hi + PG - 1) >> 12; pg++)
        if (g_mir[pg]) {
            MEMORY_BASIC_INFORMATION mi;
            if (VirtualQuery((void *)(uintptr_t)(pg << 12), &mi, sizeof mi) && mi.State == MEM_COMMIT) continue;
            if (g_nsfree == g_csfree) { g_csfree = g_csfree ? g_csfree * 2 : 1024; g_slab_free = realloc(g_slab_free, g_csfree * sizeof *g_slab_free); }
            g_slab_free[g_nsfree++] = g_mir[pg]; g_mir[pg] = NULL;
        }
}
static int committed(uint32_t pg)
{
    if ((pg << 12) < 0x50000000u || (pg << 12) >= 0x58000000u) return 1;        /* only the VREG region ever gives pages back */
    MEMORY_BASIC_INFORMATION mi;
    return VirtualQuery((void *)(uintptr_t)(pg << 12), &mi, sizeof mi) && mi.State == MEM_COMMIT;
}

/* the modules' writable sections: mirrored whole */
static uint32_t g_mr[64][2]; static int g_nmr;
static uint8_t *g_mpre, *g_mret; static uint32_t g_mcap, g_mtot;
static uint8_t *g_mdirty;            /* per 4 KB of g_mpre: written by retail's run */
static void mod_ranges(void)
{
    g_nmr = 0; g_mtot = 0;
    for (int i = 0; i < g_nmods; i++)
        for (int k = 0; !g_mods[i].wrapper && !g_mods[i].unloaded && k < g_mods[i].ndata && g_nmr < 64; k++) {
            g_mr[g_nmr][0] = g_mods[i].data[k][0]; g_mr[g_nmr][1] = g_mods[i].data[k][1] & ~3u;
            g_mtot += ((g_mr[g_nmr][1] - g_mr[g_nmr][0]) + PG - 1) & ~(PG - 1);
            g_nmr++;
        }
    if (g_mtot > g_mcap) {
        free(g_mpre); free(g_mret); free(g_mdirty);
        g_mcap = g_mtot + 0x40000; g_mpre = malloc(g_mcap); g_mret = malloc(g_mcap); g_mdirty = malloc(g_mcap / PG + 1);
    }
}
#define MOD_BLOCKS(va, off, len) \
    for (uint32_t i_ = 0, base_ = 0; i_ < (uint32_t)g_nmr; base_ += ((g_mr[i_][1] - g_mr[i_][0]) + PG - 1) & ~(PG - 1), i_++) \
        for (uint32_t va = g_mr[i_][0], off = base_, len; va < g_mr[i_][1] && (len = g_mr[i_][1] - va < PG ? g_mr[i_][1] - va : PG, 1); va += PG, off += PG)

/* the DEV region (each frame rewrites megabytes of surfaces) is mirrored only for rows known to touch it (prow_t.dev);
 * for the others its written pages are just marked stale. A row not known to that does touch it gives that compare up
 * (retail's run stands), gets the mark and is due again at its next call. */
static uint8_t *g_stale; static uint32_t *g_sl; static uint32_t g_nsl, g_csl;      /* DEV pages whose mirror is old */
static int is_dev(uint32_t pg) { return (pg << 12) >= RH_DEV_LO && (pg << 12) < RH_DEV_HI; }
/* a page the watch reported whose bytes stand: into the mirror (a DEV page: stale) */
static void mark_written(uint32_t pg)
{
    if (is_dev(pg)) {
        if (g_stale[pg]) return;
        g_stale[pg] = 1;
        if (g_nsl == g_csl) { g_csl = g_csl ? g_csl * 2 : 4096; g_sl = realloc(g_sl, g_csl * 4); }
        g_sl[g_nsl++] = pg;
    } else if (committed(pg)) {
        if (!g_mir[pg]) g_mir[pg] = slab();
        memcpy(g_mir[pg], (void *)(uintptr_t)(pg << 12), PG);
    }
}

static uint64_t g_t_sync; static uint64_t g_n_sync; static uint32_t g_nsyncs;
static void sync(int dev)
{
    uint64_t t0 = tsc();
    static int first = 1;
    watch_read(1);
    if (first) {
        first = 0;
        for (int i = 0; i < g_nregions; i++)
            for (uint32_t a = g_regions[i][0]; a < g_regions[i][1]; ) {
                MEMORY_BASIC_INFORMATION mi;
                if (!VirtualQuery((void *)(uintptr_t)a, &mi, sizeof mi)) break;
                uint32_t e = (uint32_t)(uintptr_t)mi.BaseAddress + (uint32_t)mi.RegionSize;
                if (e > g_regions[i][1]) e = g_regions[i][1];
                for (; a < e; a += PG)
                    if (mi.State == MEM_COMMIT && memcmp((void *)(uintptr_t)a, g_zero, PG)) memcpy(g_mir[a >> 12] = slab(), (void *)(uintptr_t)a, PG);
            }
    } else {
        uint32_t ndev = 0;
        for (uint32_t k = 0; k < g_nwp; k++) {
            uint32_t pg = g_wp[k];
            if (is_dev(pg) && !dev) ndev++;
            mark_written(pg);
        }
        if (dev) {
            for (uint32_t k = 0; k < g_nsl; k++) {
                uint32_t pg = g_sl[k];
                if (!g_mir[pg]) g_mir[pg] = slab();
                memcpy(g_mir[pg], (void *)(uintptr_t)(pg << 12), PG);
                g_stale[pg] = 0;
            }
            g_n_sync += g_nsl; g_nsl = 0;
        }
        g_n_sync += g_nwp - ndev;
    }
    g_nsyncs++;
    mod_ranges();
    MOD_BLOCKS(va, off, len) memcpy(g_mpre + off, (void *)(uintptr_t)va, len);
    g_t_sync += tsc() - t0;
}

/* ---- host state: saved when an external call first needs it, once per compare ---- */
enum { L_HEAP = 1, L_HOST = 2, L_MILES = 4, L_FILES = 8 };
typedef struct {
    void *heap; uint8_t *host, *miles, *wrap;
    uint32_t hmark;
    struct { uint32_t k, pos; } fpos[64]; int nfpos;
} lazy_t;
static lazy_t g_l0, g_l1;            /* before the call / after retail's run */
static uint32_t g_commit1[2];        /* the arena's committed tops after retail's run */
static int g_files1;                 /* retail's run touched files */
static uint32_t g_lazy, g_l1_have;   /* what g_l0 / g_l1 hold */
static uint32_t wrap_size(int copy, uint8_t *b, int restore)     /* the wrapper's .data + rhost's fixed objects */
{
    uint32_t r[8][2], o = 0; int n = 0;
    for (int i = 0; i < g_nmods; i++) if (g_mods[i].wrapper) for (int k = 0; k < g_mods[i].ndata && n < 6; k++) { r[n][0] = g_mods[i].data[k][0]; r[n][1] = g_mods[i].data[k][1]; n++; }
    n += rh_fixed_ranges(r + n, 1);
    for (int i = 0; i < n; i++) {
        if (copy) { if (restore) memcpy((void *)(uintptr_t)r[i][0], b + o, r[i][1] - r[i][0]); else memcpy(b + o, (void *)(uintptr_t)r[i][0], r[i][1] - r[i][0]); }
        o += r[i][1] - r[i][0];
    }
    return o;
}
static void lazy_save(lazy_t *l, uint32_t what)
{
    if (what & L_HEAP) l->heap = rh_heap_meta_save();
    if (what & L_HOST) {
        if (!l->host) l->host = malloc(rh_snap_blocks_size());
        rh_snap_blocks_save(l->host);
        l->wrap = realloc(l->wrap, wrap_size(0, NULL, 0)); wrap_size(1, l->wrap, 0);
    }
    if (what & L_MILES) { if (!l->miles) l->miles = malloc(rh_miles_state_size()); rh_miles_state_save(l->miles); }
}
static void lazy_restore(lazy_t *l, uint32_t what)
{
    if (what & L_HOST) { rh_snap_blocks_restore(l->host); wrap_size(1, l->wrap, 1); }
    if (what & L_MILES) rh_miles_state_restore(l->miles);
    if (what & L_HEAP) rh_heap_meta_restore(l->heap);
}
static void lazy_need(uint32_t what)
{
    what &= ~g_lazy;
    if (!what) return;
    lazy_save(&g_l0, what);
    if (what & L_FILES) { g_l0.hmark = rh_handle_mark(); g_l0.nfpos = rh_handles_filepos((uint32_t *)g_l0.fpos, 64); }
    g_lazy |= what;
}

/* ---- contexts ---- */
typedef struct { prow_t *row; uint32_t esp, ret; const char *why; } ctx_t;
#define MAXCTX 256
static ctx_t g_cx[MAXCTX]; static int g_ncx;        /* the return addresses our label stands for; the last one is live when phase != 0 */
static regs_t g_in, g_ret;                          /* the registers at the call; after retail's run */
static uint8_t g_fin[108], g_fret[108];
static uint32_t g_teb_err, g_teb_err1, g_seh;
static uint32_t g_clk0[3], g_clk1[3], g_scr0[3];
static uint8_t *g_stk0, *g_stk1; static uint32_t g_stk_lo, g_stk_n, g_sys_lo, g_sys_n; static uint8_t *g_sys0, *g_sys1;
static uint8_t g_dead0[DEAD], g_dead1[DEAD]; static uint32_t g_ndead;         /* (a worker's stack is committed only down to its limit) */
static uint32_t *g_rw; static uint32_t g_nrw, g_crw; static uint8_t *g_rcopy; static uint32_t g_crcopy;   /* retail's written pages + bytes */
static uint8_t *g_inr;                              /* [1M] page is in g_rw */
static int g_throws; static volatile DWORD g_port_t0; static volatile uint32_t g_retail_ms; static const char *g_abort_why; static char g_abort_buf[420];
static uint64_t g_t_total, g_tstart; static uint32_t g_ncompared, g_exc_left; static double g_us_per_tsc;

static uint32_t *teb_err(void) { return (uint32_t *)((uint8_t *)NtCurrentTeb() + 0x34); }
static uint32_t *teb_seh(void) { return (uint32_t *)NtCurrentTeb(); }
static uint32_t teb_base(void) { return ((uint32_t *)NtCurrentTeb())[1]; }          /* of the stack of the fiber that runs: its top, */
static uint32_t teb_limit(void) { return ((uint32_t *)NtCurrentTeb())[2]; }         /* and how far down it is committed */
static void resume(const regs_t *r, uint32_t eip, const uint8_t *fx) { g_shx_r = *r; g_shx_r.eip = eip; memcpy(g_shx_fr, fx, 108); }
static void set_phase(uint32_t p) { g_shx_phase = p; g_shx_active_esp = p ? g_cx[g_ncx - 1].esp : 0xffffffffu; }
static void next_due(prow_t *r)
{
    if ((uint32_t)(r->compared + r->skipped) >= g_shx_cap) { r->countdown = 0; return; }      /* 0: dec → -1 .. never due again */
    if ((uint32_t)(r->compared + r->skipped) >= g_shx_first) r->gap *= 2;
    r->countdown = r->gap;
}
static void given_up(prow_t *r, const char *why)
{
    if (!*why) { r->countdown = 1; return; }           /* only a restart (r->dev) */     r->skipped++; r->skip_why = why; next_due(r);
}
static void account(prow_t *r)
{
    uint64_t d = tsc() - g_tstart;
    g_t_total += d; r->us += (uint32_t)((double)d * g_us_per_tsc);
}
static void drop_lazy(void) { if (g_lazy & L_HEAP) { rh_heap_meta_free(g_l0.heap); g_l0.heap = NULL; } g_lazy = 0; }
static void pend_clear(void) { for (uint32_t i = 0; i < g_npl; i++) g_pend[g_pl[i]] = 0; g_npl = 0; }
static void pend_apply(const uint32_t *l, uint32_t n)      /* give back for real what retail's run gave back and did not take again */
{
    for (uint32_t i = 0; i < n; i++) { uint32_t a = l[i] << 12; VirtualFree((void *)(uintptr_t)a, PG, MEM_DECOMMIT); rh_shx_decommitted(a, a + PG); rh_snap_decommitted(a, a + PG); }
}

/* an effect that cannot be taken back, in retail's run: the compare ends, retail goes on */
static void cancel(const char *why)
{
    if (g_shx_phase != 1) return;
    ctx_t *c = &g_cx[g_ncx - 1];
    c->why = why;
    if (*why) c->row->skip_why = why;                 /* (counted at its return, which a call like the main loop's never makes) */
    drop_lazy();
    set_phase(0);
    if (!*why) c->row->countdown = 1;
    static uint32_t live[1024]; uint32_t n = 0;
    for (uint32_t i = 0; i < g_npl; i++) if (g_pend[g_pl[i]] == 1 && n < 1024) live[n++] = g_pl[i];
    pend_clear();
    pend_apply(live, n);
    account(c->row);
}

void __cdecl shx_enter(void)
{
    prow_t *r = &g_prow[g_shx_s.eip];
    uint32_t esp = g_shx_s.esp;
    if (g_shx_phase && esp > g_shx_active_esp) {     /* the stack was unwound past the live compare */
        g_exc_left++;
        if (g_shx_phase == 2) rh_fatal("rh_shx: %s: the port's run was left by an exception", g_cx[g_ncx - 1].row->name);
        cancel("retail left the call by an exception");
        given_up(g_cx[g_ncx - 1].row, "retail left the call by an exception");
        g_ncx--;
    }
    while (g_ncx && g_cx[g_ncx - 1].esp <= esp && !g_shx_phase) g_ncx--;        /* contexts left without a return */
    if (!g_shx_phase) {                              /* a worker (rh_thread.c) lies below retail's main stack, and leaves no context open: worker_leaves() */
        int w = rh_in_fiber() && teb_base() < RH_MAIN_STACK_LO && esp < teb_base() && esp >= teb_limit();
        int s = !w && esp >= SYS_LO && esp < SHX_LO;                           /* a DLL's DllMain: called by LoadLibrary, on rh_scrub.c's system stack */
        g_slo = w ? teb_limit() : s ? SYS_LO : 0x58800000u; g_shi = w ? teb_base() : s ? SHX_LO : RH_MAIN_STACK_HI;
    }
    if (g_shx_phase || rh_in_shadow() || esp < GSTK_LO || esp >= GSTK_HI || g_ncx == MAXCTX || GSTK_HI - esp > STK_MAX) {
        r->countdown = 1;                            /* nested, or on the system stack: retail, due again next time */
        if (!g_shx_phase && !r->skip_why) {          /* (nested is not a reason: `verify` runs those again by themselves) */
            static char b[80]; snprintf(b, sizeof b, "called at esp %08x, not on the main stack (%s, f%u)", esp, rh_in_fiber() ? "a worker" : "no worker", g_frame);
            r->skip_why = g_ncx == MAXCTX ? "too many open calls" : esp < GSTK_LO || esp >= GSTK_HI ? b : "deep in the stack or inside a hand hook's shadow";
            r->skipped++;
        }
        resume(&g_shx_s, r->va, g_shx_fs);
        return;
    }
    g_tstart = tsc();
    if (!r->first_frame) r->first_frame = g_frame + 1;
    sync(r->dev);
    g_in = g_shx_s; memcpy(g_fin, g_shx_fs, 108);
    g_teb_err = *teb_err(); g_seh = *teb_seh(); rh_clock_save(g_clk0); rh_scrub_state_save(g_scr0);
    ctx_t *c = &g_cx[g_ncx++];
    c->row = r; c->esp = esp; c->ret = *(uint32_t *)(uintptr_t)esp; c->why = NULL;
    *(uint32_t *)(uintptr_t)esp = (uint32_t)(uintptr_t)shx_label;
    g_stk_lo = esp; g_stk_n = GSTK_HI - esp;
    memcpy(g_stk0, (void *)(uintptr_t)esp, g_stk_n);
    g_sys_n = 0;
    if (g_scr0[0] && g_shi != SHX_LO) {                                  /* called back from inside an external call: its frames on the system stack */
        g_sys_lo = g_scr0[2]; g_sys_n = 0x58700000u - g_sys_lo;
        if (g_sys_n > STK_MAX) g_sys_n = STK_MAX;
        memcpy(g_sys0, (void *)(uintptr_t)g_sys_lo, g_sys_n);
    }
    g_ndead = DEAD;
    if (rh_in_fiber() && esp - teb_limit() < DEAD) g_ndead = esp - teb_limit();
    memcpy(g_dead0, (void *)(uintptr_t)(esp - g_ndead), g_ndead);
    g_throws = 0; g_lazy = 0; g_npl = 0;
    set_phase(1);
    resume(&g_in, r->va, g_fin);
}

static uint32_t g_ndiff, g_nresid, g_nunset; static char g_why[600]; static int g_wlen;
static void note(const char *fmt, ...)
{
    g_ndiff++;
    if (g_wlen > (int)sizeof g_why - 80 || g_ndiff > 6) return;
    va_list ap; va_start(ap, fmt); g_wlen += vsnprintf(g_why + g_wlen, sizeof g_why - (size_t)g_wlen, fmt, ap); va_end(ap);
}
static int in_stk(uint32_t v) { return (v >= RH_MAIN_STACK_LO && v < RH_MAIN_STACK_HI) || (v >= GSTK_LO && v < GSTK_HI); }
/* the bytes of this dword (a mask) that retail stores without having set them: rhs.py's Dump.unset_bytes, is_string and is_view_z, which name the
 * instructions; a rule belongs into both.  Neighbours are read from retail's copy of the block compared, else from memory */
static uint32_t g_ub_va, g_ub_len; static const uint8_t *g_ub;
static uint32_t ub_word(uint32_t a)
{
    if (a - g_ub_va < g_ub_len) return *(const uint32_t *)(g_ub + (a - g_ub_va));
    MEMORY_BASIC_INFORMATION mi;
    if (a & 3 || !VirtualQuery((void *)(uintptr_t)a, &mi, sizeof mi) || mi.State != MEM_COMMIT || mi.Protect & (PAGE_NOACCESS | PAGE_GUARD)) return 0;
    return *(const volatile uint32_t *)(uintptr_t)a;
}
static uint32_t ub_byte(uint32_t a) { return ub_word(a & ~3u) >> 8 * (a & 3) & 0xffu; }
static int ub_view(uint32_t a) { uint32_t v = ub_word(a); return v >= 0x66c000u && v < 0x6b0000u; }          /* a view's vtable */
static int ub_string(uint32_t a)     /* MSVC6's std::string {allocator (1 byte, never set), pointer, length, capacity} */
{
    uint32_t p = ub_word(a + 4), n = ub_word(a + 8), cap = ub_word(a + 12);
    if (!p && !n && !cap) { uint32_t before = ub_word(a - 4); return before == 0x1f || before == 0x3f; }
    return p >= 0x20000000u && p < 0x58000000u && n <= cap && cap < 0x1000000u && !ub_byte(p + n);
}
static int ub_wish(uint32_t a)       /* a town side's record in a save buffer (0x6335a0): the state of a wish the Prince does not have, quirk #120 */
{
    if (ub_byte(a - 1) != 0xff) return 0;
    for (uint32_t k = 0; k < 4; k++) {
        uint32_t rec = a - 10 - 2 * k, town = ub_byte(rec + 4), ok = town < 40;
        for (uint32_t i = 0; i < 4 && ok; i++) { uint32_t g = ub_byte(rec + 9 + 2 * i), s = ub_byte(rec + 10 + 2 * i); ok = g == 0xff || (g < 24 && s <= 3); }
        if (ok && (ub_byte(rec + 24) == town + 1 || (town && ub_byte(rec - 16) == town - 1))) return 1;
    }
    return 0;
}
static uint32_t unset_bytes(uint32_t a)
{
    if (ub_view(a - 0x1c) || ub_word(a - 0xf4) == 0x66e950u || ub_view(a - 0x34)) return 15;                  /* z of a view's position / size */
    if (ub_word(a - 0x5bc) == 0x66bdd0u || ub_word(a - 0x5cc) == 0x66bdd0u) return 2;                         /* a dialog's options */
    if (a == 0x6dd528u) return 3;                                                                             /* the ini cache's std::map */
    if (a >= 0x6defb0u && a < 0x6defb0u + 16 * 0x2c && (a - 0x6defb0u) % 0x2c == 0x20) return 1;              /* expedition towns: a std::list */
    if (ub_word(a - 0x15bc) == 0x6797e8u) return 1;                                                           /* the guild window: a std::vector */
    uint32_t side = a - ub_word(0x6df270u), m = 0;
    if (side < 24 * 0x1024u && side % 0x1024u == 0x1014) {                                                    /* the state of a wish without a good */
        for (int i = 0; i < 4; i++) if (ub_byte(a - 4 + (uint32_t)i) == 0xff) m |= 1u << i;
        return m;
    }
    if (ub_string(a)) return 1;
    for (uint32_t i = 0; i < 4; i++) if (ub_wish(a + i)) m |= 1u << i;
    return m;
}
static int unset_only(uint32_t a, uint32_t retail, uint32_t port)
{
    uint32_t m = unset_bytes(a), d = retail ^ port;
    for (int i = 0; i < 4; i++) if (d >> 8 * i & 0xff && !(m >> i & 1)) return 0;
    return 1;
}
static void cmp_block(uint32_t va, const uint8_t *retail, const uint8_t *port, uint32_t len)
{
    if (!memcmp(retail, port, len)) return;
    const uint32_t *a = (const uint32_t *)retail, *b = (const uint32_t *)port;
    g_ub_va = va; g_ub = retail; g_ub_len = len & ~3u;
    for (uint32_t k = 0; k < len / 4; k++) {
        if (a[k] == b[k]) continue;
        if ((in_stk(a[k]) && in_stk(b[k])) || rh_port_unthunk(a[k]) == rh_port_unthunk(b[k]) || rh_state_is_volatile(va + 4 * k)) { g_nresid++; continue; }
        if (!in_stk(va) && unset_only(va + 4 * k, a[k], b[k])) { g_nresid++; g_nunset++; continue; }
        note(" %08x r%08x/p%08x", va + 4 * k, a[k], b[k]);
    }
}
static int fdepth(const uint8_t *fx)                  /* x87 registers in use */
{ uint16_t tw = *(const uint16_t *)(fx + 8); int n = 0; for (int i = 0; i < 8; i++) n += ((tw >> (2 * i)) & 3) != 3; return n; }

/* retail's run ended at our label: keep what it did, roll back, start the port */
static void after_retail(ctx_t *c)
{
    prow_t *r = c->row;
    g_ret = g_shx_s; memcpy(g_fret, g_shx_fs, 108);
    g_teb_err1 = *teb_err(); rh_clock_save(g_clk1);
    memcpy(g_stk1, (void *)(uintptr_t)g_stk_lo, g_stk_n);
    if (g_sys_n) memcpy(g_sys1, (void *)(uintptr_t)g_sys_lo, g_sys_n);
    memcpy(g_dead1, (void *)(uintptr_t)(g_stk_lo - g_ndead), g_ndead);
    watch_read(1);
    int touched = 0;
    if (!r->dev) for (uint32_t k = 0; k < g_nwp && !touched; k++) touched = is_dev(g_wp[k]);
    if (touched) {                                    /* its device pages are stale in the mirror: this result stands, next time they will not be */
        for (uint32_t k = 0; k < g_nwp; k++) mark_written(g_wp[k]);
        cancel("");
        r->dev = 1; r->countdown = 1;
        g_ncx--;
        resume(&g_ret, c->ret, g_fret);
        return;
    }
    if (g_nwp > MAX_WRITTEN) {                        /* too much to keep: retail's result stands, the next sync takes it in */
        for (uint32_t k = 0; k < g_nwp; k++) mark_written(g_wp[k]);
        cancel("writes more than 64 MB");
        given_up(r, "writes more than 64 MB");
        g_ncx--;
        resume(&g_ret, c->ret, g_fret);
        return;
    }
    g_nrw = g_nwp;
    if (g_nrw > g_crw) { g_crw = g_nrw * 2; g_rw = realloc(g_rw, g_crw * 4); }
    if (g_nrw > g_crcopy) { free(g_rcopy); g_crcopy = g_nrw * 2; g_rcopy = malloc((size_t)g_crcopy * PG); }
    memcpy(g_rw, g_wp, g_nrw * 4);
    for (uint32_t k = 0; k < g_nrw; k++) {
        void *p = (void *)(uintptr_t)(g_rw[k] << 12);
        g_inr[g_rw[k]] = 1;
        memcpy(g_rcopy + (size_t)k * PG, p, PG);
        memcpy(p, mir_page(g_rw[k]), PG);
    }
    r->pages += g_nrw;
    MOD_BLOCKS(va, off, len) {
        void *p = (void *)(uintptr_t)va;
        g_mdirty[off / PG] = 0;
        if (memcmp(p, g_mpre + off, len)) { memcpy(g_mret + off, p, len); memcpy(p, g_mpre + off, len); g_mdirty[off / PG] = 1; }
    }
    g_l1.heap = NULL;
    g_l1_have = g_lazy & (L_HEAP | L_HOST | L_MILES);
    lazy_save(&g_l1, g_l1_have);
    lazy_restore(&g_l0, g_lazy);
    g_files1 = (g_lazy & L_FILES) != 0;
    if (g_files1) { rh_handles_shx_keep(); g_l1.hmark = rh_handles_issued(); rh_handle_rewind(g_l0.hmark); rh_handles_filepos_restore((const uint32_t *)g_l0.fpos, g_l0.nfpos); }
    rh_clock_restore(g_clk0); *teb_err() = g_teb_err;
    memcpy((void *)(uintptr_t)g_stk_lo, g_stk0, g_stk_n);
    if (g_sys_n) memcpy((void *)(uintptr_t)g_sys_lo, g_sys0, g_sys_n);
    memcpy((void *)(uintptr_t)(g_stk_lo - g_ndead), g_dead0, g_ndead);
    g_npl1 = 0;
    if (g_npl > g_cpl1) { g_cpl1 = g_npl * 2; g_pl1 = realloc(g_pl1, g_cpl1 * 4); }
    for (uint32_t i = 0; i < g_npl; i++) if (g_pend[g_pl[i]] == 1) g_pl1[g_npl1++] = g_pl[i];
    pend_clear();
    g_abort_why = NULL;
    rh_heap_commit_mark(g_commit1);
    set_phase(2);
    g_retail_ms = (uint32_t)((double)(tsc() - g_tstart) * g_us_per_tsc / 1000.0);
    g_port_t0 = GetTickCount();
    resume(&g_in, (uint32_t)(uintptr_t)r->run, g_fin);
}

static int gone(uint32_t pg)          /* committed by the port's run alone, given back above */
{ uint32_t a = pg << 12; return (a >= g_commit1[0] && a < 0x30000000u && a >= 0x20000000u) || (a >= g_commit1[1] && a < 0x50000000u && a >= 0x30000000u); }

/* the port's run ended (returned, or aborted: g_abort_why): compare, put retail's results in place */
static void after_port(ctx_t *c)
{
    prow_t *r = c->row;
    set_phase(0);
    regs_t p = g_shx_s;
    g_ndiff = g_nresid = 0; g_wlen = 0; g_why[0] = 0;
    uint32_t retd = 0;
    if (g_abort_why) { note(" port run ended early: %s", g_abort_why); r->faults++; }
    else {
        static const uint32_t MASK[] = { 0, 0xffu, 0xffffu, 0xffffffffu, 0xffffffffu, 0 };
        uint32_t m = MASK[r->kind], ra = g_ret.eax & m, pa = p.eax & m;
        if (ra != pa && !(in_stk(ra) && in_stk(pa)) && rh_port_unthunk(ra) != rh_port_unthunk(pa)) { note(" ret r%x/p%x", ra, pa); retd = ra ^ pa; }
        if (r->kind == PR_I64 && g_ret.edx != p.edx) note(" ret.hi r%x/p%x", g_ret.edx, p.edx);
        if (r->kind == PR_F && memcmp(g_fret + 28, g_shx_fs + 28, 10)) {
            long double a = 0, b = 0; memcpy(&a, g_fret + 28, 10); memcpy(&b, g_shx_fs + 28, 10);
            note(" st0 r%.17g/p%.17g", (double)a, (double)b);
        }
        if (g_ret.esp != p.esp) note(" pops r%d/p%d", (int)(g_ret.esp - c->esp - 4), (int)(p.esp - c->esp - 4));
        #define KEEP(x) if (g_ret.x != p.x && !(in_stk(g_ret.x) && in_stk(p.x))) note(" " #x " r%08x/p%08x (callee-saved, was %08x)", g_ret.x, p.x, g_in.x)
        KEEP(ebx); KEEP(esi); KEEP(edi); KEEP(ebp);
        if (r->keep & 1 && g_ret.ecx != p.ecx) note(" ecx r%08x/p%08x (its callers count on it, was %08x)", g_ret.ecx, p.ecx, g_in.ecx);
        if (r->keep & 2 && g_ret.edx != p.edx) note(" edx r%08x/p%08x (its callers count on it, was %08x)", g_ret.edx, p.edx, g_in.edx);
        if (fdepth(g_fret) != fdepth(g_shx_fs)) note(" x87 depth r%d/p%d", fdepth(g_fret), fdepth(g_shx_fs));
        if (*(uint16_t *)g_fret != *(uint16_t *)g_shx_fs) note(" x87 cw r%04x/p%04x", *(uint16_t *)g_fret, *(uint16_t *)g_shx_fs);
        /* the caller's frame: above the arguments (their slots are the callee's to scribble on) */
        uint32_t skip = g_ret.esp - g_stk_lo > 4u + r->args ? g_ret.esp - g_stk_lo : 4u + r->args;
        if (skip < g_stk_n) cmp_block(g_stk_lo + skip, g_stk1 + skip, (uint8_t *)(uintptr_t)(g_stk_lo + skip), g_stk_n - skip);
        if (g_sys_n) cmp_block(g_sys_lo, g_sys1, (uint8_t *)(uintptr_t)g_sys_lo, g_sys_n);
        uint32_t clk[3]; rh_clock_save(clk);
        if (clk[0] != g_clk1[0] || clk[1] != g_clk1[1]) note(" clock r%u/p%u", g_clk1[0], clk[0]);
        if ((g_lazy & L_FILES) && g_l1.nfpos >= 0 && rh_handles_issued() != g_l1.hmark) note(" handles issued r%u/p%u", g_l1.hmark, rh_handles_issued());
        uint32_t np = 0, same = 0;
        for (uint32_t i = 0; i < g_npl; i++) np += g_pend[g_pl[i]] == 1;
        for (uint32_t i = 0; i < g_npl1; i++) same += g_pend[g_pl1[i]] == 1;
        if (np != g_npl1 || same != np) note(" pages given back r%u/p%u", g_npl1, np);
    }
    /* memory: the pages either run wrote (the watch still names retail's and the rollback's: harmless, those are compared anyway) */
    watch_read(r->dev);
    rh_heap_commit_back(g_commit1);                    /* (after the watch is read; pages above are skipped below: gone()) */
    for (uint32_t i = 0; i < g_npl; i++) g_pend[g_pl[i]] = 0;
    for (uint32_t i = 0; i < g_npl1; i++) g_pend[g_pl1[i]] = 3;      /* given back: contents do not matter */
    int cmp = !g_abort_why;
    for (uint32_t k = 0; k < g_nrw; k++) {
        uint32_t pg = g_rw[k]; uint8_t *q = (uint8_t *)(uintptr_t)(pg << 12), *want = g_rcopy + (size_t)k * PG;
        if (cmp && !g_pend[pg]) cmp_block(pg << 12, want, q, PG);
        memcpy(q, want, PG);
        if (!g_mir[pg]) g_mir[pg] = slab();
        memcpy(g_mir[pg], want, PG);
    }
    for (uint32_t k = 0; k < g_nwp; k++) {
        uint32_t pg = g_wp[k]; uint8_t *q = (uint8_t *)(uintptr_t)(pg << 12);
        if (g_inr[pg] || gone(pg)) continue;
        if (cmp && !g_pend[pg]) cmp_block(pg << 12, mir_page(pg), q, PG);
        memcpy(q, mir_page(pg), PG);
    }
    for (uint32_t k = 0; k < g_nrw; k++) g_inr[g_rw[k]] = 0;
    MOD_BLOCKS(va, off, len) {
        void *q = (void *)(uintptr_t)va; const uint8_t *want = g_mdirty[off / PG] ? g_mret + off : g_mpre + off;
        if (!memcmp(q, want, len)) continue;
        if (cmp) cmp_block(va, want, q, len);
        memcpy(q, want, len);
    }
    for (uint32_t i = 0; i < g_npl1; i++) g_pend[g_pl1[i]] = 0;
    g_npl = 0;
    pend_apply(g_pl1, g_npl1); g_npl1 = 0;
    /* retail's results stand */
    uint32_t l1 = g_lazy & (L_HEAP | L_HOST | L_MILES);
    if (g_l1_have != l1) lazy_restore(&g_l0, l1 & ~g_l1_have);          /* only the port touched these: as before the call */
    lazy_restore(&g_l1, g_l1_have);
    if (g_l1.heap) { rh_heap_meta_free(g_l1.heap); g_l1.heap = NULL; }
    if (g_files1) rh_handles_shx_back(g_l0.hmark);
    else if (g_lazy & L_FILES) { rh_handles_shx_drop(g_l0.hmark); rh_handles_filepos_restore((const uint32_t *)g_l0.fpos, g_l0.nfpos); }
    g_files1 = 0;
    drop_lazy();
    rh_clock_restore(g_clk1); *teb_err() = g_teb_err1; *teb_seh() = g_seh; rh_scrub_state_restore(g_scr0);
    memcpy((void *)(uintptr_t)g_stk_lo, g_stk1, g_stk_n);
    if (g_sys_n) memcpy((void *)(uintptr_t)g_sys_lo, g_sys1, g_sys_n);
    memcpy((void *)(uintptr_t)(g_stk_lo - g_ndead), g_dead1, g_ndead);
    r->compared++; g_ncompared++;
    if (g_ndiff) {
        r->diverged++;
        if (retd && g_ndiff == 1) { r->ret_only++; for (int i = 0; i < 4; i++) r->ret_bytes |= (uint32_t)(retd >> 8 * i & 0xff ? 1 << i : 0); }
        if (!r->first) { char b[720]; snprintf(b, sizeof b, "f%u call %ld:%s (%u differ)", g_frame, r->calls, g_why, g_ndiff); r->first = strdup(b); }
    }
    next_due(r);
    uint32_t ret = c->ret;
    g_ncx--;
    account(r);
    resume(&g_ret, ret, g_fret);
}

void __cdecl shx_return(void)
{
    uint32_t esp = g_shx_s.esp;
    int i = 0;
    if (g_shx_phase == 2) { after_port(&g_cx[g_ncx - 1]); return; }
    while (i < g_ncx && g_cx[i].esp >= esp) i++;       /* the outermost call below this ESP; deeper ones were left by an exception */
    if (i == g_ncx) rh_fatal("rh_shx: a return to the shadow label with no call behind it (esp %08x, %d open)", esp, g_ncx);
    if (g_shx_phase && i == g_ncx - 1) { after_retail(&g_cx[i]); return; }
    if (g_shx_phase) { cancel("retail left the call by an exception"); given_up(g_cx[g_ncx - 1].row, "retail left the call by an exception"); g_exc_left++; }
    ctx_t c = g_cx[i];
    g_ncx = i;
    given_up(c.row, c.why ? c.why : "left by an exception");
    resume(&g_shx_s, c.ret, g_shx_fs);
}
void __cdecl shx_aborted(void) { g_shx_s = g_ret; after_port(&g_cx[g_ncx - 1]); }

/* a compare given up on a worker's stack: the worker may yield now, so its call must not stay open among the main thread's: its return address goes
 * back where our label stands */
static void worker_leaves(void)
{
    ctx_t *c = &g_cx[g_ncx - 1];
    uint32_t *at = (uint32_t *)(uintptr_t)c->esp;
    if (!rh_in_fiber() || !g_ncx || *at != (uint32_t)(uintptr_t)shx_label) return;
    *at = c->ret;
    g_ncx--;
    given_up(c->row, c->why ? c->why : "");
}

/* ---- effects ---- */
void rh_shx_effect(const char *what)
{
    if (g_shx_phase == 1) { cancel(what); worker_leaves(); }
    else if (g_shx_phase == 2) {
        snprintf(g_abort_buf, sizeof g_abort_buf, "it reached %s, which retail did not", what);
        g_abort_why = g_abort_buf;
        __asm__ volatile("jmp *%0" : : "r"(shx_abort_entry));
        __builtin_unreachable();
    }
}
/* what an external call may do, by import name */
enum { X_FINAL, X_FREE, X_HEAP, X_HOST, X_MILES, X_FILE, X_SLEEP, X_COM };
static const char *const FREE_NAMES[] = {
    "GetLastError", "SetLastError", "InterlockedIncrement", "InterlockedDecrement", "InterlockedExchange", "MultiByteToWideChar",
    "WideCharToMultiByte", "lstrcpyA", "lstrcpynA", "lstrcatA", "lstrcmpA", "lstrcmpiA", "lstrlenA", "wsprintfA", "wvsprintfA", "MulDiv",
    "GetCurrentThreadId", "GetCurrentThread", "GetCurrentProcess", "GetCurrentProcessId", "GetVersion", "GetVersionExA", "GetProcessVersion",
    "EnterCriticalSection", "LeaveCriticalSection", "InitializeCriticalSection", "DeleteCriticalSection", "TlsGetValue", "GetCPInfo", "GetACP",
    "GetOEMCP", "IsBadReadPtr", "IsBadWritePtr", "IsBadCodePtr", "GetStringTypeA", "GetStringTypeW", "GetStringTypeExA", "LCMapStringA",
    "LCMapStringW", "CompareStringA", "CompareStringW", "GetLocaleInfoA", "GetLocaleInfoW", "GetThreadLocale", "IsValidCodePage", "IsValidLocale",
    "GetUserDefaultLCID", "GetLocalTime", "GetSystemTime", "GetTimeZoneInformation", "FileTimeToSystemTime", "FileTimeToLocalFileTime",
    "SystemTimeToFileTime", "LocalFileTimeToFileTime", "timeGetTime", "GetTickCount", "QueryPerformanceCounter", "QueryPerformanceFrequency",
    "GetSystemMetrics", "GetKeyState", "GetAsyncKeyState", "GetKeyboardState", "ToAscii", "GetCursorPos", "ScreenToClient", "ClientToScreen",
    "MapWindowPoints", "GetClientRect", "GetWindowRect", "GetWindowLongA", "GetClassLongA", "GetWindowPlacement", "AdjustWindowRectEx",
    "AdjustWindowRect", "SetRect", "SetRectEmpty", "CopyRect", "EqualRect", "InflateRect", "IntersectRect", "IsRectEmpty", "OffsetRect", "PtInRect",
    "SubtractRect", "UnionRect", "CharUpperA", "GetModuleHandleA", "GetModuleFileNameA", "GetProcAddress", "GetFileAttributesA",
    "GetFullPathNameA", "GetCurrentDirectoryA", "GetPrivateProfileStringA", "GetPrivateProfileIntA", "FindResourceA", "LoadResource",
    "LockResource", "SizeofResource", "GetCommandLineA", "GetSysColor", "GetSysColorBrush", "GetDeviceCaps", "GetStockObject", "GetObjectA",
    "IsWindow", "IsIconic", "IsWindowVisible", "IsWindowEnabled", "GetActiveWindow", "GetFocus", "GetForegroundWindow", "GetParent", "GetWindow",
    "GetTopWindow", "GetLastActivePopup", "GetDesktopWindow", "GetDlgItem", "GetDlgCtrlID", "GetCapture", "GetPropA", "GetClassNameA",
    "GetClassInfoA", "GetWindowTextA", "GetWindowTextLengthA", "GetMessagePos", "GetMessageTime", "GetMenu", "GetSubMenu", "GetMenuItemCount",
    "GetMenuItemID", "GetMenuState", "GetLogicalDriveStringsA", "GetDriveTypeA", "GetVolumeInformationA", "PathMatchSpecA", "GlobalLock",
    "GlobalUnlock", "GlobalFlags", "GlobalSize", "GlobalHandle", "HeapSize", "HeapValidate", "GetProcessHeap", "GetEnvironmentVariableA",
    "GetEnvironmentStrings", "GetEnvironmentStringsW", "FreeEnvironmentStringsA", "FreeEnvironmentStringsW", "GetStartupInfoA", "GetStdHandle",
    "SetHandleCount", "SetErrorMode", "SetUnhandledExceptionFilter", "RaiseException", "RtlUnwind", "UnhandledExceptionFilter", "SetCursor",
    "LoadCursorA", "LoadIconA", "LoadStringA", "SystemParametersInfoA", "FindWindowA", "EnumDisplaySettingsA", "FormatMessageA",
    "InitCommonControls", "GetMenuCheckMarkDimensions", "GetThreadPriority", "GetExitCodeThread", "timeBeginPeriod", "timeEndPeriod", NULL };
static const char *const HEAP_NAMES[] = { "HeapAlloc", "HeapFree", "HeapReAlloc", "HeapCreate", "HeapDestroy", "VirtualAlloc", "VirtualFree",
    "GlobalAlloc", "GlobalFree", "GlobalReAlloc", "LocalAlloc", "LocalFree", "LocalReAlloc", NULL };
static const char *const HOST_NAMES[] = { "SetCursorPos", "RegOpenKeyA", "RegOpenKeyExA", "RegCreateKeyA", "RegCreateKeyExA", "RegCloseKey",
    "RegSetValueExA", "RegSetValueA", "RegQueryValueExA", "RegQueryValueA", "RegDeleteValueA", "RegDeleteKeyA", "RegEnumKeyA", "RegEnumKeyExA",
    "RegisterWindowMessageA", NULL };
static const char *const FILE_NAMES[] = { "CreateFileA", "ReadFile", "SetFilePointer", "CloseHandle", "GetFileSize", "GetFileType", "GetFileTime",
    "CreateFileMappingA", NULL };
static int in_list(const char *n, const char *const *l) { for (; *l; l++) if (!strcmp(*l, n)) return 1; return 0; }
static struct { const char *name; uint8_t cls; } *g_x; static int g_nx, g_cx_x;
int rh_shx_import(const char *name)      /* rh_scrub.c, once per target: → the index its stub passes, -1 = needs no stub */
{
    if (!rh_port_wants_shadow()) return -1;
    int c = !strncmp(name, "_AIL_", 5) || !strncmp(name, "AIL_", 4) ? X_MILES : !strcmp(name, "COM") ? X_COM : !strcmp(name, "Sleep") ? X_SLEEP :
            in_list(name, FREE_NAMES) ? X_FREE : in_list(name, HEAP_NAMES) ? X_HEAP : in_list(name, HOST_NAMES) ? X_HOST :
            in_list(name, FILE_NAMES) ? X_FILE : X_FINAL;
    if (c == X_FREE) return -1;
    if (g_nx == g_cx_x) { g_cx_x = g_cx_x ? g_cx_x * 2 : 1024; g_x = realloc(g_x, (size_t)g_cx_x * sizeof *g_x); }
    g_x[g_nx].name = strdup(name); g_x[g_nx].cls = (uint8_t)c;
    return g_nx++;
}
void __cdecl rh_shx_extern(int i, const uint32_t *arg)        /* phase != 0: retail or the port is about to make this external call */
{
    const char *n = g_x[i].name;
    switch (g_x[i].cls) {
    case X_HEAP: lazy_need(L_HEAP); return;
    case X_HOST: lazy_need(L_HOST); return;
    case X_COM:
        if (O.headless && !g_cx[g_ncx - 1].row->dev) {      /* not known to: start over at its next call, device memory mirrored */
            if (g_shx_phase == 1) { g_cx[g_ncx - 1].row->dev = 1; cancel(""); worker_leaves(); return; }
            rh_shx_effect("a device call");
        }
        if (O.headless) lazy_need(L_HOST); else rh_shx_effect("a device call (not --headless)"); return;
    case X_MILES: lazy_need(L_HEAP | L_HOST | L_MILES | L_FILES); return;
    case X_SLEEP: if (rh_thread_busy()) rh_shx_effect("Sleep with a worker thread alive"); return;
    case X_FILE:
        if (!strcmp(n, "CreateFileA") && (arg[1] & (GENERIC_WRITE | GENERIC_ALL))) { rh_shx_effect("a file opened for writing"); return; }
        lazy_need(L_FILES);
        if (!strcmp(n, "CloseHandle") && rh_handle_index(arg[0]) < g_l0.hmark) rh_shx_effect("CloseHandle of a handle opened before");
        return;
    default: rh_shx_effect(n);
    }
}

/* ---- the port's run going wrong ---- */
static DWORD g_main_tid; static HANDLE g_main_thread;
static int ours(uint32_t eip)        /* code whose fault is the call's own: the port, retail's modules, or nowhere at all */
{
    rh_mod_t *m = rh_mod_by_addr(eip);
    if (m) return 1;
    if (rh_port_in_code(eip)) return 1;
    MEMORY_BASIC_INFORMATION mi;
    return !VirtualQuery((void *)(uintptr_t)eip, &mi, sizeof mi) || mi.Type != MEM_IMAGE;
}
/* a fault inside a system DLL: IsBadReadPtr & co. and the lstr functions fault on purpose and catch it; anything else there
 * is the port's bad pointer (memmove in a file read ..) and would end the process */
static int probing(const CONTEXT *c)
{
    static const char *const N[] = { "IsBadReadPtr", "IsBadWritePtr", "IsBadCodePtr", "IsBadStringPtrA", "lstrlenA", "lstrcpyA", "lstrcpynA", "lstrcatA" };
    static uint32_t fn[16]; static int n;
    if (!n)
        for (int k = 0; k < 2; k++)
            for (size_t i = 0; i < sizeof N / sizeof *N; i++) {
                HMODULE m = GetModuleHandleA(k ? "kernelbase.dll" : "kernel32.dll");
                fn[n++] = m ? (uint32_t)(uintptr_t)GetProcAddress(m, N[i]) : 0;
            }
    for (int i = 0; i < n; i++) {
        if (!fn[i]) continue;
        if (c->Eip - fn[i] < 0x100) return 1;
        for (uint32_t q = c->Esp & ~3u; q < (c->Esp & ~3u) + 256 && q < GSTK_HI; q += 4) if (*(uint32_t *)(uintptr_t)q - fn[i] < 0x100) return 1;
    }
    return 0;
}
static LONG CALLBACK shx_veh(EXCEPTION_POINTERS *e)
{
    if (!g_shx_phase || GetCurrentThreadId() != g_main_tid) return EXCEPTION_CONTINUE_SEARCH;
    DWORD x = e->ExceptionRecord->ExceptionCode; CONTEXT *c = e->ContextRecord;
    int cxx = x == 0xE06D7363u;
    if (!cxx && x != EXCEPTION_ACCESS_VIOLATION && x != EXCEPTION_ILLEGAL_INSTRUCTION && x != EXCEPTION_PRIV_INSTRUCTION &&
        x != EXCEPTION_INT_DIVIDE_BY_ZERO && x != EXCEPTION_INT_OVERFLOW && x != EXCEPTION_STACK_OVERFLOW) return EXCEPTION_CONTINUE_SEARCH;
    if (!cxx && !ours(c->Eip) && (g_shx_phase == 1 || c->Esp < GSTK_BASE || c->Esp >= GSTK_HI || probing(c))) return EXCEPTION_CONTINUE_SEARCH;
    if (g_shx_phase == 1) { g_throws++; return EXCEPTION_CONTINUE_SEARCH; }
    if (g_throws) return EXCEPTION_CONTINUE_SEARCH;                    /* retail's run threw too: the game handles it */
    if (cxx) snprintf(g_abort_buf, sizeof g_abort_buf, "a C++ throw, retail had none");
    else snprintf(g_abort_buf, sizeof g_abort_buf, "fault %08lx at %08lx (%s) %s %08lx", (unsigned long)x, c->Eip, rh_port_near(c->Eip),
                  x == EXCEPTION_ACCESS_VIOLATION ? (e->ExceptionRecord->ExceptionInformation[0] ? "writing" : "reading") : "",
                  x == EXCEPTION_ACCESS_VIOLATION ? (unsigned long)e->ExceptionRecord->ExceptionInformation[1] : 0ul);
    int o = (int)strlen(g_abort_buf), n = 0;           /* who called: the first code addresses on the stack */
    for (uint32_t q = c->Esp & ~3u; q < c->Esp + 1024 && q < GSTK_HI && q >= GSTK_BASE && n < 5 && o < (int)sizeof g_abort_buf - 40; q += 4) {
        uint32_t v = *(uint32_t *)(uintptr_t)q; rh_mod_t *m = rh_mod_by_addr(v);
        if ((m && v >= m->text_lo && v < m->text_hi) || rh_port_in_code(v)) o += snprintf(g_abort_buf + o, sizeof g_abort_buf - (size_t)o, "%s%s", n++ ? " < " : " from ", m && !m->is_exe ? m->name : rh_port_near(v));
        if (m && !m->is_exe && v >= m->text_lo && v < m->text_hi) o += snprintf(g_abort_buf + o, sizeof g_abort_buf - (size_t)o, "+%x", v - m->base);
    }
    g_abort_why = g_abort_buf;
    c->Eip = (DWORD)(uintptr_t)shx_abort_entry; c->Esp = SHX_TOP;
    return EXCEPTION_CONTINUE_EXECUTION;
}
/* rhost.c's watchdog thread, twice a second */
void rh_shx_watch(void)
{
    if (g_shx_phase != 2) return;
    DWORD lim = g_retail_ms * 20 > HANG_MS ? g_retail_ms * 20 : HANG_MS, t0 = g_port_t0;
    if (GetTickCount() - t0 < lim) return;
    if (SuspendThread(g_main_thread) == (DWORD)-1) return;
    CONTEXT c; c.ContextFlags = CONTEXT_FULL;
    if (GetThreadContext(g_main_thread, &c) && g_shx_phase == 2 && g_port_t0 == t0 && !(c.Esp >= SHX_LO && c.Esp <= SHX_TOP) &&
        (rh_mod_by_addr(c.Eip) || rh_port_in_code(c.Eip))) {
        static char b[160];
        snprintf(b, sizeof b, "no return after %lu ms (retail took %u), at %08lx (%s)", (unsigned long)(GetTickCount() - t0), g_retail_ms, c.Eip, rh_port_near(c.Eip));
        g_abort_why = b;
        c.Eip = (DWORD)(uintptr_t)shx_abort_entry; c.Esp = SHX_TOP;
        SetThreadContext(g_main_thread, &c);
    }
    ResumeThread(g_main_thread);
}

void rh_shx_main_thread(void)        /* called on it: the stall report wants a handle in every run, shadow or not */
{
    if (!g_main_thread) DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &g_main_thread, 0, FALSE, DUPLICATE_SAME_ACCESS);
}
void rh_shx_stalled(void)            /* the watchdog gives up: where is everybody? */
{
    if (!g_main_thread) return;
    CONTEXT c; memset(&c, 0, sizeof c); c.ContextFlags = CONTEXT_FULL;
    SuspendThread(g_main_thread); GetThreadContext(g_main_thread, &c);
    rh_log("STALL: shadow phase %u (%s), %d calls open, eip=%08lx (%s) esp=%08lx eax=%08lx ecx=%08lx\n", g_shx_phase,
           g_ncx ? g_cx[g_ncx - 1].row->name : "-", g_ncx, c.Eip, rh_port_near(c.Eip), c.Esp, c.Eax, c.Ecx);
    char b[600]; int o = 0; b[0] = 0;
    for (uint32_t a = c.Esp & ~3u; a < GSTK_HI && a >= RH_MAIN_STACK_LO + 0x10000u && a < c.Esp + 4096 && o < 500; a += 4) {
        uint32_t v = *(uint32_t *)(uintptr_t)a;
        if (v >= RT_TEXT_LO && v < RT_TEXT_LO + RT_TEXT_SZ) o += snprintf(b + o, sizeof b - (size_t)o, " %08x@%08x", v, a);
    }
    if (o) rh_log("STALL: code addresses on its stack:%s\n", b);
    for (uint32_t a = c.Esp & ~3u, n = 0; a < GSTK_HI && a >= RH_MAIN_STACK_LO && n < 14; a += 4) {      /* the port's callers, innermost first */
        uint32_t v = *(uint32_t *)(uintptr_t)a;
        if (rh_port_in_code(v)) { rh_log("STALL: on its stack: %s\n", rh_port_near(v)); n++; }
    }
    ResumeThread(g_main_thread);
    long *c0 = malloc((size_t)g_nprow * sizeof *c0);
    for (int i = 0; i < g_nprow; i++) c0[i] = g_prow[i].calls;
    for (int k = 0; k < 12; k++) {                    /* moving, or in a loop? */
        Sleep(50);
        SuspendThread(g_main_thread); GetThreadContext(g_main_thread, &c); ResumeThread(g_main_thread);
        rh_log("STALL: +%d ms eip=%08lx (%s) esp=%08lx\n", 50 * (k + 1), c.Eip, rh_port_near(c.Eip), c.Esp);
    }
    for (int n = 0; n < 8; n++) {
        int m = 0;
        for (int i = 0; i < g_nprow; i++) if (g_prow[i].calls - c0[i] > g_prow[m].calls - c0[m]) m = i;
        if (g_prow[m].calls == c0[m]) break;
        rh_log("STALL: %ld calls of %s in that time\n", g_prow[m].calls - c0[m], g_prow[m].name);
        c0[m] = g_prow[m].calls;
    }
    SuspendThread(g_main_thread);
    for (int i = 0; i < g_ncx && i < 12; i++) rh_log("STALL: open call %d: %s esp=%08x ret=%08x %s\n", i, g_cx[i].row->name, g_cx[i].esp, g_cx[i].ret, g_cx[i].why ? g_cx[i].why : "");
}
uint32_t rh_shx_progress(void) { return g_nsyncs + g_ncompared; }       /* the stall watchdog: compares are progress */
void rh_shx_init(void)
{
    if (O.no_arena || O.no_scrub) rh_fatal("--port shadow needs the arena and the scrub");
    g_mir = VirtualAlloc(NULL, (1u << 20) * sizeof *g_mir, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    g_pend = VirtualAlloc(NULL, 1u << 20, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    g_inr = VirtualAlloc(NULL, 1u << 20, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    g_ww = VirtualAlloc(NULL, WWN * sizeof *g_ww, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    g_stale = VirtualAlloc(NULL, 1u << 20, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    if (!g_stale || !g_mir || !g_pend || !g_inr || !g_ww) rh_fatal("rh_shx: tables");
    g_stk0 = malloc(STK_MAX); g_stk1 = malloc(STK_MAX); g_sys0 = malloc(STK_MAX); g_sys1 = malloc(STK_MAX);
    g_main_tid = GetCurrentThreadId();
    rh_shx_main_thread();
    AddVectoredExceptionHandler(1, shx_veh);
    LARGE_INTEGER f, a, b; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&a);
    uint64_t t0 = tsc(); Sleep(20); QueryPerformanceCounter(&b);
    g_us_per_tsc = (double)(b.QuadPart - a.QuadPart) * 1e6 / (double)f.QuadPart / (double)(tsc() - t0);
}
void rh_shx_report(void)
{
    if (!g_mir) return;
    double k = g_us_per_tsc / 1000.0;
    uint32_t arena = 0; for (int i = 0; i < g_nregions; i++) arena += g_regions[i][1] - g_regions[i][0];
    rh_log("shadow: %u compares in %.0f ms (%.3f ms each: %.3f reading the write watch, %.3f syncing the mirror); %u syncs, %.0f pages each; "
           "watched %u MB, modules %u KB; %u calls left by an exception\n", g_ncompared, (double)g_t_total * k,
           g_ncompared ? (double)g_t_total * k / g_ncompared : 0, g_ncompared ? (double)g_t_watch * k / g_ncompared : 0,
           g_nsyncs ? (double)g_t_sync * k / g_nsyncs : 0, g_nsyncs, g_nsyncs ? (double)g_n_sync / g_nsyncs : 0, arena >> 20, g_mtot >> 10, g_exc_left);
}
