/* rh_sa.c — the standalone skeleton (docs/plans/mass-port.md; after DioramaEngine's rh_sa.c).
 *
 * --standalone         the exe's code sections are filled with INT3 once rhost is set up; what stays executable there is the
 *                      5-byte jmp of each replaced row (rh_port.c) and of the present. Reaching anything else ends the run
 *                      with "STANDALONE-HIT reached retail code at VA (function)", who called it, and the frame. .rdata /
 *                      .data lose their execute right. NOT sealed yet, and logged so: the game DLLs' own code (SGL, Archiver,
 *                      AIM, VTO, SchnellTransfer): their ports come later.
 * --standalone-survey  the worklist in one pass: a hybrid run where every function of funcs.txt (the exe, the SGL, Archiver, AIM, VTO) that no row replaces traps
 *                      (INT3): counted with its kind of caller, single-stepped, armed again, until --survey-cap entries
 *                      (default 200). → <rundir>\survey.txt. A diagnostic run, not a parity one: the traps' exception frames
 *                      land below ESP on the game's stack. */
#include "rhost.h"
#include "rh_port.h"

static int in_text(uint32_t v) { return v >= RT_TEXT_LO && v < RT_TEXT_LO + RT_TEXT_SZ; }
enum { K_RETAIL, K_PORT, K_DLL, K_OTHER };
static const char *const KN[] = { "retail", "port", "game DLL", "rhost / system" };
static int caller_kind(uint32_t ret)
{
    if (in_text(ret)) return K_RETAIL;
    if (rh_port_in_code(ret)) return K_PORT;
    rh_mod_t *m = rh_mod_by_addr(ret);
    return m && !m->wrapper ? K_DLL : K_OTHER;
}

/* ---- --standalone ---- */
static LONG CALLBACK sa_veh(EXCEPTION_POINTERS *e)
{
    uint32_t at = (uint32_t)(uintptr_t)e->ExceptionRecord->ExceptionAddress, x = e->ExceptionRecord->ExceptionCode;
    rh_mod_t *m = rh_mod_by_addr(at);
    if (x == EXCEPTION_BREAKPOINT && m && !m->wrapper) {
        prow_t *r = rh_port_row_of(at);
        if (r && r->mode == PM_REPLACE && r->run) {        /* too short for a jmp (another function follows at once): the trap leads to the port */
            if (!r->calls++) rh_log("STANDALONE trap entry: %08x (%s)\n", at, r->name);
            e->ContextRecord->Eip = (uint32_t)(uintptr_t)r->run;
            return EXCEPTION_CONTINUE_EXECUTION;
        }
        uint32_t start, ret = *(uint32_t *)(uintptr_t)e->ContextRecord->Esp;
        const char *fn = rh_func_name(at, &start);
        rh_log("STANDALONE-HIT reached retail code at %08x (%s%s) [esp]=%08x caller=%s (%s) frame=%u\n", at, fn,
               start && start != at ? ", inside it" : "", ret, KN[caller_kind(ret)], rh_port_near(ret), g_frame);
        rh_fatal("standalone: %08x (%s) is not ported", at, fn);
    }
    return EXCEPTION_CONTINUE_SEARCH;
}
/* --standalone-all: the game DLLs' code too — INT3 but for their rows' jmps (at every map; a DLL whose CRT is not ported ends the
 * run in its DllMain). ASSEG and the like (writable code sections) count as code. */
static int g_sealed;
/* --sa-keep VA,VA,A-B,..: retail code that stays (a function: up to the next one, its jump tables included). What passes with a list
 * proves the list complete: every other byte of code is INT3. The ranges rhost took over (OWNED) stay too. */
typedef struct { uint32_t lo, hi; } kr_t;
static kr_t g_keep[1024]; static int g_nkeep = -1;
static void keep_load(void)
{
    uint32_t lo, hi;
    if (g_nkeep >= 0) return;
    g_nkeep = 0;
    while (g_nkeep < 1000 && rh_port_owned(g_nkeep, &lo, &hi)) g_keep[g_nkeep++] = (kr_t){ lo, hi };
    int own = g_nkeep, nf = rh_func_count();
    for (const char *p = O.sa_keep; p && *p && g_nkeep < 1024; p++) {
        char *e;
        lo = hi = strtoul(p, &e, 16);
        if (*e == '-') hi = strtoul(e + 1, &e, 16);
        else for (int i = 0; i < nf; i++) {
            uint32_t v, sz; const char *n;
            rh_func_at(i, &v, &sz, &n);
            if (v > lo) { hi = v; break; }
            if (v == lo) hi = lo + sz;
        }
        if (hi > lo) g_keep[g_nkeep++] = (kr_t){ lo, hi }; else rh_fatal("--sa-keep: %08x?", lo);
        p = e;
        if (!*p) break;
    }
    rh_log("STANDALONE: %d ranges of retail code stay: %d that rhost owns, %d named by --sa-keep\n", g_nkeep, own, g_nkeep - own);
}
/* fill [lo, lo+sz) with INT3 but for the kept ranges; returns the bytes kept */
static uint32_t fill(uint32_t lo, uint32_t sz)
{
    uint32_t kept = 0;
    uint8_t *was = malloc(sz);
    memcpy(was, (void *)(uintptr_t)lo, sz);
    memset((void *)(uintptr_t)lo, 0xCC, sz);
    for (int i = 0; i < g_nkeep; i++) {
        uint32_t a = g_keep[i].lo > lo ? g_keep[i].lo : lo, b = g_keep[i].hi < lo + sz ? g_keep[i].hi : lo + sz;
        if (a < b) { memcpy((void *)(uintptr_t)a, was + (a - lo), b - a); kept += b - a; }
    }
    free(was);
    return kept;
}
static void sv_arm(uint32_t lo, uint32_t hi, const char *what);
void rh_sa_on_map(const rh_mod_t *m)
{
    if (O.survey && !m->wrapper) sv_arm(m->base, m->base + m->size, m->name);     /* before the survey is set up: no functions yet */
    if (O.standalone < 2 || m->is_exe || m->wrapper || (!g_sealed && !g_frame && !rh_scrub_thunks())) return;
    int ours = 0;
    for (int k = 0; k < g_nprow && !ours; k++) ours = g_prow[k].va - m->base < m->size;
    if (!ours) { rh_log("STANDALONE not sealed: %s: no module of the port (third-party, or not emitted yet)\n", m->name); return; }
    IMAGE_NT_HEADERS32 *nt = (void *)(uintptr_t)(m->base + ((IMAGE_DOS_HEADER *)(uintptr_t)m->base)->e_lfanew);
    IMAGE_SECTION_HEADER *s = IMAGE_FIRST_SECTION(nt);
    uint32_t code = 0, kept = 0; int rows = 0;
    keep_load();
    for (int i = 0; i < nt->FileHeader.NumberOfSections; i++) {
        if (!(s[i].Characteristics & (IMAGE_SCN_CNT_CODE | IMAGE_SCN_MEM_EXECUTE))) continue;
        uint32_t lo = m->base + s[i].VirtualAddress, sz = s[i].Misc.VirtualSize;
        static uint8_t keep[16384][5]; int n = 0;
        for (int k = 0; k < g_nprow && n < 16384; k++) if (g_prow[k].mode == PM_REPLACE && g_prow[k].va - lo < sz && G8(g_prow[k].va) == 0xE9) memcpy(keep[n++], (void *)(uintptr_t)g_prow[k].va, 5);
        int q = 0; static uint32_t kva[16384];
        for (int k = 0; k < g_nprow && q < n; k++) if (g_prow[k].mode == PM_REPLACE && g_prow[k].va - lo < sz && G8(g_prow[k].va) == 0xE9) kva[q++] = g_prow[k].va;
        kept += fill(lo, sz);
        for (int k = 0; k < n; k++) memcpy((void *)(uintptr_t)kva[k], keep[k], 5);
        code += sz; rows += n;
    }
    rh_log("STANDALONE sealed: %s, %u bytes of code, %d row jmps, %u bytes stay retail's\n", m->name, code, rows, kept);
}
static void seal(void)
{
    static uint8_t keep[16384][6]; static uint32_t kva[16384]; int n = 0;
    for (int i = 0; i < g_nprow && n < 16380; i++)
        if (g_prow[i].mode == PM_REPLACE && G8(g_prow[i].va) == 0xE9) { kva[n] = g_prow[i].va; memcpy(keep[n++], (void *)(uintptr_t)g_prow[i].va, 5); }
    int rows = n;
    g_sealed = 1;
    kva[n] = VA_SWAP_THUNK; memcpy(keep[n++], (void *)(uintptr_t)VA_SWAP_THUNK, 5);
    IMAGE_NT_HEADERS32 *nt = (void *)(RT_IMG_LO + ((IMAGE_DOS_HEADER *)(uintptr_t)RT_IMG_LO)->e_lfanew);
    IMAGE_SECTION_HEADER *s = IMAGE_FIRST_SECTION(nt);
    uint32_t code = 0, kept = 0; DWORD old;
    keep_load();
    for (int i = 0; i < nt->FileHeader.NumberOfSections; i++) {
        void *p = (void *)(uintptr_t)(RT_IMG_LO + s[i].VirtualAddress);
        if (s[i].Characteristics & (IMAGE_SCN_CNT_CODE | IMAGE_SCN_MEM_EXECUTE)) { kept += fill((uint32_t)(uintptr_t)p, s[i].Misc.VirtualSize); code += s[i].Misc.VirtualSize; }
        else VirtualProtect(p, s[i].Misc.VirtualSize, PAGE_READWRITE, &old);
    }
    for (int i = 0; i < n; i++) memcpy((void *)(uintptr_t)kva[i], keep[i], 5);
    uint32_t cc = 0;
    for (uint32_t a = RT_TEXT_LO; a < RT_TEXT_LO + RT_TEXT_SZ; a++) cc += G8(a) == 0xCC;
    AddVectoredExceptionHandler(1, sa_veh);
    rh_log("STANDALONE sealed: %u bytes of code sections, %u are INT3, %d row jmps + the present's, %u bytes stay; the game DLLs' code is %s\n", code, cc, rows, kept,
           O.standalone > 1 ? "sealed as well" : "still retail's (--standalone-all seals it)");
}

/* ---- --standalone-survey ---- */
typedef struct { uint32_t va, size, n, by[4], first, ret; const char *name; uint8_t orig; } sv_t;
static sv_t *g_sv; static int g_nsv, g_rearm = -1; static DWORD g_tid;
static int sv_find(uint32_t va)
{ int lo = 0, hi = g_nsv - 1; while (lo <= hi) { int m = (lo + hi) / 2; if (g_sv[m].va == va) return m; if (g_sv[m].va < va) lo = m + 1; else hi = m - 1; } return -1; }
static LONG CALLBACK sv_veh(EXCEPTION_POINTERS *e)
{
    CONTEXT *c = e->ContextRecord;
    uint32_t x = e->ExceptionRecord->ExceptionCode;
    if (x == EXCEPTION_BREAKPOINT) {
        int i = sv_find((uint32_t)(uintptr_t)e->ExceptionRecord->ExceptionAddress);
        if (i < 0) return EXCEPTION_CONTINUE_SEARCH;
        sv_t *s = &g_sv[i];
        uint32_t ret = *(uint32_t *)(uintptr_t)c->Esp;
        if (!s->n++) { s->first = g_frame; s->ret = ret; }
        s->by[caller_kind(ret)]++;
        G8(s->va) = s->orig;
        c->Eip = s->va;
        if (s->n < O.survey_cap && GetCurrentThreadId() == g_tid) { g_rearm = i; c->EFlags |= 0x100; }
        return EXCEPTION_CONTINUE_EXECUTION;
    }
    if (x == EXCEPTION_SINGLE_STEP && g_rearm >= 0 && GetCurrentThreadId() == g_tid && !(c->Dr6 & 0xf)) {
        G8(g_sv[g_rearm].va) = 0xCC; g_rearm = -1;
        c->EFlags &= ~0x100u;
        return EXCEPTION_CONTINUE_EXECUTION;
    }
    return EXCEPTION_CONTINUE_SEARCH;
}
/* the functions of one module: at the start, and at every later map (the SGL is mapped twice) */
static void sv_arm(uint32_t lo, uint32_t hi, const char *what)
{
    int n = 0;
    for (int i = 0; i < g_nsv; i++) {
        sv_t *s = &g_sv[i];
        if (s->va < lo || s->va >= hi || s->n >= O.survey_cap || G8(s->va) == 0xCC) continue;
        s->orig = G8(s->va); G8(s->va) = 0xCC; n++;
    }
    if (n) rh_log("standalone-survey: %s: %d functions without a port trap, %u entries each at most\n", what, n, O.survey_cap);
}
static void survey_arm(void)
{
    if (!O.survey_cap) O.survey_cap = 200;
    g_tid = GetCurrentThreadId();
    int nf = rh_func_count();
    if (!nf) rh_fatal("--standalone-survey needs funcs.txt in the run or batch dir");
    g_sv = calloc((size_t)nf, sizeof *g_sv);
    for (int i = 0; i < nf; i++) {
        sv_t *s = &g_sv[g_nsv];
        rh_func_at(i, &s->va, &s->size, &s->name);
        prow_t *r = rh_port_row_of(s->va);
        if (!(r && r->mode == PM_REPLACE)) g_nsv++;
    }
    AddVectoredExceptionHandler(1, sv_veh);
    for (int i = 0; i < g_nmods; i++) if (!g_mods[i].unloaded) rh_sa_on_map(&g_mods[i]);
}

void rh_sa_install(void)
{
    if (O.standalone) { seal(); for (int i = 0; i < g_nmods; i++) if (!g_mods[i].unloaded) rh_sa_on_map(&g_mods[i]); }
    else if (O.survey) survey_arm();
}
void rh_sa_report(void)
{
    if (!O.survey || !g_sv) return;
    char p[MAX_PATH]; snprintf(p, sizeof p, "%s\\survey.txt", O.rundir);
    FILE *f = fopen(p, "w"); int hit = 0;
    if (!f) return;
    fprintf(f, "va\tsize\tname\tcalls\tfrom_retail\tfrom_port\tfrom_dll\tfrom_other\tfirst_frame\tfirst_ret\tcapped\n");
    for (int i = 0; i < g_nsv; i++) {
        const sv_t *s = &g_sv[i];
        if (!s->n) continue;
        hit++;
        fprintf(f, "%08x\t%u\t%s\t%u\t%u\t%u\t%u\t%u\t%u\t%08x\t%d\n", s->va, s->size, s->name, s->n, s->by[0], s->by[1], s->by[2], s->by[3], s->first, s->ret, s->n >= O.survey_cap);
    }
    fclose(f);
    rh_log("standalone-survey: %d of %d functions without a port were reached\n", hit, g_nsv);
}
