/* rh_port.c — thousands of port functions against retail, no wrapper per function (`--port SPEC`, or <rundir>\port.txt).
 *
 * The rows are src/p3's (build/rhost/port_rows_all.inc, from src/p3/ **rows.inc): PORT_ROW(va, sym, argbytes, kind) for
 * callee-pops functions, PORT_ROW_C for cdecl, PORT_ROW_TEST for the self-test (only by name, never part of `all`).
 * A port function has retail's own calling convention, so its VA can jump to it with nothing in between.
 *
 * SPEC = tokens separated by commas / white space: MODE:SEL, SEL (the mode given last), !SEL (leave out).
 *   MODE  replace | shadow | shadow@N[/CAP] (sampling: compare the first N calls of each function, then at doubling
 *         gaps, CAP compares in all; default 8/40)
 *   !SEL leaves rows out whatever their mode, !shadow:SEL / !replace:SEL only those in that mode.
 *   SEL   all | a name | a VA | A-B (a VA range, hex) | @FILE (one SEL per line, # comments)
 *         self (shadow only): every function of funcs.txt below VA_LIB "ported" by retail's own body — the test of the
 *         shadow itself: a divergence is state it does not roll back, never a wrong port
 *
 * REPLACE  a 5-byte jmp over retail's entry → the row's stub (counts the call, jumps to the port). Whatever reaches the VA
 *          gets the port: call sites, tail jumps, vtables, stored pointers, port code (whose references to engine functions
 *          are all retail's VAs: tools/port/link_syms.py). Functions of 1-4 bytes: the jmp runs into the padding behind
 *          them, checked; where another function follows at once, the references are redirected instead (as for a shadow).
 * SHADOW   retail's entry stays whole. The references are redirected to the row's thunk: E8 / E9 rel32 in .text, the VA as
 *          an immediate (push / mov / cmp), dwords in .rdata / .data. The thunk costs three instructions while the function is
 *          not due; when it is, rh_shx.c compares retail and port on the same state. Port code's own calls go to retail.
 *
 * VAs rhost took over (OWNED) are refused, but for main_loop_body, whose port runs inside the coroutine. */
#include "rhost.h"
#include "rh_port.h"

#define PORT_ROW(va, sym, n, k)      extern void rhp_##sym(void);
#define PORT_ROW_C(va, sym, n, k)    extern void rhp_##sym(void);
#define PORT_ROW_TEST(va, sym, n, k) extern void rhp_##sym(void);
#include "port_rows_all.inc"
#undef PORT_ROW
#undef PORT_ROW_C
#undef PORT_ROW_TEST
static prow_t ROWS[] = {
#define PORT_ROW(va, sym, n, k)      { va, rhp_##sym, #sym, n, k, 0, 0 },
#define PORT_ROW_C(va, sym, n, k)    { va, rhp_##sym, #sym, n, k, 1, 0 },
#define PORT_ROW_TEST(va, sym, n, k) { va, rhp_##sym, #sym, n, k, 0, 1 },
#include "port_rows_all.inc"
    { 0 },
};
prow_t *g_prow = ROWS;
int g_nprow = sizeof ROWS / sizeof *ROWS - 1;
uint32_t g_shx_first = 8, g_shx_cap = 40;

#define VA_LOOP_BODY 0x004b8a40u
#define VA_LIB 0x00630000u           /* the static MFC / CRT tail starts here */
static const struct { uint32_t lo, hi; const char *what; } OWNED[] = {
    { 0x004bb460u, 0x004bb466u, "the present (frame boundary)" },
    { 0x00639bf6u, 0x00639c03u, "srand (the pinned seed)" },
    { 0x00640586u, 0x0064088fu, "___sbh_alloc_block (uninit-fix)" },
    { 0x0064ee50u, 0x0064ef40u, "CMapPtrToPtr's hash (mfc-hash-fix)" },
};

/* ---- function names and sizes: funcs.txt in the run dir or the batch dir above it, "va size name" (rhost.py writes it from the IDA export) ---- */
typedef struct { uint32_t va, size; char *name; } func_t;
static func_t *g_fn; static int g_nfn = -1;
static int fn_cmp(const void *a, const void *b) { uint32_t x = ((const func_t *)a)->va, y = ((const func_t *)b)->va; return x < y ? -1 : x > y; }
int rh_func_count(void)
{
    if (g_nfn >= 0) return g_nfn;
    g_nfn = 0;
    char p[MAX_PATH]; snprintf(p, sizeof p, "%s\\funcs.txt", O.rundir);
    FILE *f = fopen(p, "r");
    if (!f) { snprintf(p, sizeof p, "%s\\..\\funcs.txt", O.rundir); f = fopen(p, "r"); }     /* one per batch */
    if (!f) return 0;
    int cap = 8192; g_fn = malloc(cap * sizeof *g_fn);
    char line[256], nm[128]; unsigned va, sz;
    while (fgets(line, sizeof line, f)) {
        nm[0] = 0;
        if (sscanf(line, "%x %u %127s", &va, &sz, nm) < 2) continue;
        if (g_nfn == cap) { cap *= 2; g_fn = realloc(g_fn, cap * sizeof *g_fn); }
        g_fn[g_nfn].va = va; g_fn[g_nfn].size = sz; g_fn[g_nfn++].name = strdup(nm);
    }
    fclose(f);
    qsort(g_fn, (size_t)g_nfn, sizeof *g_fn, fn_cmp);
    return g_nfn;
}
int rh_func_at(int i, uint32_t *va, uint32_t *size, const char **name)
{
    if (i < 0 || i >= rh_func_count()) return 0;
    *va = g_fn[i].va; *size = g_fn[i].size; if (name) *name = g_fn[i].name;
    return 1;
}
static int fn_le(uint32_t va)     /* the last function starting at or below va, -1 = none */
{
    int lo = 0, hi = rh_func_count() - 1, r = -1;
    while (lo <= hi) { int m = (lo + hi) / 2; if (g_fn[m].va <= va) { r = m; lo = m + 1; } else hi = m - 1; }
    return r;
}
const char *rh_func_name(uint32_t va, uint32_t *start)
{
    int i = fn_le(va);
    if (i < 0 || va - g_fn[i].va >= (g_fn[i].size ? g_fn[i].size : 1)) { if (start) *start = 0; return "?"; }
    if (start) *start = g_fn[i].va;
    return g_fn[i].name;
}

static uint32_t g_host_lo, g_host_hi;
int rh_port_in_code(uint32_t eip)
{
    if (!g_host_hi) {
        uint8_t *b = (uint8_t *)GetModuleHandleA(NULL);
        IMAGE_NT_HEADERS32 *nt = (void *)(b + ((IMAGE_DOS_HEADER *)b)->e_lfanew);
        IMAGE_SECTION_HEADER *s = IMAGE_FIRST_SECTION(nt);
        for (int i = 0; i < nt->FileHeader.NumberOfSections; i++)
            if (!memcmp(s[i].Name, ".text", 6)) { g_host_lo = (uint32_t)(uintptr_t)b + s[i].VirtualAddress; g_host_hi = g_host_lo + s[i].Misc.VirtualSize; }
    }
    return eip >= g_host_lo && eip < g_host_hi;
}
/* "name+off" of the port function an address in rhost.exe lies in (the nearest row below it), or of a retail one */
const char *rh_port_near(uint32_t eip)
{
    static char b[160]; uint32_t start;
    if (rh_port_in_code(eip)) {
        const prow_t *best = NULL;
        for (int i = 0; i < g_nprow; i++) if ((uint32_t)(uintptr_t)g_prow[i].fn <= eip && (!best || g_prow[i].fn > best->fn)) best = &g_prow[i];
        if (!best) return "rhost code";
        snprintf(b, sizeof b, "port %s+%x", best->name, eip - (uint32_t)(uintptr_t)best->fn);
    } else {
        const char *n = rh_func_name(eip, &start);
        snprintf(b, sizeof b, "%s %s+%x", start ? "retail" : "no function", n, start ? eip - start : 0);
    }
    return b;
}

/* ---- the spec ---- */
static char *g_spec;
static char *read_all(const char *p)
{
    FILE *f = fopen(p, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    char *b = malloc((size_t)n + 1); n = (long)fread(b, 1, (size_t)n, f); b[n] = 0;
    fclose(f);
    return b;
}
static void spec_load(void)
{
    static int done;
    if (done) return;
    done = 1;
    char p[MAX_PATH]; snprintf(p, sizeof p, "%s\\port.txt", O.rundir);
    g_spec = O.port ? strdup(O.port) : read_all(p);
}
int rh_port_wants_shadow(void) { spec_load(); return g_spec && strstr(g_spec, "shadow") != NULL; }   /* before rh_heap_init: MEM_WRITE_WATCH */
int rh_port_active(void) { spec_load(); return g_spec && g_spec[strspn(g_spec, ", \t\r\n")]; }

static int row_cmp(const void *a, const void *b)
{ const prow_t *x = a, *y = b; return x->va != y->va ? (x->va < y->va ? -1 : 1) : x->is_test - y->is_test; }
static long select_rows(const char *sel, int mode, int depth);
static long select_file(const char *path, int mode, int depth)
{
    char p[MAX_PATH];
    if (strchr(path, ':') || path[0] == '\\' || path[0] == '/') snprintf(p, sizeof p, "%s", path);
    else snprintf(p, sizeof p, "%s\\%s", O.rundir, path);
    char *b = depth < 4 ? read_all(p) : NULL;
    if (!b) rh_fatal("--port: cannot read %s", p);
    long n = 0;
    for (char *l = b; l && *l; ) {
        char *e = strchr(l, '\n'); if (e) *e = 0;
        char tok[128];
        if (sscanf(l, "%127s", tok) == 1 && tok[0] != '#') n += select_rows(tok, mode, depth + 1);
        l = e ? e + 1 : NULL;
    }
    free(b);
    return n;
}
static int g_only = -1;           /* an exclusion for one mode only */
static void set_mode(prow_t *r, int mode) { if (mode != PM_OFF || g_only < 0 || r->mode == g_only) r->mode = (uint8_t)mode; }
static long select_rows(const char *sel, int mode, int depth)
{
    long n = 0;
    if (!strcmp(sel, "self")) { for (int i = 0; i < g_nprow; i++) if (g_prow[i].is_test == 2) { set_mode(&g_prow[i], mode); n++; } return n; }
    if (sel[0] == '@') return select_file(sel + 1, mode, depth);
    if (!strcmp(sel, "all")) {
        for (int i = 0; i < g_nprow; i++) if (!g_prow[i].is_test) { set_mode(&g_prow[i], mode); n++; }
        return n;
    }
    for (int i = 0; i < g_nprow; i++) if (!strcmp(g_prow[i].name, sel)) { set_mode(&g_prow[i], mode); return 1; }
    char *e; uint32_t a = strtoul(sel, &e, 16), b = a;
    if (*e == '-') b = strtoul(e + 1, &e, 16);
    if (*e || a < RT_IMG_LO) {
        if (mode == PM_OFF) return 0;                       /* an exclusion of something not ported yet */
        rh_fatal("--port: no row named %s (%d rows)", sel, g_nprow);
    }
    for (int i = 0; i < g_nprow; i++) if ((!g_prow[i].is_test || (g_prow[i].is_test == 2 && mode == PM_OFF)) && g_prow[i].va >= a && g_prow[i].va <= b) { set_mode(&g_prow[i], mode); n++; }
    return n;
}

/* ---- stubs and thunks: 64 bytes per row at a fixed address ---- */
#define PT_LO 0x5b6d0000u          /* no round number: pixels like 0x5a000000 must not read as a thunk (rh_port_unthunk) */
#define PT_EACH 64u
static uint8_t *g_pt; static uint32_t g_pt_hi;
extern volatile uint32_t g_shx_phase, g_shx_active_esp;
void rh_shx_slow(void);
static uint8_t *e32(uint8_t *p, uint32_t v) { *(uint32_t *)p = v; return p + 4; }
static uint8_t *ejmp(uint8_t *p, uint8_t op, uint32_t to) { *p++ = op; return e32(p, to - ((uint32_t)(uintptr_t)p + 4)); }
static uint8_t *stub_at(int i)
{
    if (!g_pt) {
        g_pt_hi = PT_LO + (((uint32_t)g_nprow * PT_EACH + 0xffffu) & ~0xffffu);
        g_pt = VirtualAlloc((void *)(uintptr_t)PT_LO, g_pt_hi - PT_LO, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
        if (g_pt != (uint8_t *)(uintptr_t)PT_LO) rh_fatal("rh_port: cannot map the stubs at %08x", PT_LO);
        memset(g_pt, 0xCC, g_pt_hi - PT_LO);
    }
    return g_pt + (uint32_t)i * PT_EACH;
}
int rh_port_stub_in(uint32_t v) { return v >= PT_LO && v < g_pt_hi; }
uint32_t rh_port_unthunk(uint32_t v)
{
    uint32_t i = (v - PT_LO) / PT_EACH;
    return g_pt && v >= PT_LO && i < (uint32_t)g_nprow && v % PT_EACH == 0 && g_prow[i].mode == PM_SHADOW ? g_prow[i].va : v;
}
static void *replace_stub(int i)
{
    uint8_t *s = stub_at(i), *p = s;
    *p++ = 0xFF; *p++ = 0x05; p = e32(p, (uint32_t)(uintptr_t)&g_prow[i].calls);          /* inc [calls] */
    ejmp(p, 0xE9, (uint32_t)(uintptr_t)g_prow[i].fn);
    return s;
}
static void *shadow_thunk(int i)
{
    prow_t *r = &g_prow[i];
    uint8_t *s = stub_at(i), *p = s, *q;
    *p++ = 0xFF; *p++ = 0x05; p = e32(p, (uint32_t)(uintptr_t)&r->calls);                   /* inc [calls] */
    *p++ = 0xFF; *p++ = 0x0D; p = e32(p, (uint32_t)(uintptr_t)&r->countdown);               /* dec [countdown] */
    *p++ = 0x74; q = p++;                                                                   /* jz due */
    p = ejmp(p, 0xE9, r->va);                                                               /* jmp retail */
    *q = (uint8_t)(p - (q + 1));
    *p++ = 0x83; *p++ = 0x3D; p = e32(p, (uint32_t)(uintptr_t)&g_shx_phase); *p++ = 0;      /* due: cmp [phase],0 */
    *p++ = 0x74; q = p++;                                                                   /* je slow */
    *p++ = 0x3B; *p++ = 0x25; p = e32(p, (uint32_t)(uintptr_t)&g_shx_active_esp);           /* cmp esp,[active esp] */
    *p++ = 0x77; uint8_t *q2 = p++;                                                         /* ja slow: that compare was left by an exception */
    *p++ = 0xFF; *p++ = 0x05; p = e32(p, (uint32_t)(uintptr_t)&r->countdown);               /* inc [countdown]: due again next time */
    p = ejmp(p, 0xE9, r->va);                                                               /* nested: retail */
    *q = (uint8_t)(p - (q + 1)); *q2 = (uint8_t)(p - (q2 + 1));
    *p++ = 0x68; p = e32(p, (uint32_t)i);                                                   /* slow: push row */
    p = ejmp(p, 0xE9, (uint32_t)(uintptr_t)rh_shx_slow);
    if ((uint32_t)(p - s) > PT_EACH) rh_fatal("rh_port: a thunk is %u bytes", (unsigned)(p - s));
    return s;
}

/* ---- redirected references (one pass over the exe for all rows) ---- */
static uint16_t *g_refmap;      /* [.text byte] → row + 1 of the functions whose references move */
static uint32_t *g_refto; static uint32_t *g_nref;
static int ref_row(uint32_t v) { return v - RT_TEXT_LO < RT_TEXT_SZ ? (int)g_refmap[v - RT_TEXT_LO] - 1 : -1; }
/* where instructions start (<batch>\insn.bin, one bit per .text byte, from the IDA listing). Without it an E8 inside another
 * instruction can look like a call (`shr eax,8` + what follows: 0x4f7c22 spelled a call of 0x573530): so a shadow needs it */
static uint8_t *g_insn;
static int insn(const uint8_t *p) { uint32_t o = (uint32_t)(uintptr_t)p - RT_TEXT_LO; return g_insn[o >> 3] >> (o & 7) & 1; }
static void insn_load(void)
{
    char p[MAX_PATH]; FILE *f = NULL;
    for (int i = 0; i < 2 && !f; i++) { snprintf(p, sizeof p, i ? "%s\\..\\insn.bin" : "%s\\insn.bin", O.rundir); f = fopen(p, "rb"); }
    if (!f) rh_fatal("--port: redirecting references needs insn.bin (rhost.py writes it from the IDA export)");
    g_insn = calloc(1, RT_TEXT_SZ / 8 + 1);
    size_t n = fread(g_insn, 1, RT_TEXT_SZ / 8 + 1, f);
    fclose(f);
    if (n < RT_TEXT_SZ / 8) rh_fatal("--port: %s is short (%u bytes)", p, (unsigned)n);
}
static int imm_opcode(const uint8_t *p, const uint8_t *lo)     /* p = an imm32: is it an operand of push / mov / cmp? */
{
    #define AT(k) (p - (k) >= lo && insn(p - (k)))
    if (AT(1) && (p[-1] == 0x68 || (p[-1] >= 0xB8 && p[-1] <= 0xBF))) return 1;                 /* push imm32; mov r,imm32 */
    if (AT(2) && p[-2] == 0xC7 && p[-1] < 8 && p[-1] != 4 && p[-1] != 5) return 1;              /* mov [r],imm32 */
    if (AT(3) && p[-3] == 0xC7 && ((p[-2] >= 0x40 && p[-2] < 0x48 && p[-2] != 0x44) || p[-2] == 0x04)) return 1;   /* [r+d8]; [sib] */
    if (AT(4) && p[-4] == 0xC7 && p[-3] == 0x44) return 1;                                      /* [sib+d8] */
    if (AT(6) && p[-6] == 0xC7 && (p[-5] == 0x05 || (p[-5] >= 0x80 && p[-5] < 0x88 && p[-5] != 0x84))) return 1;    /* [d32]; [r+d32] */
    if (AT(7) && p[-7] == 0xC7 && p[-6] == 0x84) return 1;                                      /* [sib+d32] */
    /* cmp x,imm32: a stored pointer (redirected) is compared with it (0x48850b, 0x494de4) */
    if (AT(1) && p[-1] == 0x3D) return 1;                                                             /* eax */
    if (AT(2) && p[-2] == 0x81 && (p[-1] >= 0xF8 || (p[-1] >= 0x38 && p[-1] < 0x40 && p[-1] != 0x3C && p[-1] != 0x3D))) return 1;   /* r; [r] */
    if (AT(3) && p[-3] == 0x81 && p[-2] >= 0x78 && p[-2] < 0x80 && p[-2] != 0x7C) return 1;           /* [r+d8] */
    if (AT(6) && p[-6] == 0x81 && (p[-5] == 0x3D || (p[-5] >= 0xB8 && p[-5] < 0xC0 && p[-5] != 0xBC))) return 1;           /* [d32]; [r+d32] */
    return 0;
}
static int in_text(uint32_t v) { return v >= RT_TEXT_LO && v < RT_TEXT_LO + RT_TEXT_SZ; }
static void redirect_refs(void)
{
    long nc = 0, ni = 0, nd = 0, odd = 0;
    if (!g_insn) insn_load();
    uint8_t *lo = (uint8_t *)(uintptr_t)RT_TEXT_LO, *hi = lo + RT_TEXT_SZ - 5;
    for (uint8_t *p = lo; p < hi; p++) {
        int r;
        if ((*p == 0xE8 || *p == 0xE9) && insn(p)) {
            uint32_t nx = (uint32_t)(uintptr_t)p + 5;
            r = ref_row(nx + *(uint32_t *)(p + 1));
            if (r >= 0) { *(uint32_t *)(p + 1) = g_refto[r] - nx; g_nref[r]++; nc++; p += 4; continue; }
        }
        r = ref_row(*(uint32_t *)p);
        /* 0x474a00 as an immediate is a game date, never the 1-byte function there: `cmp eax,474A00h` / `add eax,474A00h` at
         * 0x543518 clamp the start date, `mov edi,474A00h` at 0x4e4b24 (redirected: a new game simulated without end) */
        if (r >= 0 && g_prow[r].va != 0x474a00u && imm_opcode(p, lo)) { *(uint32_t *)p = g_refto[r]; g_nref[r]++; ni++; p += 3; }
    }
    IMAGE_NT_HEADERS32 *nt = (void *)(RT_IMG_LO + ((IMAGE_DOS_HEADER *)(uintptr_t)RT_IMG_LO)->e_lfanew);
    IMAGE_SECTION_HEADER *s = IMAGE_FIRST_SECTION(nt);
    for (int i = 0; i < nt->FileHeader.NumberOfSections; i++) {
        if (memcmp(s[i].Name, ".rdata", 6) && memcmp(s[i].Name, ".data", 5)) continue;
        uint32_t *a = (uint32_t *)(uintptr_t)(RT_IMG_LO + s[i].VirtualAddress), *e = a + s[i].Misc.VirtualSize / 4;
        for (uint32_t *p = a; p < e; p++) {
            int r = ref_row(*p);
            if (r < 0) continue;
            /* a number can spell a VA. Three printable characters + NUL (a string's tail): a neighbour must be a code
             * pointer (a table). A lone dword: only for a 16-aligned entry (0x672d7c, a table of 16-bit numbers 003b 005a,
             * read as the listing's bogus function 0x5a003b: another rng) */
            const uint8_t *c = (const uint8_t *)p;
            if (g_prow[r].va & 15) {
                int code = 0;
                for (int k = -2; k <= 2; k++) if (k && p + k >= a && p + k < e) code |= in_text(p[k]) || rh_port_stub_in(p[k]);
                if (!code) { odd++; continue; }
            }
            if (c[0] >= 0x20 && c[0] < 0x7f && c[1] >= 0x20 && c[1] < 0x7f && c[2] >= 0x20 && c[2] < 0x7f &&
                !((p > a && (in_text(p[-1]) || rh_port_stub_in(p[-1]))) || (p + 1 < e && in_text(p[1])))) { odd++; continue; }
            *p = g_refto[r]; g_nref[r]++; nd++;
        }
    }
    rh_log("port: references redirected: %ld calls / jumps, %ld immediates, %ld table entries (%ld dwords left alone: numbers or strings)\n", nc, ni, nd, odd);
}

static int cmp_row_va(uint32_t va, int from) { (void)from; int lo = 0, hi = g_nprow - 1; while (lo < hi) { int m = (lo + hi) / 2; if (g_prow[m].va < va) lo = m + 1; else hi = m; } return lo; }
prow_t *rh_port_row_of(uint32_t va)
{
    for (int i = g_nprow ? cmp_row_va(va, 0) : 0; i < g_nprow && g_prow[i].va == va; i++) if (g_prow[i].mode) return &g_prow[i];
    return NULL;
}
/* may a 5-byte jmp go over the entry? No other function, and nothing but padding, in the bytes behind a short one */
static int entry_fits(uint32_t va)
{
    int k = fn_le(va);
    uint32_t size = k >= 0 && g_fn[k].va == va ? g_fn[k].size : 0;
    const uint8_t *b = (const uint8_t *)(uintptr_t)va;
    if (!size) size = b[0] == 0xC3 ? 1 : b[0] == 0xC2 ? 3 : 5;          /* no funcs.txt: only the bare returns are known */
    if (size >= 5) return 1;
    for (uint32_t i = size; i < 5; i++) if (b[i] != 0x90 && b[i] != 0xCC) return 0;
    return !(k >= 0 && k + 1 < g_nfn && g_fn[k + 1].va < va + 5);
}

void rh_port_install(void)
{
    if (!rh_port_active()) return;
    const char *sf = strstr(g_spec, "self");
    if (sf && (sf == g_spec || strchr(":, \t\r\n!", sf[-1])) && (!sf[4] || strchr(", \t\r\n", sf[4]))) {
        prow_t *t = calloc((size_t)(g_nprow + rh_func_count()), sizeof *t);
        memcpy(t, ROWS, (size_t)g_nprow * sizeof *t);
        for (int i = 0; i < rh_func_count(); i++) {
            if (g_fn[i].va >= VA_LIB) break;
            prow_t *r = &t[g_nprow++];
            r->va = g_fn[i].va; r->fn = (void (*)(void))(uintptr_t)r->va; r->name = g_fn[i].name; r->kind = PR_I32; r->is_test = 2;
        }
        g_prow = t;
    }
    qsort(g_prow, (size_t)g_nprow, sizeof *g_prow, row_cmp);
    int mode = PM_REPLACE;
    char *spec = strdup(g_spec), *save = NULL;
    for (int pass = 0; pass < 2; pass++) {           /* the exclusions last, wherever they stand */
        strcpy(spec, g_spec);
        for (char *t = strtok_r(spec, ", \t\r\n", &save); t; t = strtok_r(NULL, ", \t\r\n", &save)) {
            int not = *t == '!';
            if (not) t++;
            char *c = strchr(t, ':');
            g_only = -1;
            if (c && not) { *c = 0; g_only = !strcmp(t, "shadow") ? PM_SHADOW : PM_REPLACE; t = c + 1; }
            else if (c && c - t > 1) {
                *c = 0;
                if (!strcmp(t, "replace")) mode = PM_REPLACE;
                else if (!strncmp(t, "shadow", 6) && (!t[6] || t[6] == '@')) {
                    mode = PM_SHADOW;
                    if (t[6]) { g_shx_first = strtoul(t + 7, &t, 10); if (*t == '/') g_shx_cap = strtoul(t + 1, NULL, 10); else if (g_shx_cap < g_shx_first) g_shx_cap = g_shx_first; }
                } else rh_fatal("--port: unknown mode %s", t);
                t = c + 1;
            }
            if (not == pass) select_rows(t, not ? PM_OFF : mode, 0);
        }
    }
    free(spec);
    int nrep = 0, nsh = 0, nref = 0;
    g_refto = calloc((size_t)g_nprow, 4); g_nref = calloc((size_t)g_nprow, 4);
    for (int i = 0; i < g_nprow; i++) {
        prow_t *r = &g_prow[i];
        if (!r->mode) continue;
        const char *no = NULL;
        if (!in_text(r->va)) no = "outside the exe's code";
        for (size_t k = 0; k < sizeof OWNED / sizeof *OWNED; k++) if (r->va >= OWNED[k].lo && r->va < OWNED[k].hi) no = OWNED[k].what;
        if (r->va == VA_LOOP_BODY && r->mode == PM_SHADOW) no = "main_loop_body: every call presents";
        if (i && g_prow[i - 1].va == r->va && g_prow[i - 1].mode) {      /* a test row asked for by name beats the real one */
            if (g_prow[i - 1].mode == PM_REPLACE && entry_fits(r->va) && g_prow[i - 1].va != VA_LOOP_BODY) nrep--;
            else if (g_refto[i - 1]) { nref--; g_refto[i - 1] = 0; }
            g_prow[i - 1].mode = PM_OFF;
        }
        const char *hand = rh_hook_claims(r->va, r->mode == PM_REPLACE ? "replace" : "shadow");
        if (hand) no = hand;
        if (no) { rh_log("port: %s %08x not installed: %s\n", r->name, r->va, no); r->mode = PM_OFF; r->refused = 1; continue; }
        if (r->mode == PM_REPLACE) {
            if (r->va == VA_LOOP_BODY) rh_loop_set_body(replace_stub(i));
            else if (entry_fits(r->va)) rh_entry_jmp(r->va, replace_stub(i), 5);
            else { g_refto[i] = (uint32_t)(uintptr_t)replace_stub(i); nref++;
                   rh_log("port: %s %08x is too short for an entry patch: its references are redirected (port code still reaches retail's)\n", r->name, r->va); }
            nrep++;
        } else {
            if (!g_insn) insn_load();
            if (!insn((const uint8_t *)(uintptr_t)r->va)) { rh_log("port: %s %08x not installed: no instruction starts there in the listing\n", r->name, r->va); r->mode = PM_OFF; r->refused = 1; continue; }
            r->gap = 1; r->countdown = g_shx_cap ? 1 : 0;
            g_refto[i] = (uint32_t)(uintptr_t)shadow_thunk(i); nref++; nsh++;
        }
    }
    if (nref) {
        g_refmap = calloc(RT_TEXT_SZ, sizeof *g_refmap);
        for (int i = 0; i < g_nprow; i++) if (g_refto[i]) g_refmap[g_prow[i].va - RT_TEXT_LO] = (uint16_t)(i + 1);
        redirect_refs();
        int none = 0;
        for (int i = 0; i < g_nprow; i++) if (g_refto[i] && !g_nref[i]) none++;
        if (none) rh_log("port: %d shadowed functions have no reference in the exe: they cannot be reached\n", none);
        free(g_refmap); g_refmap = NULL;
    }
    if (nsh) rh_shx_init();
    rh_log("port: %d rows; replace %d, shadow %d (compares: the first %u calls, then doubling gaps, %u in all)\n",
           g_nprow, nrep, nsh, g_shx_first, g_shx_cap);
}

/* <rundir>\ports.txt: every active row; the log: totals + the rows that diverged, as hook-result lines */
void rh_port_report(void)
{
    static const char *const M[] = { "off", "shadow", "replace" };
    if (!rh_port_active()) return;
    char p[MAX_PATH]; snprintf(p, sizeof p, "%s\\ports.txt", O.rundir);
    FILE *f = fopen(p, "w");
    long n = 0, reached = 0, calls = 0, cmpd = 0, div = 0, divrows = 0, us = 0;
    if (f) fprintf(f, "va\tname\tmode\tcalls\tcompared\tdiverged\tskipped\tus\tpages\tskip_why\tfirst\n");
    for (int i = 0; i < g_nprow; i++) {
        prow_t *r = &g_prow[i];
        if (!r->mode && !r->refused) continue;
        n++; reached += r->calls > 0; calls += r->calls; cmpd += r->compared; div += r->diverged; divrows += r->diverged > 0; us += (long)r->us;
        if (f) fprintf(f, "%08x\t%s\t%s\t%ld\t%ld\t%ld\t%ld\t%u\t%u\t%s\t%s\n", r->va, r->name, r->refused ? "refused" : M[r->mode], r->calls,
                       r->compared, r->diverged, r->skipped, r->us, r->pages, r->skip_why ? r->skip_why : "", r->first ? r->first : "");
        if (r->diverged && divrows <= 60)
            rh_log("hook-result %s mode=%s calls=%ld diverged=%ld skipped=%ld compared=%ld va=%08x first: %s\n", r->name, M[r->mode],
                   r->calls, r->diverged, r->skipped, r->compared, r->va, r->first ? r->first : "");
    }
    if (f) fclose(f);
    rh_log("port-total rows=%ld reached=%ld calls=%ld compared=%ld diverged=%ld in %ld row(s), compare time %ld ms\n",
           n, reached, calls, cmpd, div, divrows, us / 1000);
    rh_shx_report();
}
