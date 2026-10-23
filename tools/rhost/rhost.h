/* rhost — in-process retail host for Patrician 3 (Patrician3.exe + its game DLLs).
 * Runs the user's own GOG install inside this process, deterministically: virtual clock
 * advanced by retail's own Sleep()s, fixed-address heap arena, fixed module slots, fake kernel /
 * GDI handle numbering, retail's one worker thread as a fiber, a silent virtual-time Miles,
 * scripted window-message input, hermetic file overlay, and a HIDDEN display: the GOG
 * DirectDraw wrapper renders into an off-screen window, never the desktop.
 * Modeled on openrecet's tools/rhost (2026-10-13 methodology reset) via OpenSummoners and
 * DioramaEngine. See README.md. */
#pragma once
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>

#define G32(va) (*(volatile uint32_t *)(uintptr_t)(va))
#define G16(va) (*(volatile uint16_t *)(uintptr_t)(va))
#define G8(va)  (*(volatile uint8_t *)(uintptr_t)(va))

/* Host exes link at 0x200000 (-Wl,--image-base) WITHOUT ASLR with this .bss FIRST (rhost.x): the PE
 * loader reserves 0x201000..0x05401000 for us before Windows / wine put heaps or mapped files there;
 * rh_load.c maps retail's modules into it (exe 0x400000, game DLLs 0x05000000..). */
#define RETAIL_HOLE_DEFINE \
    __attribute__((aligned(4096))) char g_retail_hole[0x5200000];

/* retail image layout (Patrician3.exe, ImageBase 0x400000, relocs stripped) — from the PE at map time */
extern uint32_t RT_TEXT_LO, RT_TEXT_SZ, RT_DATA_LO, RT_DATA_HI, RT_IMG_HI;
#define RT_IMG_LO 0x400000u

/* ---- engine VAs (Patrician3.exe, GOG build, sha256 fe436dc5…; docs/findings/in-process-retail-host.md) ---- */
#define VA_ENTRY      0x0063c947u   /* WinMainCRTStartup */
#define VA_SWAP_THUNK 0x004bb460u   /* jmp [0x6da9e8] = sgl_SwapBuffer — the present: frame boundary (its call sites) */
#define VA_SRAND      0x00639bf6u   /* CRT srand — InitInstance + new game seed it with timeGetTime() */
#define VA_RAND       0x00639c03u   /* CRT rand (per-thread _holdrand at _getptd()+0x14) */
#define VA_TLSINDEX   0x006c8740u   /* CRT __tlsindex (rand state lives in the main thread's ptd) */
#define VA_FRAMECOUNT 0x006dccecu   /* bumped by the limiter AND the present (engine-quirks #3) */
#define VA_FRAME_LAST 0x006dccf0u   /* limiter: last elapsed ms */
#define VA_FRAME_SUM  0x006dccf8u   /* limiter: total ms */
#define VA_MOUSE_X    0x006dab50u   /* the game cursor x (OnMouseMove 0x4c0d30) */
#define VA_MOUSE_Y    0x006dab48u   /* the game cursor y (0x6dab4c / 0x6dab44 = the screen w / h) */

#define RH_MAX_MODS 16
typedef struct {
    char name[32];
    char path[MAX_PATH];            /* where retail believes it was loaded from (<game>\name) */
    uint32_t base, size, entry;
    uint32_t text_lo, text_hi;
    uint32_t data[4][2]; int ndata; /* writable sections (state ranges) */
    int is_exe, attached, n_resolved, n_unresolved;
    int refs, pinned, unloaded;     /* LoadLibrary/FreeLibrary count; pinned = a static import; unloaded = re-map on next load */
    uint32_t slot;
    int wrapper;                    /* the GOG DirectDraw wrapper: sandboxed imports, not retail state */
} rh_mod_t;
extern rh_mod_t g_mods[RH_MAX_MODS];
extern int g_nmods;

typedef struct {
    const char *exe, *gamedir, *rundir;
    uint32_t frames;            /* stop after this many presents (0 = trace end + tail, else 3000) */
    uint32_t seed; int has_seed;
    const char *trace;          /* input trace .jsonl (rh_input.c) */
    const char *record;         /* realtime human play: write a flat trace */
    uint32_t dump_at[128]; int n_dump;
    uint32_t shot_at[64]; int n_shot; uint32_t shot_every;
    uint32_t hash_every;        /* log state hash every N frames (0 = only at end) */
    uint32_t log_every;         /* status line every N frames */
    uint32_t tail;              /* frames after the last trace entry */
    int realtime;               /* pace presents at 50 Hz wall clock (human play) */
    int quiet;                  /* window off-screen, never activated, no taskbar button (default) */
    int show_at, show_x, show_y; /* --show-at X,Y: the --show window's position (default: top centre of the real screen) */
    int no_arena, no_overlay, no_fiber, no_scrub, no_mfc_hash_fix, no_uninit_fix, fb_hash;
    int log_files, log_heap, log_ext, log_load, log_input, log_miles, log_thread, log_win;
    const char *coverage;
    const char *hooks;          /* hook spec, see rh_hooks.c */
    const char *oracle;         /* --oracle NAME[:N]: call a retail function directly on N crafted inputs (rh_hooks.c) */
    uint32_t watch[16]; int n_watch;   /* dwords appended to each status line */
    uint32_t creep_after;       /* timeGetTime calls without a Sleep before the clock creeps 1 ms */
    uint32_t stall_wall_ms;     /* watchdog: no present for this long (wall) → RESULT status=stalled */
    uint32_t trap_max, trap_f0, trap_f1;
    uint32_t htrace_f0, htrace_f1;   /* --heap-trace A-B: every HeapAlloc / HeapFree in this frame window */
    uint32_t screen_w, screen_h;   /* the "desktop" retail sees (GetSystemMetrics, EnumDisplaySettings) */
} rh_opts_t;

extern rh_opts_t O;
extern volatile uint32_t g_frame;      /* presents completed */
extern FILE *g_log;
void rh_log(const char *fmt, ...);
void rh_fatal(const char *fmt, ...);
void rh_finish(const char *why);   /* end the run now: hash, dumps, RESULT, ExitProcess */
uint32_t rh_vnow(void);            /* virtual timeGetTime (ms) */
void rh_vadvance(uint32_t ms);     /* time passes (a Sleep) */
void rh_clock_save(uint32_t s[3]);
void rh_clock_restore(const uint32_t s[3]);
int  redirect_calls(uint32_t va, void *hook);   /* every E8 rel32 call to va in the exe's .text */
int  redirect_calls_in(uint32_t lo, uint32_t hi, uint32_t va, void *hook);   /* ... in [lo, hi) */
void rh_uninit_on_map(const rh_mod_t *m);      /* uninit-fix: zero the module's small-block allocations */
void *rh_fixed_alloc(size_t n);     /* host objects retail may point at: fixed VA */
int  rh_fixed_in(uint32_t v);
uint32_t rh_retail_rng(void);       /* the main thread's CRT rand state (0 before the CRT is up) */

void rh_cov_on_map(uint32_t lo, uint32_t hi);   /* coverage: arm a module mapped at run time */

/* rh_load.c */
int  rh_load_retail(const char *gamedir);   /* map the exe (+ its imports); returns #unresolved imports */
void rh_attach_all(void);                   /* DllMain(PROCESS_ATTACH) of every mapped game DLL */
void iat_override(const char *name, void *fn);   /* every retail module's import `name` (or "DLL#ord") → fn */
void *iat_lookup(const char *name);              /* the current target (for chaining) */
void *iat_original(const char *name);            /* the real function */
rh_mod_t *rh_mod_by_name(const char *n);
rh_mod_t *rh_mod_by_addr(uint32_t a);
int  rh_mod_is_retail(HMODULE h);
void *rh_export(rh_mod_t *m, const char *name);
HMODULE rh_wrapper(void);
void rh_load_rebind_wrapper(void);               /* the wrapper's message / cursor / geometry imports → retail's overrides */
HMODULE WINAPI rh_GetModuleHandleA(LPCSTR n);                     /* retail's view of the module list */
DWORD WINAPI rh_GetModuleFileNameA(HMODULE h, LPSTR buf, DWORD n);

/* rh_heap.c */
int  rh_heap_init(void);
void rh_heap_install(void);
extern int rh_heap_zero_alloc;
int  rh_heap_ranges(uint32_t (*out)[2], int max);
void rh_heap_stats(char *buf, size_t n);
int  rh_is_det_addr(uint32_t v);   /* image / host / arena: deterministic address space */
void *rh_heap_meta_save(void);
void rh_heap_meta_restore(void *m);
void rh_heap_meta_free(void *m);
void *rh_arena_alloc(uint32_t n, int zero);   /* host-side allocations on retail's behalf (Miles buffers) */
void rh_arena_free(void *p);
uint32_t rh_arena_size(const void *p);   /* a live arena block's requested size, 0 if p is not one */

/* rh_hostalloc.c */
int rh_host_in(unsigned v);

/* rh_files.c */
void rh_files_install(void);
const char *rh_files_resolve(const char *path, int want_write, char *out, size_t n);

/* rh_handles.c */
void rh_handles_install(void);
long rh_handles_live(void);
uint32_t rh_handles_issued(void);
HANDLE rh_handle_fake(HANDLE real);
HANDLE rh_handle_real(HANDLE h);
int  rh_views_reserve(void);
int  rh_view_in(uint32_t v);

/* rh_gdi.c — fake GDI handle numbering */
void rh_gdi_install(void);
void *rh_gdi_real(void *h);
void rh_gdi_stats(char *b, int n);

/* rh_thread.c — retail's threads as fibers stepped at frame boundaries */
void rh_thread_install(void);
void rh_thread_frame(void);
void rh_thread_report(void);
int  rh_in_fiber(void);
int  rh_thread_on_time_query(uint32_t now);   /* a fiber spinning on the clock yields here */
DWORD rh_real_tid(DWORD t);                   /* retail's fixed thread ids → the real one (APIs that take a tid) */

/* rh_miles.c — mss32.dll replacement: silent, virtual-time playback */
void *rh_miles_export(const char *name);
void rh_miles_report(void);

/* rh_display.c — the hidden display: window sandbox, fake desktop, D3D9 forced windowed */
void rh_display_install(void);
void *rh_display_wrapper_import(const char *name, void *real);   /* the wrapper's imports: sandboxed or real */
HWND rh_game_hwnd(void);
void rh_handle_note(uint32_t v);                 /* a USER / GDI handle value retail received (dump classification) */
int  rh_handles_noted(const uint32_t **out);
void rh_display_frame(void);

/* rh_input.c — scripted window messages + virtual cursor / key state; the recorder */
void rh_input_install(void);
void rh_input_frame(uint32_t frame);   /* at each present: queue the next frame's events */
uint32_t rh_input_last_frame(void);
void rh_input_finish(void);
const char *rh_input_status(void);

/* rh_state.c */
typedef struct { uint64_t full, semantic; uint32_t masked, ranges, bytes; } rh_hash_t;
void rh_state_hash(rh_hash_t *h);
int  rh_state_dump(const char *path);
void rh_state_volatile_add(uint32_t va);
void rh_state_ext_report(void);
int  rh_shadow(uint32_t va, const char *name, void (*port)(void), char *why, size_t whyn);
int  rh_shadow_ex(const char *name, void (*retail)(void *), void (*port)(void *), void *ctx, char *why, size_t whyn);
int  rh_in_shadow(void);
int  rh_thread_owns(HANDLE real);   /* a retail fiber's handle (never really closed) */
void rh_shadow_abort(const char *what);   /* port phase: an effect retail already performed — keep retail, not compared */

/* rh_scrub.c — external calls on a system stack; retail callbacks back on the retail stack */
void rh_scrub_iat(void);                 /* thunk every not-yet-thunked IAT slot of the retail modules */
void rh_scrub_wrapper_vtables(void);     /* thunk the GOG wrapper's COM vtables */
void *rh_scrub_reverse(void *fn);        /* a retail callback the OS may call on the system stack */
void *rh_scrub_forward(void *fn);        /* an external function retail-stack code may call */
void rh_scrub_here(void);                /* zero the dead retail stack below the caller */
extern volatile uint32_t *const rh_scrub_systop_p;   /* the system stack's live top (switch below it) */
long rh_scrub_thunks(void);
uint64_t rh_scrub_pages(void);

/* rh_shot.c */
void rh_shot(const char *tag);
int  rh_fb_hash(uint64_t *out);

/* rh_hooks.c */
void rh_hooks_install(void);
void rh_hooks_report(void);
void rh_oracle_run(const char *spec);   /* --oracle: logs "oracle-result NAME n= mismatches= ..." */
