/* audit.c — every run proves it: <log folder>\standalone_audit.txt says which bytes came from the user's files and that no code did, checked in
 * memory before the first instruction of the port runs in a module.  A failed check ends the run.  Read by tools/standalone/prove_no_retail_code.py. */
#include "product.h"
#include "product_gen.h"

#define WIN 16
static FILE *g_f;
static void out(const char *fmt, ...)
{
    if (!g_f) { char p[MAX_PATH]; snprintf(p, sizeof p, "%s\\standalone_audit.txt", g_logdir); g_f = fopen(p, "w"); if (!g_f) return; }
    va_list a; va_start(a, fmt); vfprintf(g_f, fmt, a); va_end(a);
    fflush(g_f);
}
static uint32_t whash(const uint8_t *p) { uint32_t h = 2166136261u; for (int i = 0; i < WIN; i++) h = (h ^ p[i]) * 16777619u; return h; }
/* too little in it to compare: one byte repeated, or mostly INT3 (the padding between the functions of a debug build, and all of ours) */
static int too_plain(const uint8_t *p)
{
    int same = 1, cc = 0;
    for (int i = 0; i < WIN; i++) { same &= p[i] == p[0]; cc += p[i] == 0xCC; }
    return same || cc > WIN / 2;
}

/* The 16-byte windows of a code section of the FILE that stand anywhere in the module's memory, whatever the section.  The one place where bytes of
 * retail's code are read at all: into a buffer that cannot execute and is wiped. */
static uint32_t windows_present(const mod_t *m, const sec_t *s, uint32_t *compared, uint32_t *in_data)
{
    char p[MAX_PATH]; snprintf(p, sizeof p, "%s\\%s", g_game, m->file);
    FILE *f = fopen(p, "rb");
    uint8_t *t = malloc(s->raw);
    if (!f || !t || fseek(f, (long)s->file_off, SEEK_SET) || fread(t, 1, s->raw, f) != s->raw) stop("%s cannot be read for the audit.", m->file);
    fclose(f);
    enum { BITS = 27 };
    uint8_t *seen = calloc(1, 1u << (BITS - 3));
    if (!seen) stop("Not enough memory for the audit.");
    for (uint32_t i = 0; i + WIN <= s->raw; i++) if (!too_plain(t + i)) { uint32_t h = whash(t + i) >> (32 - BITS); seen[h >> 3] |= (uint8_t)(1 << (h & 7)); ++*compared; }
    uint32_t hits = 0;
    for (int k = 0; k < m->nsec; k++) {
        const uint8_t *q = (const uint8_t *)(uintptr_t)m->sec[k].lo;
        for (uint32_t i = 0; i + WIN <= m->sec[k].size; i++) {
            if (too_plain(q + i)) continue;
            uint32_t h = whash(q + i) >> (32 - BITS);
            if (!(seen[h >> 3] >> (h & 7) & 1)) continue;
            if (!m->sec[k].code && *in_data >= 4) { ++*in_data; continue; }        /* (from here on by hash: only counted) */
            for (uint32_t j = 0; j + WIN <= s->raw; j++)                 /* a hash alone proves nothing */
                if (t[j] == q[i] && !memcmp(t + j, q + i, WIN)) {
                    /* a data section repeats a few constants (masks) that ASSEG holds between its functions: those bytes are the data section's own */
                    if (!m->sec[k].code) { if (!(*in_data)++) out("same constant: %s %08x and the file's %s %08x\n", m->sec[k].name, m->sec[k].lo + i, s->name, s->lo + j); }
                    else if (!hits++) out("identical %s %08x = file code at %08x\n", m->sec[k].name, m->sec[k].lo + i, s->lo + j);
                    break;
                }
        }
    }
    SecureZeroMemory(t, s->raw);
    free(t); free(seen);
    return hits;
}

void audit_module(const mod_t *m)
{
    int bad = 0;
    out("module %s base %08x size %x\n", m->file, m->base, m->size);
    for (int i = 0; i < m->nsec; i++) {
        const sec_t *s = &m->sec[i];
        if (!s->code) { out("range %s %08x+%x file %x+%x copied\n", s->name, s->lo, s->size, s->file_off, s->raw); continue; }
        out("range %s %08x+%x CODE-not-copied\n", s->name, s->lo, s->size);
        const uint8_t *b = (const uint8_t *)(uintptr_t)s->lo;
        uint32_t cc = 0, jump = 0, other = 0;
        for (uint32_t o = 0; o < s->size; ) {
            if (b[o] == 0xCC) { cc++; o++; continue; }
            uint32_t to = 0, n = 0;
            if (b[o] == 0xE9 && o + 5 <= s->size) { to = s->lo + o + 5 + *(const uint32_t *)(b + o + 1); n = 5; }
            else if (b[o] == 0xEB && o + 2 <= s->size) { to = s->lo + o + 2 + (uint32_t)(int8_t)b[o + 1]; n = 2; }
            int ok = 0;
            if (n == 5) ok = to >= g_text_lo && to < g_text_hi;
            else if (n == 2) ok = to - s->lo < s->size && b[to - s->lo] == 0xE9;
            if (!ok) { if (!other++) out("other %08x: %02x\n", s->lo + o, b[o]); o++; continue; }
            jump += n; o += n;
        }
        uint32_t cmp = 0, dat = 0, hits = windows_present(m, s, &cmp, &dat);
        out("code_range %s int3 %u jump_bytes %u other %u\n", s->name, cc, jump, other);
        out("retail_code_windows %s compared %u identical %u (in data sections: %u)\n", s->name, cmp, hits, dat);
        bad += other != 0 || hits != 0;
    }
    if (m == &g_mods[0]) for (int i = 0; g_text_tables[i].size; i++) out("table %08x+%x data inside the code section, copied to %p\n", g_text_tables[i].va, g_text_tables[i].size, (void *)g_text_tables[i].to);
    for (uint32_t a = m->base; a < m->base + m->size; ) {
        MEMORY_BASIC_INFORMATION mi;
        if (!VirtualQuery((void *)(uintptr_t)a, &mi, sizeof mi)) break;
        uint32_t hi = (uint32_t)(uintptr_t)mi.BaseAddress + (uint32_t)mi.RegionSize;
        if (hi > m->base + m->size) hi = m->base + m->size;
        int x = (mi.Protect & 0xf0) != 0, w = (mi.Protect & (PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY)) != 0;
        out("protect %08x..%08x %lx\n", a, hi, mi.Protect);
        if (x && (w || !in_code(a) || !in_code(hi - 0x1000))) { out("executable data %08x..%08x\n", a, hi); bad++; }
        a = hi;
    }
    out("verdict %s %s\n", m->file, bad ? "FAILED" : "OK");
    if (bad) stop("The check that no code of the original game is in memory failed (%s).\nSee standalone_audit.txt.", m->file);
}

/* the whole process: what can execute, and whose it is */
void audit_process(const char *when)
{
    uint32_t own = 0, retail = 0, loaded = 0, loose = 0, rwx = 0, data = 0, me = (uint32_t)(uintptr_t)GetModuleHandleA(NULL);
    MEMORY_BASIC_INFORMATION mi;
    for (uint32_t a = 0x10000; a < 0x7fff0000u && VirtualQuery((void *)(uintptr_t)a, &mi, sizeof mi); a = (uint32_t)(uintptr_t)mi.BaseAddress + (uint32_t)mi.RegionSize) {
        if (mi.State != MEM_COMMIT || !(mi.Protect & 0xf0)) continue;
        uint32_t lo = (uint32_t)(uintptr_t)mi.BaseAddress, n = (uint32_t)mi.RegionSize;
        if (mi.Protect & (PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY)) rwx += n;
        if (mod_by_addr(lo)) { retail += n; if (!in_code(lo)) data += n; }
        else if ((uint32_t)(uintptr_t)mi.AllocationBase == me) own += n;
        else if (mi.Type == MEM_IMAGE) loaded += n;
        else { loose += n; if (n >= 0x1000) out("executable, no module: %08x+%x protect %lx\n", lo, n, mi.Protect); }
    }
    out("process %s: executable: this program %u, retail's code ranges (INT3 + jumps) %u, retail's data %u, system and third-party DLLs %u, no module %u (writable as well: %u)\n",
        when, own, retail, data, loaded, loose, rwx);
}

/* tried, not asked: product.c puts three bytes of its own into a data page and calls them */
void audit_dep(int faults)
{
    out("data pages execute: %s\n", faults ? "no (tried: the call faults)" : "YES on this system: the lists above say what is marked executable, not what could run");
}
