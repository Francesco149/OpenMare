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

/* the fixed-address main stack (rhost.c stacks_init) */
#define RH_MAIN_STACK_LO 0x58000000u
#define RH_MAIN_STACK_HI 0x59000000u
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
    struct { uint32_t a, b, n; } shot_range[16]; int n_range;   /* --shot-range A:B:N: every Nth frame of A..B */
    uint32_t hash_every;        /* log state hash every N frames (0 = only at end) */
    uint32_t shadow_from;       /* --shadow-from F: --port shadow compares nothing before frame F */
    int shadow_dev;             /* --shadow-dev: device memory is mirrored from the first compare of every row */
    uint32_t log_every;         /* status line every N frames */
    uint32_t tail;              /* frames after the last trace entry */
    int realtime;               /* pace presents at 50 Hz wall clock (human play) */
    int quiet;                  /* window off-screen, never activated, no taskbar button (default) */
    int show_at, show_x, show_y; /* --show-at X,Y: the --show window's position (default: top centre of the real screen) */
    uint32_t turn_ms; int sim_rng; const char *attach;
    int fb_log, n_fb_mask; RECT fb_mask[8];
    int no_arena, no_overlay, no_fiber, no_scrub, no_mfc_hash_fix, no_uninit_fix, fb_hash;
    int rng_log;                     /* --rng-log: every draw of a random number and who drew it → <rundir>\rng.txt */
    uint32_t probe_va, probe_n; int32_t probe_off[8];   /* --probe VA/LEN:OFF[,OFF..]: dwords at esp+OFF at a function's entry, with nothing written to the stack */
    int alloc_log;                   /* --alloc-log: every allocation and who asked for it → <rundir>\allocs.txt */
    int log_files, log_heap, log_ext, log_load, log_input, log_miles, log_thread, log_win;
    const char *coverage;
    const char *hooks;          /* hook spec, see rh_hooks.c */
    const char *port;           /* --port SPEC, see rh_port.c (default: <rundir>\port.txt) */
    int standalone, survey; uint32_t survey_cap; const char *sa_keep;   /* rh_sa.c */
    const char *oracle;         /* --oracle NAME[:N]: call a retail function directly on N crafted inputs (rh_hooks.c) */
    uint32_t watch[16]; int n_watch;   /* dwords appended to each status line */
    uint32_t creep_after;       /* timeGetTime calls without a Sleep before the clock creeps 1 ms */
    uint32_t stall_wall_ms;     /* watchdog: no present for this long (wall) → RESULT status=stalled */
    uint32_t trap_max, trap_f0, trap_f1;
    int watch_ext;
    uint32_t trap_mem;   /* --trap-mem ADDR: dump 16 dwords there at each --trap hit */   /* --watch-ext: --watch-write logs only writes from code outside the retail modules (a stack slot) */
    uint32_t htrace_f0, htrace_f1;   /* --heap-trace A-B: every HeapAlloc / HeapFree in this frame window */
    uint32_t screen_w, screen_h;   /* the "desktop" retail sees (GetSystemMetrics, EnumDisplaySettings) */
    uint32_t game_w, game_h;       /* --game-size WxH: what the 1280x1024 mode becomes (rh_gamesize.c); 0 = retail */
    int d3d_census;             /* --d3d-census: count every real D3D9 method call the wrapper makes (logged at exit) */
    int own_ddraw;              /* --own-ddraw: rh_ddraw.c's DirectDraw instead of GOG's wrapper (implies --headless) */
    int ddraw_census;           /* --ddraw-census: the wrapper's COM calls counted + its answers logged (rh_ddraw.c) */
    int headless;               /* --headless: fake D3D9 under the wrapper (rh_dev9.c): no GPU / desktop needed */
    int live, live_port;        /* --live PORT: serve rh_live.c's commands at main-loop boundaries (0 = any free port) */
    uint32_t live_idle;         /* --live-idle S: end the session after S seconds without a command (default 1800) */
    uint32_t live_until;        /* --live-until F: replay the --trace only to frame F, then serve */
    int has_live_until, live_keep_trace;   /* --live-until given (0 counts); --live-keep-trace: the trace keeps feeding while served */
    const char *snap_test;      /* --snap-test A:B[:K]: savestate at A, restore at B, K passes must hash alike */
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
void rh_port_frame(uint32_t f);
int rh_who(char *b, size_t n, const uint32_t *esp, int depth);     /* " < caller" for the innermost return addresses above esp */
void rh_alloc_note(char kind, uint32_t size, uint32_t ptr, const uint32_t *esp);   /* --alloc-log; esp = NULL: the external call going on */
int  rh_is_det_addr(uint32_t v);   /* image / host / arena: deterministic address space */
void *rh_heap_meta_save(void);
void rh_heap_meta_restore(void *m);
void rh_heap_meta_free(void *m);
void *rh_arena_alloc(uint32_t n, int zero);   /* host-side allocations on retail's behalf (Miles buffers) */
void rh_arena_free(void *p);
void rh_heap_commit_mark(uint32_t m[2]);
void rh_heap_commit_back(const uint32_t m[2]);
int  rh_heap_watch_ranges(uint32_t (*out)[2], int max);   /* the arena's regions up to their tops (MEM_WRITE_WATCH memory) */
uint32_t rh_arena_size(const void *p);   /* a live arena block's requested size, 0 if p is not one */

/* rh_hostalloc.c */
int rh_host_in(unsigned v);

/* rh_files.c */
void rh_files_install(void);
const char *rh_files_resolve(const char *path, int want_write, char *out, size_t n);

/* rh_handles.c */
void rh_handles_install(void);
void rh_handles_mmio_snap_register(void);
long rh_handles_live(void);
uint32_t rh_handles_issued(void);
HANDLE rh_handle_fake(HANDLE real);
uint32_t rh_handle_index(uint32_t h);  /* a fake handle's sequence number, 0xffffffff = not one */
int  rh_handles_filepos(uint32_t *out, int max);          /* {sequence number, position} of the open files */
void rh_handles_filepos_restore(const uint32_t *in, int n);
void rh_handles_shx_keep(void);
void rh_handles_shx_drop(uint32_t mark);
void rh_handles_shx_back(uint32_t mark);
uint32_t rh_handle_mark(void);         /* rh_shadow_ex: the fake sequence + table before the retail phase */
void rh_handle_rewind(uint32_t mark);
int  rh_thread_mark(void);             /* rh_shadow_ex: drop the fibers the retail phase created */
void rh_thread_rewind(int mark);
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
size_t rh_miles_state_size(void);
void rh_miles_state_save(void *b);
void rh_miles_state_restore(const void *b);

/* rh_display.c — the hidden display: window sandbox, fake desktop, D3D9 forced windowed */
void rh_display_install(void);
void *rh_display_wrapper_import(const char *name, void *real);   /* the wrapper's imports: sandboxed or real */
HWND rh_game_hwnd(void);
void rh_handle_note(uint32_t v);                 /* a USER / GDI handle value retail received (dump classification) */
int  rh_handles_noted(const uint32_t **out);
void rh_display_frame(void);
void rh_d3d_census_report(void);

/* rh_dev9.c — --headless: fake Direct3D 9 under the wrapper; the wrapper's memory in the DEV region */
#define RH_DEV_LO 0x60000000u
#define RH_DEV_HI 0x6C000000u
void *rh_dev9_create(UINT v);
void rh_dev9_reserve(void);
void *rh_dev9_wrapper_import(const char *name);   /* --headless: the wrapper's heap / VirtualAlloc / timer imports, else NULL */
int  rh_dev_ranges(uint32_t (*out)[2], int max);
int  rh_dev_in(uint32_t v);
void rh_dev9_report(void);

/* rh_ddraw.c — DirectDraw without GOG's wrapper (experiment) + the wrapper census */
void rh_ddraw_census_wrap(void);
void *rh_ddraw_export(const char *name);
void rh_ddraw_attach(void);               /* --own-ddraw: the wrapper's DllMain-time patch of the exe's imports */
LONG rh_display_own_subclass(HWND h, WNDPROC front);   /* --own-ddraw: DirectDrawCreate / DirectDrawEnumerateA, else NULL */
void *rh_dev_alloc(uint32_t n);           /* rh_dev9.c's DEV allocator (zeroed blocks) */
void rh_dev_free(void *p);
void rh_ddraw_census_frame(void);
void rh_ddraw_report(void);

/* rh_snap.c — in-process savestates (--headless) */
void rh_snap_committed(uint32_t lo, uint32_t hi);
void rh_snap_decommitted(uint32_t lo, uint32_t hi);
void rh_snap_register(const char *name, void *p, size_t n);
void rh_snap_touch(const void *p, size_t n);
size_t rh_snap_blocks_size(void);           /* the registered host tables as one blob (rh_shx.c) */
void rh_snap_blocks_save(uint8_t *b);
void rh_snap_blocks_restore(const uint8_t *b);
int  rh_snap_fault(EXCEPTION_POINTERS *e);
int  rh_snap_anchor(void);
int  rh_snap_take(void);
int  rh_snap_restore(int id);
void rh_snap_free(int id);
long rh_snap_diff(int id, uint32_t lo, uint32_t hi, void (*cb)(uint32_t va, uint32_t was, uint32_t now, void *u), void *u);
int  rh_snap_frame(int id);
int  rh_snap_anchored(void);
uint32_t rh_snap_dirty(void);
void rh_snap_stats(char *b, size_t n);
void rh_snap_install(void);
void rh_snap_wrap_wrapper(void);
int  rh_fixed_ranges(uint32_t (*out)[2], int max);
void rh_game_stack(uint32_t *lo, uint32_t *n);
void *rh_handles_snap(void);
void rh_handles_unsnap(void *p);
void *rh_files_snap(void);
void rh_files_unsnap(void *p);
void rh_files_snap_free(void *p);
void rh_files_dirty(void);                  /* the disk overlay changed (a write, delete, mkdir): savestates re-capture it */
int  rh_thread_busy(void);                  /* a retail worker thread (fiber) is alive: no savestate now */
void rh_thread_snap_register(void);

/* rhost.c — the main-loop coroutine (host code at boundaries, on its own stack) */
void rh_step(void);                         /* one main-loop iteration (main_loop_body 0x4b8a40): boundary to boundary */
extern uint32_t g_iter;                     /* iterations done */

/* rh_live.c — --live: the command server, programs, movie, screen text, explore */
void rh_live_install(void);
void rh_live_main(void);
void rh_live_note(uint32_t frame, UINT m, WPARAM w, LPARAM l);   /* every message the game is given (the movie) */
void rh_live_on_map(const rh_mod_t *m);    /* a module mapped (the SGL): its text-draw call sites */
void rh_text_begin(void);
void *rh_text_snap(void);
void rh_text_unsnap(void *blob);
void rh_snap_selftest(void);
const char *rh_snap_test_status(void);
void rh_shot_to(const char *path);          /* rh_shot.c: the back buffer → PNG at an explicit path */

/* rh_input.c — live injection */
void rh_input_inject(UINT m, WPARAM w, LPARAM l);   /* a message for the game window, delivered from the next pump */
int  rh_input_trace_done(uint32_t frame);
void rh_input_trace_stop(void);

/* rh_input.c — scripted window messages + virtual cursor / key state; the recorder */
void rh_input_install(void);
void rh_input_frame(uint32_t frame);   /* at each present: queue the next frame's events */
uint32_t rh_input_last_frame(void);
void rh_input_finish(void);
const char *rh_input_status(void);

/* rh_state.c */
typedef struct { uint64_t full, semantic, cmp; uint32_t masked, ranges, bytes; } rh_hash_t;
void rh_state_hash(rh_hash_t *h);
int  rh_state_dump(const char *path);
void rh_state_volatile_add(uint32_t va);
int  rh_state_is_volatile(uint32_t va);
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
void rh_scrub_state_save(uint32_t s[3]);
void rh_scrub_state_restore(const uint32_t s[3]);
int rh_scrub_describe(char *b, int n);    /* --trap: the scrub frames (forward ret addresses, reverse entries) */
uint32_t rh_scrub_retail_esp(void);      /* retail's esp in the innermost external call, 0 = none */
void rh_scrub_here(void);                /* zero the dead retail stack below the caller */
extern volatile uint32_t *const rh_scrub_systop_p;   /* the system stack's live top (switch below it) */
long rh_scrub_thunks(void);
uint32_t rh_scrub_target(uint32_t v);    /* a forward thunk's target (else v) */
uint64_t rh_scrub_pages(void);

/* rh_shot.c */
void rh_shot(const char *tag);
int  rh_fb_hash(uint64_t *out);
int  rh_fb_hash_masked(uint64_t *out, uint64_t *masked, const RECT *mask, int n_mask, uint32_t *size);

/* rh_port.c — src/p3's functions: replace / shadow, thousands at once */
int  rh_port_wants_shadow(void);
int  rh_port_active(void);
void rh_port_install(void);
void rh_port_on_map(const rh_mod_t *m);
uint32_t rh_port_export(uint32_t va);
void rh_sa_on_map(const rh_mod_t *m);
void rh_port_report(void);
int  rh_port_stub_in(uint32_t v);
void rh_entry_jmp(uint32_t va, const void *to, int len);   /* rhost.c */
void rh_loop_set_body(const void *fn);
void rh_gamesize_install(void);   /* rh_gamesize.c */
/* rh_sa.c — --standalone / --standalone-survey */
void rh_sa_install(void);
void rh_sa_report(void);
/* rh_shx.c — the generic shadow */
void rh_shx_init(void);
void rh_shx_report(void);
extern volatile uint32_t g_shx_phase;    /* 0 none, 1 retail's run, 2 the port's */
int  rh_shx_import(const char *name);     /* rh_scrub.c: the index of an external function's stub, -1 = harmless, no stub */
void __cdecl rh_shx_extern(int i, const uint32_t *arg);
int  rh_shx_defer_decommit(uint32_t lo, uint32_t hi);
void rh_shx_committed(uint32_t lo, uint32_t hi);
void rh_shx_decommitted(uint32_t lo, uint32_t hi);
void rh_shx_watch(void);
uint32_t rh_shx_progress(void);
void rh_shx_main_thread(void); void rh_shx_stalled(void);
int  rh_port_engine_code(uint32_t v);     /* in a module's own code (not its static MFC / CRT) or in a port function */
int  rh_port_in_code(uint32_t eip);
const char *rh_port_near(uint32_t eip);
void rh_shx_effect(const char *what);    /* an effect that must not happen twice: ends the compare (does not return in the port's run) */

/* rh_hooks.c */
const char *rh_hook_claims(uint32_t va, const char *mode);   /* why --port must leave this VA to an explicit --hook row, or NULL */
void rh_hooks_install(void);
void rh_hooks_install_defaults(void);
void rh_hooks_report(void);
void rh_oracle_run(const char *spec);   /* --oracle: logs "oracle-result NAME n= mismatches= ..." */
