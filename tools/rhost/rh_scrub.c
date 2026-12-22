/* rh_scrub.c — keep system-DLL stack garbage out of retail state.
 *
 * Retail reads uninitialized stack. The sharpest case found (2026-10-23 det gate): MSVC6
 * std::string carries a 1-byte allocator field that is never initialized, and its copy
 * constructor (0x4c0640, the ini cache 0x4be680) copies that byte from stack temporaries — so
 * ~150 heap records held whatever an earlier DirectDraw / user32 call had left on the stack
 * (5 / 6 / 8 across runs).
 *
 * SYSTEM STACK (from OpenSummoners' rh_scrub.c): every external call retail makes on the main
 * thread — through any retail module's IAT, and through every function-pointer table in the GOG
 * wrapper's .rdata (its DirectDraw7 / Direct3D7 COM vtables) — runs on a separate stack
 * [SYS_LO, SYS_TOP) inside the same TEB stack bounds: the thunk copies 16 argument dwords there,
 * calls the target with its return address = post, and post restores retail's ESP + the callee's
 * own pop count (stdcall/cdecl alike) and returns to retail. External code never touches the
 * retail stack [RETAIL_LO, RETAIL_HI), so retail's uninitialized reads only ever see retail's own
 * (deterministic) data.
 * REVERSE THUNKS (new here): retail callbacks the OS calls while on the system stack — window
 * procedures (rh_display.c's filter calls them through rh_scrub_call_retail), MFC's hook procs
 * (wrapped at SetWindowsHookExA) — switch BACK to the retail stack, below the frame that made the
 * outer external call, so game logic in message handlers never runs over system garbage.
 * The IATs are re-scanned at every present: the GOG wrapper splices its own handlers into the
 * exe's user32 imports (at its attach and at SetCooperativeLevel); those get thunked as well.
 * Our host code that runs on the retail stack (the present hook) zeroes below itself
 * (rh_scrub_here). --no-scrub disables everything (raw retail behavior). */
#include "rhost.h"

static volatile uint32_t g_jmp, g_main_tid;
static uint8_t *g_code, *g_post;
static long g_nthunks, g_nrev;
#define CODE_LO 0x5e000000u
#define CODE_SZ 0x400000u
#define STACK_FLOOR 0x58010000u
#define SYS_TOP   0x58700000u
#define RETAIL_LO 0x58800000u       /* retail's own stack [RETAIL_LO, RETAIL_HI) */
#define RETAIL_HI 0x59000000u

static uint8_t *emit32(uint8_t *p, uint32_t v) { *(uint32_t *)p = v; return p + 4; }
/* the thunks' conditional jumps to their direct path are NEAR (jcc rel32): the reverse thunk's body grew past 127
 * bytes with the depth guard, and its rel8 jumps wrapped to 89 bytes BEFORE the thunk (0xC000001D at thunk-0x47
 * whenever a reverse thunk was entered off the system stack, e.g. the wrapper's window procedure at activation) */
static void rel32_to(uint8_t *at, uint8_t *dst) { *(int32_t *)at = (int32_t)(dst - (at + 4)); }

static uint64_t g_scrubbed_pages;
static void __attribute__((noinline, used)) scrub_pages(uint32_t hi, uint32_t floor)
{
    hi &= ~3u;
    int clean = 0;
    while (hi > floor && clean < 2) {
        uint32_t lo = (hi - 1) & ~0xfffu;
        if (lo < floor) lo = floor;
        volatile uint32_t *p = (volatile uint32_t *)(uintptr_t)lo, *e = (volatile uint32_t *)(uintptr_t)hi;
        int dirty = 0;
        for (volatile uint32_t *q = p; q < e; q++) if (*q) { dirty = 1; break; }
        if (dirty) { memset((void *)(uintptr_t)lo, 0, hi - lo); clean = 0; g_scrubbed_pages++; }
        else clean++;
        hi = lo;
    }
}
static volatile uint32_t g_save_esp;
static volatile uint32_t g_depth, g_ret[64], g_resp[64], g_scall[64];
static volatile uint32_t g_systop = SYS_TOP;    /* where the next forward switch puts its frame (lowered inside callbacks) */
volatile uint32_t *const rh_scrub_systop_p = &g_systop;   /* for host code that must run off the retail stack (rh_wscheck.c) */
static volatile uint32_t g_rdepth, g_rret[64], g_rsp[64], g_rcall[64], g_rsys[64], g_rtmp, g_rbase;
static uint8_t *g_rpost;

uint32_t rh_scrub_retail_esp(void) { return g_depth ? g_resp[g_depth - 1] : 0; }

/* post: the external callee returned onto the system stack → back to retail with its pops applied */
static void build_post(void)
{
    uint8_t *p = g_post = g_code;
    *p++ = 0x8B; *p++ = 0x0D; p = emit32(p, (uint32_t)(uintptr_t)&g_depth);     /* mov ecx,[g_depth] */
    *p++ = 0x49;                                                                  /* dec ecx */
    *p++ = 0x89; *p++ = 0x0D; p = emit32(p, (uint32_t)(uintptr_t)&g_depth);     /* mov [g_depth],ecx */
    *p++ = 0x50;                                                                  /* push eax */
    *p++ = 0x89; *p++ = 0xE0;                                                     /* mov eax,esp */
    *p++ = 0x83; *p++ = 0xC0; *p++ = 0x04;                                        /* add eax,4 */
    *p++ = 0x2B; *p++ = 0x04; *p++ = 0x8D; p = emit32(p, (uint32_t)(uintptr_t)g_scall);   /* sub eax,[g_scall+ecx*4] */
    *p++ = 0x03; *p++ = 0x04; *p++ = 0x8D; p = emit32(p, (uint32_t)(uintptr_t)g_resp);    /* add eax,[g_resp+ecx*4] */
    *p++ = 0xA3; p = emit32(p, (uint32_t)(uintptr_t)&g_save_esp);               /* mov [g_save_esp],eax */
    *p++ = 0x8B; *p++ = 0x04; *p++ = 0x8D; p = emit32(p, (uint32_t)(uintptr_t)g_ret);     /* mov eax,[g_ret+ecx*4] */
    *p++ = 0xA3; p = emit32(p, (uint32_t)(uintptr_t)&g_jmp);                    /* mov [g_jmp],eax */
    *p++ = 0x58;                                                                  /* pop eax */
    *p++ = 0x8B; *p++ = 0x25; p = emit32(p, (uint32_t)(uintptr_t)&g_save_esp);  /* mov esp,[g_save_esp] */
    *p++ = 0xFF; *p++ = 0x25; p = emit32(p, (uint32_t)(uintptr_t)&g_jmp);       /* jmp [g_jmp] */
    g_code = (uint8_t *)(((uintptr_t)p + 15) & ~(uintptr_t)15);
}
/* rpost: a retail callback returned onto the retail stack → back to the system caller with its pops applied */
static void build_rpost(void)
{
    uint8_t *p = g_rpost = g_code;
    *p++ = 0x8B; *p++ = 0x0D; p = emit32(p, (uint32_t)(uintptr_t)&g_rdepth);    /* mov ecx,[g_rdepth] */
    *p++ = 0x49;
    *p++ = 0x89; *p++ = 0x0D; p = emit32(p, (uint32_t)(uintptr_t)&g_rdepth);
    *p++ = 0x50;                                                                  /* push eax */
    *p++ = 0x89; *p++ = 0xE0; *p++ = 0x83; *p++ = 0xC0; *p++ = 0x04;              /* eax = esp+4 */
    *p++ = 0x2B; *p++ = 0x04; *p++ = 0x8D; p = emit32(p, (uint32_t)(uintptr_t)g_rcall);   /* eax -= the call esp */
    *p++ = 0x03; *p++ = 0x04; *p++ = 0x8D; p = emit32(p, (uint32_t)(uintptr_t)g_rsp);     /* eax += the system esp */
    *p++ = 0xA3; p = emit32(p, (uint32_t)(uintptr_t)&g_rtmp);
    *p++ = 0x8B; *p++ = 0x04; *p++ = 0x8D; p = emit32(p, (uint32_t)(uintptr_t)g_rsys);    /* systop back */
    *p++ = 0xA3; p = emit32(p, (uint32_t)(uintptr_t)&g_systop);
    *p++ = 0x8B; *p++ = 0x04; *p++ = 0x8D; p = emit32(p, (uint32_t)(uintptr_t)g_rret);
    *p++ = 0xA3; p = emit32(p, (uint32_t)(uintptr_t)&g_jmp);
    *p++ = 0x58;                                                                  /* pop eax */
    *p++ = 0x8B; *p++ = 0x25; p = emit32(p, (uint32_t)(uintptr_t)&g_rtmp);      /* mov esp,[g_rtmp] */
    *p++ = 0xFF; *p++ = 0x25; p = emit32(p, (uint32_t)(uintptr_t)&g_jmp);       /* jmp [g_jmp] */
    g_code = (uint8_t *)(((uintptr_t)p + 15) & ~(uintptr_t)15);
}
static void code_init(void)
{
    if (g_code) return;
    g_code = VirtualAlloc((void *)(uintptr_t)CODE_LO, CODE_SZ, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
    if (g_code != (uint8_t *)(uintptr_t)CODE_LO) rh_fatal("rh_scrub: cannot map thunks at %08x", CODE_LO);
    g_main_tid = GetCurrentThreadId();
    build_post();
    build_rpost();
}
static int is_thunk(uint32_t v) { return v >= CODE_LO && v < CODE_LO + CODE_SZ; }

/* tail shared by both thunks: eax = the new frame (ret slot), its args copied from [esp+20];
 * pop edi/esi/ecx, restore eax, switch esp, jmp target */
/* the depth arrays hold 64 frames: a deeper nesting (an external ↔ retail recursion) used to overwrite the next
 * arrays silently — stop with the cause instead (ecx = the depth about to be used) */
static void __attribute__((noreturn, used, cdecl)) depth_overflow(uint32_t depth, uint32_t rev)
{ rh_fatal("rh_scrub: %s call depth %u exceeds 64 (an external <-> retail recursion?)", rev ? "reverse" : "forward", depth); __builtin_unreachable(); }
static uint8_t *emit_depth_guard(uint8_t *p, int rev)
{
    *p++ = 0x83; *p++ = 0xF9; *p++ = 63;                               /* cmp ecx,63 */
    *p++ = 0x76; *p++ = 9;                                             /* jbe ok: over push, push, call, int3 */
    *p++ = 0x6A; *p++ = (uint8_t)rev;                                  /* push rev */
    *p++ = 0x51;                                                       /* push ecx */
    *p++ = 0xE8; p = emit32(p, (uint32_t)(uintptr_t)depth_overflow - ((uint32_t)(uintptr_t)p + 4));   /* call (no return) */
    *p++ = 0xCC;                                                       /* int3 */
    return p;
}
static uint8_t *emit_switch(uint8_t *p, uint32_t post, uint32_t target)
{
    *p++ = 0x8D; *p++ = 0x74; *p++ = 0x24; *p++ = 0x14;                /* lea esi,[esp+20] */
    *p++ = 0x8D; *p++ = 0x78; *p++ = 0x04;                             /* lea edi,[eax+4] */
    *p++ = 0xB9; p = emit32(p, 16);                                    /* mov ecx,16 */
    *p++ = 0xFC; *p++ = 0xF3; *p++ = 0xA5;                             /* cld; rep movsd */
    *p++ = 0xC7; *p++ = 0x00; p = emit32(p, post);                     /* mov dword [eax],post */
    *p++ = 0x5F; *p++ = 0x5E; *p++ = 0x59;                             /* pop edi/esi/ecx */
    *p++ = 0x87; *p++ = 0x04; *p++ = 0x24;                             /* xchg eax,[esp] */
    *p++ = 0x5C;                                                       /* pop esp */
    *p++ = 0xE9; p = emit32(p, target - ((uint32_t)(uintptr_t)p + 4));
    return p;
}

/* forward: retail stack → system stack (below g_systop); one thunk per target */
static struct { uint32_t target; void *thunk; } g_fmap[16384]; static int g_nfmap;
static void *thunk_new(uint32_t target);
/* a shadow run (rh_shx.c): what an external function with an effect is reached through — on the system stack already, so
 * the thunks' own bytes and addresses stay as in any run. [cmp [phase],0; je go; pushad; lea eax,[esp+36]; push eax; push i;
 * call rh_shx_extern; add esp,8; popad; go: jmp target] */
static uint32_t effect_stub(uint32_t target, const char *name)
{
    static uint8_t *code; static uint32_t left;
    int k = rh_shx_import(name);
    if (k < 0) return target;
    if (left < 48) { code = VirtualAlloc(NULL, 0x20000, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE); left = 0x20000; if (!code) rh_fatal("rh_scrub: effect stubs"); }
    uint8_t *s = code, *p = s;
    *p++ = 0x83; *p++ = 0x3D; p = emit32(p, (uint32_t)(uintptr_t)&g_shx_phase); *p++ = 0;
    *p++ = 0x74; uint8_t *j = p++;
    *p++ = 0x60; *p++ = 0x8D; *p++ = 0x44; *p++ = 0x24; *p++ = 36; *p++ = 0x50;
    *p++ = 0x68; p = emit32(p, (uint32_t)k);
    *p++ = 0xE8; p = emit32(p, (uint32_t)(uintptr_t)rh_shx_extern - ((uint32_t)(uintptr_t)p + 4));
    *p++ = 0x83; *p++ = 0xC4; *p++ = 8; *p++ = 0x61;
    *j = (uint8_t)(p - (j + 1));
    *p++ = 0xE9; p = emit32(p, target - ((uint32_t)(uintptr_t)p + 4));
    code += 48; left -= 48;
    return (uint32_t)(uintptr_t)s;
}
static void *thunk(uint32_t target, const char *name)
{
    uint32_t hsh = (target * 2654435761u) >> 18;          /* 14 bits */
    for (uint32_t i = 0; i < 16384; i++) {
        uint32_t k = (hsh + i) & 16383;
        if (g_fmap[k].target == target) return g_fmap[k].thunk;
        if (!g_fmap[k].target) {
            if (g_nfmap >= 16000) rh_fatal("rh_scrub: more than 16000 thunk targets");
            g_fmap[k].target = target; g_fmap[k].thunk = thunk_new(effect_stub(target, name)); g_nfmap++;
            return g_fmap[k].thunk;
        }
    }
    return NULL;
}
static void *thunk_new(uint32_t target)
{
    code_init();
    if (g_code + 160 > (uint8_t *)(uintptr_t)(CODE_LO + CODE_SZ)) rh_fatal("rh_scrub: thunk space exhausted");
    uint8_t *s = g_code, *p = s;
    *p++ = 0x50;                                                       /* push eax */
    *p++ = 0x64; *p++ = 0xA1; p = emit32(p, 0x24);                    /* mov eax,fs:[0x24] */
    *p++ = 0x3D; p = emit32(p, g_main_tid);                            /* cmp eax,main */
    *p++ = 0x0F; *p++ = 0x85; uint8_t *j1 = p; p += 4;                                    /* jne direct */
    *p++ = 0x81; *p++ = 0xFC; p = emit32(p, RETAIL_LO);                /* cmp esp,RETAIL_LO */
    *p++ = 0x0F; *p++ = 0x82; uint8_t *j2 = p; p += 4;                                    /* jb direct (not on the retail stack) */
    *p++ = 0x81; *p++ = 0xFC; p = emit32(p, RETAIL_HI);                /* cmp esp,RETAIL_HI */
    *p++ = 0x0F; *p++ = 0x83; uint8_t *j3 = p; p += 4;                                    /* jae direct */
    *p++ = 0x51; *p++ = 0x56; *p++ = 0x57;                             /* push ecx/esi/edi */
    *p++ = 0x8B; *p++ = 0x0D; p = emit32(p, (uint32_t)(uintptr_t)&g_depth);   /* mov ecx,[g_depth] */
    p = emit_depth_guard(p, 0);
    *p++ = 0x8B; *p++ = 0x44; *p++ = 0x24; *p++ = 0x10;                /* mov eax,[esp+16] (ret) */
    *p++ = 0x89; *p++ = 0x04; *p++ = 0x8D; p = emit32(p, (uint32_t)(uintptr_t)g_ret);
    *p++ = 0x8D; *p++ = 0x44; *p++ = 0x24; *p++ = 0x10;                /* lea eax,[esp+16] */
    *p++ = 0x89; *p++ = 0x04; *p++ = 0x8D; p = emit32(p, (uint32_t)(uintptr_t)g_resp);
    *p++ = 0xA1; p = emit32(p, (uint32_t)(uintptr_t)&g_systop);        /* mov eax,[g_systop] */
    *p++ = 0x83; *p++ = 0xE8; *p++ = 68;                               /* sub eax,68 */
    *p++ = 0x89; *p++ = 0x04; *p++ = 0x8D; p = emit32(p, (uint32_t)(uintptr_t)g_scall);   /* the call esp */
    *p++ = 0x41;                                                       /* inc ecx */
    *p++ = 0x89; *p++ = 0x0D; p = emit32(p, (uint32_t)(uintptr_t)&g_depth);
    p = emit_switch(p, (uint32_t)(uintptr_t)g_post, target);
    uint8_t *dp = p;
    rel32_to(j1, dp); rel32_to(j2, dp); rel32_to(j3, dp);
    *p++ = 0x58;                                                       /* direct: pop eax; jmp target */
    *p++ = 0xE9; p = emit32(p, target - ((uint32_t)(uintptr_t)p + 4));
    g_code = (uint8_t *)(((uintptr_t)p + 15) & ~(uintptr_t)15);
    g_nthunks++;
    return s;
}

/* reverse: a retail callback reached ON THE SYSTEM STACK runs on the retail stack, 1 KB below the
 * retail esp saved by the innermost forward switch; forward switches made inside it go below the
 * live system frames (g_systop lowered under this entry, restored at return) */
void *rh_scrub_reverse(void *fn)
{
    if (O.no_scrub || !fn) return fn;
    code_init();
    if (g_code + 192 > (uint8_t *)(uintptr_t)(CODE_LO + CODE_SZ)) rh_fatal("rh_scrub: thunk space exhausted");
    uint32_t target = (uint32_t)(uintptr_t)fn;
    uint8_t *s = g_code, *p = s;
    *p++ = 0x50;                                                       /* push eax */
    *p++ = 0x81; *p++ = 0xFC; p = emit32(p, STACK_FLOOR);              /* cmp esp,STACK_FLOOR */
    *p++ = 0x0F; *p++ = 0x82; uint8_t *j1 = p; p += 4;                                    /* jb direct */
    *p++ = 0x81; *p++ = 0xFC; p = emit32(p, SYS_TOP);                  /* cmp esp,SYS_TOP */
    *p++ = 0x0F; *p++ = 0x83; uint8_t *j2 = p; p += 4;                                    /* jae direct (retail stack already, or a fiber) */
    *p++ = 0xA1; p = emit32(p, (uint32_t)(uintptr_t)&g_depth);         /* mov eax,[g_depth] */
    *p++ = 0x85; *p++ = 0xC0;                                          /* test eax,eax */
    *p++ = 0x0F; *p++ = 0x84; uint8_t *j3 = p; p += 4;                                    /* jz direct */
    *p++ = 0x8B; *p++ = 0x04; *p++ = 0x85; p = emit32(p, (uint32_t)(uintptr_t)g_resp - 4);   /* mov eax,[g_resp+eax*4-4] */
    *p++ = 0x2D; p = emit32(p, 0x400);                                 /* sub eax,1024 */
    *p++ = 0xA3; p = emit32(p, (uint32_t)(uintptr_t)&g_rbase);
    *p++ = 0x51; *p++ = 0x56; *p++ = 0x57;                             /* push ecx/esi/edi */
    *p++ = 0x8B; *p++ = 0x0D; p = emit32(p, (uint32_t)(uintptr_t)&g_rdepth);  /* mov ecx,[g_rdepth] */
    p = emit_depth_guard(p, 1);
    *p++ = 0x8B; *p++ = 0x44; *p++ = 0x24; *p++ = 0x10;                /* mov eax,[esp+16] (ret into system code) */
    *p++ = 0x89; *p++ = 0x04; *p++ = 0x8D; p = emit32(p, (uint32_t)(uintptr_t)g_rret);
    *p++ = 0x8D; *p++ = 0x44; *p++ = 0x24; *p++ = 0x10;                /* lea eax,[esp+16] */
    *p++ = 0x89; *p++ = 0x04; *p++ = 0x8D; p = emit32(p, (uint32_t)(uintptr_t)g_rsp);
    *p++ = 0xA1; p = emit32(p, (uint32_t)(uintptr_t)&g_systop);        /* save systop */
    *p++ = 0x89; *p++ = 0x04; *p++ = 0x8D; p = emit32(p, (uint32_t)(uintptr_t)g_rsys);
    *p++ = 0x8D; *p++ = 0x84; *p++ = 0x24; p = emit32(p, (uint32_t)-256);   /* lea eax,[esp-256] */
    *p++ = 0xA3; p = emit32(p, (uint32_t)(uintptr_t)&g_systop);        /* systop = below the live system frames */
    *p++ = 0xA1; p = emit32(p, (uint32_t)(uintptr_t)&g_rbase);
    *p++ = 0x83; *p++ = 0xE8; *p++ = 68;                               /* sub eax,68 */
    *p++ = 0x89; *p++ = 0x04; *p++ = 0x8D; p = emit32(p, (uint32_t)(uintptr_t)g_rcall);
    *p++ = 0x41;                                                       /* inc ecx */
    *p++ = 0x89; *p++ = 0x0D; p = emit32(p, (uint32_t)(uintptr_t)&g_rdepth);
    p = emit_switch(p, (uint32_t)(uintptr_t)g_rpost, target);
    uint8_t *dp = p;
    rel32_to(j1, dp); rel32_to(j2, dp); rel32_to(j3, dp);
    *p++ = 0x58;
    *p++ = 0xE9; p = emit32(p, target - ((uint32_t)(uintptr_t)p + 4));
    g_code = (uint8_t *)(((uintptr_t)p + 15) & ~(uintptr_t)15);
    g_nrev++;
    return s;
}

/* every IAT slot of every retail module; already-thunked and host-only slots are skipped */
extern void *rh_scrub_skip[];
static int skipped(void *f) { for (int i = 0; rh_scrub_skip[i]; i++) if (rh_scrub_skip[i] == f) return 1; return 0; }
static int wrap_iats(void)
{
    int n = 0;
    for (int k = 0; k < g_nmods; k++) {
        rh_mod_t *m = &g_mods[k];
        if (m->wrapper || m->unloaded) continue;
        uint8_t *b = (uint8_t *)(uintptr_t)m->base;
        IMAGE_NT_HEADERS32 *nt = (void *)(b + ((IMAGE_DOS_HEADER *)b)->e_lfanew);
        IMAGE_DATA_DIRECTORY *idd = &nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
        if (!idd->VirtualAddress) continue;
        for (IMAGE_IMPORT_DESCRIPTOR *d = (void *)(b + idd->VirtualAddress); d->Name; d++) {
            if (rh_mod_by_name((const char *)(b + d->Name)) && !rh_mod_by_name((const char *)(b + d->Name))->wrapper) continue;   /* retail → retail */
            IMAGE_THUNK_DATA32 *iat = (void *)(b + d->FirstThunk), *ilt = (void *)(b + (d->OriginalFirstThunk ? d->OriginalFirstThunk : d->FirstThunk));
            for (; iat->u1.Function; iat++, ilt++) {
                uint32_t f = iat->u1.Function;
                const char *nm = d->OriginalFirstThunk && !(ilt->u1.Ordinal & IMAGE_ORDINAL_FLAG32) ?
                                 (const char *)((IMAGE_IMPORT_BY_NAME *)(b + ilt->u1.AddressOfData))->Name : "an import by ordinal";
                if (is_thunk(f) || skipped((void *)(uintptr_t)f)) continue;
                rh_mod_t *own = rh_mod_by_addr(f);
                if (own && !own->wrapper) continue;      /* a retail function (never: imports resolve outside) */
                iat->u1.Function = (uint32_t)(uintptr_t)thunk(f, nm);
                n++;
            }
        }
    }
    return n;
}
void rh_scrub_iat(void)
{
    if (O.no_scrub) return;
    int n = wrap_iats();
    if (n) rh_log("scrub: %d IAT slots wrapped (external calls run on the system stack %08x..%08x; frame %u)\n", n, STACK_FLOOR, SYS_TOP, g_frame);
}
/* the wrapper's function-pointer tables (COM vtables) in its .rdata: every entry pointing into its code */
void rh_scrub_wrapper_vtables(void)
{
    if (O.no_scrub) return;
    rh_mod_t *w = rh_mod_by_name("ddraw.dll");
    if (!w) return;
    uint8_t *b = (uint8_t *)(uintptr_t)w->base;
    IMAGE_NT_HEADERS32 *nt = (void *)(b + ((IMAGE_DOS_HEADER *)b)->e_lfanew);
    IMAGE_SECTION_HEADER *sec = IMAGE_FIRST_SECTION(nt);
    int n = 0, tabs = 0;
    for (int i = 0; i < nt->FileHeader.NumberOfSections; i++) {
        if (memcmp(sec[i].Name, ".rdata", 6)) continue;
        uint32_t *p = (uint32_t *)(b + sec[i].VirtualAddress), *e = p + sec[i].Misc.VirtualSize / 4;
        DWORD old; VirtualProtect(p, sec[i].Misc.VirtualSize, PAGE_READWRITE, &old);
        while (p < e) {
            uint32_t *q = p;
            while (q < e && *q >= w->text_lo && *q < w->text_hi) q++;
            if (q - p >= 3) {                /* a table: ≥3 consecutive code pointers */
                for (uint32_t *r = p; r < q; r++) { *r = (uint32_t)(uintptr_t)thunk(*r, "COM"); n++; }
                tabs++;
            }
            p = q > p ? q : p + 1;
        }
        VirtualProtect(b + sec[i].VirtualAddress, sec[i].Misc.VirtualSize, old, &old);
    }
    rh_log("scrub: wrapper %d function tables, %d entries wrapped\n", tabs, n);
}
uint32_t rh_scrub_target(uint32_t v)   /* a forward thunk's target (else v) */
{
    if (!is_thunk(v)) return v;
    for (int k = 0; k < 16384; k++) if (g_fmap[k].target && (uint32_t)(uintptr_t)g_fmap[k].thunk == v) return g_fmap[k].target;
    return v;
}
long rh_scrub_thunks(void) { return g_nthunks + g_nrev; }
void *rh_scrub_forward(void *fn) { return O.no_scrub || !fn ? fn : thunk((uint32_t)(uintptr_t)fn, "COM"); }
void rh_scrub_state_save(uint32_t s[3]) { s[0] = g_depth; s[1] = g_rdepth; s[2] = g_systop; }
void rh_scrub_state_restore(const uint32_t s[3]) { g_depth = s[0]; g_rdepth = s[1]; g_systop = s[2]; }
void __attribute__((noinline)) rh_scrub_here(void)
{
    if (O.no_scrub) return;
    uint32_t sp; __asm__ volatile("mov %%esp, %0" : "=r"(sp));
    if (sp >= RETAIL_LO && sp < RETAIL_HI) scrub_pages(sp - 512, RETAIL_LO);
}
uint64_t rh_scrub_pages(void) { return g_scrubbed_pages; }
uint32_t rh_scrub_retail_top(void) { return RETAIL_HI; }
/* --trap: the scrub's live frames — each forward switch's retail return address (the external call retail is inside)
 * and each reverse entry's system return address; retail code found running on the system stack with no reverse
 * frame above the innermost forward one was called back by external code some other way */
int rh_scrub_describe(char *b, int n)
{
    int o = snprintf(b, n, "depth %u rdepth %u systop %08x fwd", g_depth, g_rdepth, g_systop);
    for (uint32_t i = 0; i < g_depth && i < 64 && o < n - 24; i++) o += snprintf(b + o, n - o, " %08x@%08x", g_ret[i], g_resp[i]);
    o += snprintf(b + o, n - o, " rev");
    for (uint32_t i = 0; i < g_rdepth && i < 64 && o < n - 24; i++) o += snprintf(b + o, n - o, " %08x@%08x", g_rret[i], g_rsp[i]);
    return o;
}
