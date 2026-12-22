/*
 * OpenMare — drop-in replacement for Patrician3.exe (skeleton).
 *
 * Boots, registers a window class, opens a fixed-size 800x600 window,
 * runs the same 50 FPS PeekMessage / DispatchMessage / frame-limiter loop
 * the retail engine uses, exits cleanly on WM_QUIT. No SGL renderer yet,
 * no MFC, no gl.cfg parser — those land in subsequent slices.
 *
 * Crossrefs (docs/findings/winmain-and-bootstrap.md):
 *   FUN_0064be10  @ 0x0064be10  — retail WinMain (thunks to AfxWinMain)
 *   FUN_00463240  @ 0x00463240  — CYourApp::InitInstance
 *   FUN_004c0a20  @ 0x004c0a20  — main-window creation
 *   FUN_004b8a40  @ 0x004b8a40  — main_loop_body (PeekMessage + dispatch + limiter)
 *   FUN_004bd180  @ 0x004bd180  — frame_limiter (50 FPS, 0x14 ms gate)
 *
 * Deliberate deviations from retail (per docs/archive/PLAN.md §3, drop-in defaults memory):
 *   - No MFC. Retail uses CWinApp/AfxWinMain; we use a plain Win32 WinMain.
 *     Behaviorally identical for the game-state code that follows. If we
 *     hit an MFC-dependent dialog path later, we'll link mfc42 then.
 *   - Window class name is our own "OpenMareMain" placeholder. MFC
 *     generates class names like "Afx:0xHHHHHHHH:..." at runtime; we'll
 *     match that once a live dump confirms the exact string.
 *   - Auto-CD into $OPENMARE_GAME_DIR at startup so the renderer DLL
 *     resolves no matter where the .exe was invoked from. The .exe is
 *     a drop-in for retail's Patrician3.exe so it'll be sitting in the
 *     game dir anyway in production; this flag matters only for dev.
 *
 * Build: `make -C src` from inside `nix develop`.
 */

#define WIN32_LEAN_AND_MEAN
#include <ctype.h>
#include <windows.h>
#include <mmsystem.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

#include "sgl.h"
#include "sgl_alpha.h"
#include "arc.h"
#include "dev_hooks.h"
#include "glcfg.h"
#include "winhook.h"
#include "cpr.h"
#include "menu.h"
#include "menu_scene.h"
#include "subscreen.h"
#include "call_trace.h"
#include "anchor_trace.h"
#include "input_segtrace.h"
#include "worldload.h"
#include "worldrender.h"
#include "minimap.h"
#include "worldtick.h"
#include "econ_tick.h"
#include "mtrack.h"
#include "savegame.h"
#include "worldstate.h"
#include "x87.h"

/* Class name is generated at runtime in register_window_class() to
 * mirror MFC's AfxRegisterWndClass output ("Afx:<hInst>:<style>:<cursor>
 * :<brush>:<icon>") — retail's class is "Afx:400000:3:0:900011:0" on
 * Win9x/2000. The brush handle changes per OS version so we don't
 * hardcode the full string; we format it from the same inputs MFC uses
 * (style=3, cursor=0, brush=BLACK_BRUSH, icon=0). See FUN_004c0a20
 * decompile + winmain-and-bootstrap.md §"InitInstance call chain". */
static char g_class_name[64];
/* Title bar matches retail's CWnd m_pszTitle ("Patrician 3", not the
 * "III" you'd expect from the box art) — captured via Frida from the
 * CreateWindowEx call on retail. */
#define OPENMARE_TITLE  "Patrician 3"

/* Render resolution.  Retail reads `Size` from gl.cfg and renders the whole
 * app at that surface size; the drop-in mirrors that (config-driven via
 * g_glcfg.width/height, resolved into g_rw/g_rh below).  DEFAULT_* is the
 * ultimate fallback when gl.cfg is absent/unparsable.
 *
 * The shipped default is 1280x1024 — the resolution the in-game framing
 * ground truth was captured at (PROGRESS pm26), so the scrollmap renders 1:1
 * against retail's anchor_INGAME out of the box.  (Retail's mode-fail string
 * "The resolution 800x600x16 couldn't…" just names the engine's *minimum*
 * mode, not a fixed surface size.)  A drop-in deviation from a bare 800x600
 * default — tracked in docs/findings + drop_in_defaults memory. */
#define DEFAULT_WIDTH   1280
#define DEFAULT_HEIGHT  1024

/* The title/main-menu is authored in a fixed 800x600 logical space (the
 * Hauptmenu.jpg BG + menu hit-test mask; see menu.h).  Those blits use
 * MENU_W/MENU_H, NOT the render resolution — at >800x600 the menu renders in
 * the top-left of the surface until menu-at-native-res is done (separate
 * milestone).  Set gl.cfg `Size 800 600` to make the menu fill again. */
#define MENU_W   800
#define MENU_H   600

/* Frame limiter target: 50 FPS = 20 ms per frame. The retail constant is
 * 0x14 (20). See FUN_004bd180 in winmain-and-bootstrap.md §"frame limiter". */
#define FRAME_PERIOD_MS  0x14

static HINSTANCE g_hInstance;
static HWND      g_hwnd;
static int       g_hide_window;     /* --hide-window: skip ShowWindow */
static int       g_skip_sgl;        /* --no-sgl: don't try to load ddraw_dll.dll */
static int       g_skip_cd;         /* --no-cd: skip auto-cd to OPENMARE_GAME_DIR */
static int       g_allow_multi;     /* --allow-multi: skip single-instance mutex */
static unsigned  g_max_frames;      /* --frames N: voluntary exit after N frames (0 = forever) */
static unsigned  g_grab_frame = 30; /* --grab-frame N: sgl_GrabScreen at this frame (0 = never) */
static int       g_show_msgbox;     /* --show-msgbox: skip the MessageBox→stderr dev hook */
static int       g_fullscreen;      /* --fullscreen: pass 1 to sgl_InitScreen (default: 0 = windowed) */
static int       g_sgl_coop_fs = 1; /* windowed-mode sgl_InitScreen fullscreen arg (pm70 565 fix):
                                     * 1 = retail-faithful exclusive DDraw coop → 32-bit ddsurf → 888
                                     * present; winhook still forces D3D9 Windowed=1.  --sgl-coop-windowed
                                     * sets it 0 (legacy normal-coop → 16-bit 565) for A/B. */
static int       g_mouse_seeded;    /* --mouse X,Y: park the cursor (headless hover capture) */
static int       g_click_test;      /* --click: synthesize one click at the seeded cursor */
static char      g_call_trace_path[260];          /* --call-trace <path> ("" = off) */
static unsigned  g_call_trace_frames_arr[64];     /* --call-trace-frames i,j,k */
static size_t    g_call_trace_nframes;

/* Port-side TAS anchor emitter (mirror of the retail agent's anchorTick;
 * src/anchor_trace.{c,h}). Emits MAIN_MENU/SUBSCREEN/INGAME on entry so the
 * scenario harness aligns port↔retail on the same named instants. */
static char      g_anchor_trace_path[260];        /* --anchor-trace <file> ("" = stderr echo only) */
static FILE     *g_anchor_fp;                     /* open --anchor-trace file, or NULL */
static int       g_anchor_active;                 /* --anchor-trace OR --capture-at-anchor given */
static struct anchor_trace_state g_anchor_state;  /* edge-detector state */
static int       g_menu_rendered;                 /* set after the first menu BG draw (MAIN_MENU gate) */
/* --input-trace <file> — replay an anchor-gated segtrace (src/input_segtrace),
 * the port-side mirror of the retail agent's input replay. Each segment is
 * gated on the port's own anchor firing (g_anchor_active is forced on), and the
 * due rows drive g_mouse_x/y + menu_on_click. Loaded once at init. */
static char                  g_input_trace_path[260];
static struct input_segtrace g_segtrace;
static struct input_replay   g_replay;
static int                   g_input_trace_active;
/* --capture-at-anchor NAME[+k]: when anchor NAME fires, grab a BMP at frame
 * (anchor_frame + k) and copy it to grabs/anchor_<label>.bmp. Mirrors the
 * retail-side --capture-at-anchor so one scenario spec drives both targets. */
#define ANCHOR_CAP_MAX 64   /* trace-studio windows expand to one spec per frame */
struct anchor_cap_req { char name[24]; int offset; };
static struct anchor_cap_req g_anchor_caps[ANCHOR_CAP_MAX];
static int       g_anchor_caps_n;
struct sched_grab { uint32_t frame; char label[40]; };
static struct sched_grab g_sched_grabs[ANCHOR_CAP_MAX];
static int       g_sched_grabs_n;
static int       g_shutdown;        /* port of DAT_006da846 */
static HANDLE    g_singleton_mutex; /* held for the whole process lifetime */
static int       g_sgl_ready;       /* 1 after sgl_load + sgl_InitHardware succeed */
static void     *g_render_target;   /* port of DAT_006dcd20[0] — sgl_GetRectClipper handle */
static int       g_sgl_archive;     /* port of DAT_006dccc8 — arc_CreateContainerEx handle, 0 if unset */
static int       g_skip_arc;        /* --no-arc: don't try to load + register the sgl2d archive */
static int       g_load_town = -1;  /* --load-town N: dev trigger for the M2 live world-load (-1 = off) */
static world_t   g_world;           /* the loaded town world (kept for the eventual scrollmap render) */
static int       g_world_loaded;    /* 1 once g_world owns a world (needs world_free at shutdown) */
static int       g_load_missav = -1;/* --load-missav N: boot the SIM from missav\N.pat via the M3
                                     * save chain + worldstate adapter (-1 = off) */
static worldstate_t g_worldstate;   /* the loaded .pat runtime state (owns g_gameworld's arrays) */
static int       g_worldstate_loaded;
/* GAME_WORLD / STATIC_OPERATIONS (src/worldtick.h) — seeded + ticking_enabled
 * flipped on in enter_ingame_from_subscreen(), advanced once per frame in
 * main_loop_body() while g_screen == SCREEN_INGAME. Not touched by the
 * --render-town dev snapshot path (see worldtick_step's call site). */
static gameworld_t         g_gameworld;
static static_operations_t g_static_ops;
/* Per-tick side-effect hooks (worldtick.h). Two of the daily quartet's
 * callees are wired so far, both over --load-missav's loaded records:
 *   - fn_005315c0 = econ_tick_hook_005315c0 (src/econ_tick.c) — the
 *     office/town economy tick;
 *   - fn_00535450 = mtrack_hook_00535450 (src/mtrack.c) — the merchant
 *     office-presence tracker.
 * Each reads a bound gameworld_t/mtrack_t (set on --load-missav); unbound
 * they are safe no-ops, so a new game (no loaded records) ticks inertly. */
static worldtick_hooks_t   g_worldtick_hooks = {
    .fn_005315c0 = econ_tick_hook_005315c0,
    .fn_00535450 = mtrack_hook_00535450,
};
static int       g_econ_warp;       /* --econ-warp N: fast-forward N game-days of the
                                     * loaded economy at boot (headless verification) */
static int       g_render_town;     /* --render-town: dev — draw real 0.town tiles via the RE'd SGL recipe (M2 Inc-1 spike) */

/* Interactive/replay screen state — which menu-level screen is up.  Orthogonal
 * to --render-town (the forced-INGAME dev path, which overrides the render).
 * Value = the retail sceneId so the trace reads naturally.  The menu's
 * scene_push (menu_on_click → main_scene_push) advances MENU → SUBSCREEN;
 * SUBSCREEN drives both the new-game-setup render AND the SUBSCREEN anchor
 * (anchor_world.subscreen_active), so the port-side input-replay's SUBSCREEN
 * segment opens exactly as retail's does. */
enum {
    SCREEN_MENU             = 0,
    SCREEN_SUBSCREEN_NEWGAME = 3,   /* 3 = retail sceneId                       */
    SCREEN_INGAME           = 10,   /* port-side: reached by the replayed Start
                                     * click loading the world (in-game is not a
                                     * menu sceneId on retail).  See
                                     * enter_ingame_from_subscreen. */
};
static int       g_screen = SCREEN_MENU;

/* True when the in-game scrollmap should render (and the INGAME anchor should
 * fire): either the --render-town dev flag (forced, world loaded at boot via
 * --load-town) OR the live menu→new-game walk reaching SCREEN_INGAME (the
 * replayed Start click loaded the world).  Both drive the same render_town_dev
 * path + game_mode 10. */
static int ingame_render_active(void)
{
    return g_render_town || g_screen == SCREEN_INGAME;
}
static int       g_skip_mfc42;      /* --no-mfc42: skip the LoadLibraryA("mfc42.dll") presence-signal */
static glcfg_t   g_glcfg;           /* gl.cfg + game.ini parsed values */
/* Resolved render resolution — g_glcfg.width/height when set (from gl.cfg
 * `Size`), else DEFAULT_WIDTH/HEIGHT.  Set once in WinMain right after
 * glcfg_load; drives the surface, viewport, clip rect, present and the
 * scrollmap render so the whole app is one configurable resolution. */
static int       g_rw = DEFAULT_WIDTH;
static int       g_rh = DEFAULT_HEIGHT;

/* Title-screen render textures.  Per docs/findings/winmain-and-bootstrap.md
 * §"Title-screen render spec" — the visible title is exactly three single-
 * channel C2DAnimation blits.  We don't go through retail's C2DAnimation
 * INI plumbing; we just emit the equivalent sgl_DrawBitmapRect calls
 * directly (the engine resolves both paths to the same vtable[15]).
 *
 *   key=6     images/options/Hauptmenu.jpg  800×600 BG at (0, 0)
 *   key=15000 images/feder0003.tga           40×40  cursor at mouse pos
 *   key=15001 images/edit_cursor.tga         18×12  text cursor (no edit
 *                                                    field has focus on the
 *                                                    title screen — load
 *                                                    is deferred until the
 *                                                    first input field) */
static void     *g_tex_bg;
static void     *g_tex_cursor;
/* Cursor position in client/logical (800×600) space, updated from
 * WM_MOUSEMOVE in wndproc (see the OnMouseMove note there). Used for both
 * the feather-cursor draw and the menu hit-test. */
static int       g_mouse_x;
static int       g_mouse_y;

/* --mouse-path "f:x,y;f:x,y;..." — scripted per-frame cursor for headless
 * hover-animation capture. Step function: each frame the cursor jumps to the
 * most recent waypoint whose frame <= g_frame_counter (held until the next).
 * Overrides --mouse. Frames are absolute engine frames (the menu enters at
 * frame 1, deterministically), so a 2-point path "1:303,283;16:700,80" parks
 * the cursor on an item then yanks it off at frame 16 — driving the gold
 * overlay's fade-out for a per-frame diff against retail. No spaces in the
 * value (a space terminates the token). */
#define MOUSE_PATH_MAX 32
struct mouse_wp { uint32_t frame; int x, y; };
static struct mouse_wp g_mpath[MOUSE_PATH_MAX];
static int             g_mpath_n;

/* --grab-range LO,HI — grab every frame in [LO,HI] to grabs/seq_<frame>.bmp,
 * for multi-frame animation capture (the --capture-at-anchor path tops out at
 * ANCHOR_CAP_MAX=8). 0,0 = disabled. */
static uint32_t  g_grab_lo, g_grab_hi;
/* Font slot table — mirrors retail's `&DAT_006dcd28` array (6 inlined
 * 168-byte slots @ `0x006dcd28..0x6dd118`).  We only need the texture
 * + font handle per slot; retail's slot also holds the per-slot INI
 * state (Params, SpaceWidth, ready-flag) which is irrelevant once the
 * font is built.  Indexed by `[Font0]..[Font5]` from scripts/fonts.ini.
 *
 * Type 0 = proportional (Font0/1/2/4/5), 1 = kerning (Font3 only,
 * elgreco24), 2 = fixed (no shipped font uses this; included for
 * parity with retail's three-way dispatch in FUN_004c1230). */
enum font_kind { FONT_PROP = 0, FONT_KERN = 1, FONT_FIXED = 2 };
struct font_spec {
    const char    *path;          /* archive path of the .aim atlas    */
    int            cell_w;        /* "Params" int 1 — atlas cell width */
    int            cell_h;        /* "Params" int 2 — atlas cell height */
    int            baseline;      /* "Params" int 3 (all shipped: 0)   */
    int            space_w;       /* "SpaceWidth=" key (default 4)     */
    enum font_kind kind;          /* "Type=" key (default proportional) */
};
struct font_slot {
    void *tex;                    /* sgl_LoadMemoryTexture handle      */
    void *font;                   /* sgl_MemoryFont_Create* handle     */
};
#define OPENMARE_FONT_COUNT 6
static const struct font_spec g_font_specs[OPENMARE_FONT_COUNT] = {
    /* Source: scripts/fonts.ini (extracted via tools/extract/cpr.py
     * from p2arch0_eng.cpr).  All shipped fonts have baseline=0 and
     * use the default SpaceWidth=4; the INI exposes neither key on
     * the shipped fonts, so retail's defaults are what we use. */
    [0] = { "fonts/tiepolo_black16.aim", 15, 16, 0, 4, FONT_PROP },
    [1] = { "fonts/tiepolo_bold16.aim",  15, 16, 0, 4, FONT_PROP },
    [2] = { "fonts/tiepolo_black20.aim", 19, 20, 0, 4, FONT_PROP },
    [3] = { "fonts/elgreco24.aim",       26, 24, 0, 4, FONT_KERN },
    [4] = { "fonts/tiepolo_bold24.aim",  25, 24, 0, 4, FONT_PROP },
    [5] = { "fonts/elgreco72.aim",       80, 75, 0, 4, FONT_PROP },
};
static struct font_slot g_fonts[OPENMARE_FONT_COUNT];

/* Charset for sgl_MemoryFont_Create* — printable ASCII range (0x20..0x7E,
 * 95 chars).  Retail's PTR_DAT_006bf340 (= 0x006bf2c8 in Patrician3.exe)
 * holds the same exact string, padded out with extended-ASCII glyph
 * positions we don't use.  Each char's index here = X-offset into the
 * font atlas (src_x = cell_w * idx).  The shipped .aim atlases in
 * fonts/ have their glyphs laid out left-to-right in exactly this order. */
#define OPENMARE_FONT_CHARSET \
    " !\"#$%&'()*+,-./0123456789:;<=>?@" \
    "ABCDEFGHIJKLMNOPQRSTUVWXYZ[\\]^_`" \
    "abcdefghijklmnopqrstuvwxyz{|}~"

/* Name of the single-instance mutex.  Session-scoped (no Global\ prefix)
 * so concurrent runs under different WSL/desktop sessions don't collide;
 * within one session this catches stray .exes from a previous broken
 * dev-loop run. */
#define SINGLETON_MUTEX_NAME  "OpenMare-SingleInstance"

/* Default renderer DLL. Retail reads this from gl.cfg's [Renderer]
 * section; we'll port that parser in the next slice and replace this
 * hardcode. The retail GOG install ships "ddraw_Dll.dll" (Windows is
 * case-insensitive so the lowercase form matches just as well). */
#define DEFAULT_SGL_DLL  "ddraw_dll.dll"

/* Frame-limiter state — ports of DAT_006dccec/f0/f4/f8/fc. */
static uint32_t  g_frame_counter;   /* DAT_006dccec */
static uint32_t  g_last_elapsed_ms; /* DAT_006dccf0 */
static uint32_t  g_frame_delta_ms;  /* DAT_006dccf4 */
static uint32_t  g_total_ms;        /* DAT_006dccf8 */
static uint32_t  g_base_time_ms;    /* DAT_006dccfc */

static LRESULT CALLBACK wndproc(HWND, UINT, WPARAM, LPARAM);
static int  register_window_class(void);
static int  create_main_window(void);
static void parse_cmdline(LPSTR);
static void init_game_dir(void);
static int  acquire_singleton(void);
static void release_singleton(void);
static int  sgl_boot_hardware(void);
static int  sgl_attach_window(void);
static int  sgl_load_archives(void);
static int  sgl_load_title_assets(void);
static int  sgl_load_test_font(void);
static void sgl_shutdown(void);
static void frame_limiter(void);
static void main_loop_body(void);
static void log_line(const char *fmt, ...);
static void main_scene_push(int item, unsigned controller_va, int scene_id);
static void screen_on_click(int mx, int my);

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE hPrev, LPSTR lpCmdLine, int nCmdShow)
{
    (void)hPrev; (void)nCmdShow;
    g_hInstance = hInst;
    /* retail's CRT-start x87 CW (x87.h): before any float code runs */
    uint16_t cw0 = x87_get_cw();
    x87_set_cw(X87_RETAIL_CW);

    parse_cmdline(lpCmdLine);

    /* Port-side call tracer (no-op unless --call-trace given). */
    if (g_call_trace_path[0]) {
        call_trace_init_from_cli(g_call_trace_path,
                                 g_call_trace_frames_arr, g_call_trace_nframes);
        /* Open the boot phase as frame 0 so the bring-up chain's
         * CALL_TRACE_ENTER probes (WinMain, SGL hardware/window/archive
         * bring-up) emit — retail's emitter likewise tags pre-loop boot
         * calls frame 0 (var_frame_counter starts at 0). Without this the
         * gate stays off until the loop's first begin_frame and the whole
         * boot chain is invisible to the call-graph diff. */
        call_trace_begin_frame(0);
        /* WinMain itself — retail entry FUN_0064be10 (thunks to AfxWinMain).
         * Emitted here rather than at the function top because the gate only
         * opens on the begin_frame above. */
        CALL_TRACE_ENTER(0x0064be10);
    }

    /* Install MessageBox→stderr hook as early as possible — any modal
     * popup between here and uninstall (in shutdown) gets redirected
     * instead of blocking the process invisibly.  See dev_hooks.h. */
    if (!g_show_msgbox) {
        dev_hooks_install_messagebox();
    }

    /* Single-instance enforcement before any other setup.  This catches
     * the dev-loop foot-gun of accidentally leaving a stray .exe alive
     * from a previous SIGKILL'd run — without this, the second invocation
     * silently shadows the first, and you spend an hour wondering why
     * your changes didn't take effect.  See PROGRESS.md 2026-05-24 SGL. */
    if (!g_allow_multi && !acquire_singleton()) {
        return 2;
    }

    /* Anchor CWD + DLL search dir to the game directory so both our
     * explicit LoadLibraryA("ddraw_dll.dll") AND the SGL DLL's static
     * DDRAW.dll import resolve to the game-dir files (the SGL .DLL +
     * the DDraw→D3D9 wrapper next to it) rather than the OS ddraw.dll
     * in system32.  See init_game_dir for the full SafeDllSearchMode
     * rationale.  Reads OPENMARE_GAME_DIR from the env; nix develop
     * exports it via WSLENV with /p flag for auto WSL→Win translation.
     * Skipped if --no-cd or unset. */
    if (!g_skip_cd) init_game_dir();

    /* Load MFC42 — retail Patrician3.exe statically imports it, so
     * keeping a live handle here makes our drop-in environment more
     * representative of retail's loaded-module set.
     *
     * Tested 2026-05-24 (PROGRESS): the LoadLibrary alone did NOT
     * trigger the wrapper DDRAW.dll's CreateDevice path on the drop-in.
     * So "mfc42 is loaded" is NOT the wrapper's discriminator.  Kept
     * anyway as a passive fidelity match — gated by --no-mfc42 for A/B
     * comparison or if MFC42 is ever absent (it ships with Windows so
     * absent should be impossible in practice). */
    if (!g_skip_mfc42) {
        LoadLibraryA("mfc42.dll");
    }

    log_line("OpenMare starting (hide_window=%d, max_frames=%u)",
             g_hide_window, g_max_frames);
    log_line("x87 CW: startup 0x%04x -> retail 0x%04x", cw0, x87_get_cw());

    timeBeginPeriod(1);

    if (!register_window_class()) {
        log_line("RegisterClassA failed: %lu", GetLastError());
        timeEndPeriod(1);
        return 1;
    }

    /* SGL bring-up — mirrors the retail order:
     *   1. LoadLibrary + sgl_InitHardware  (here, before window creation)
     *   2. CreateWindowEx                  (next block)
     *   3. sgl_GetRectClipper + sgl_InitHardware_vid  (after window)
     *
     * Retail does (1) inside FUN_004bc680 (CYourApp::InitInstance), (2)
     * via FUN_004c0a20, (3) inside FUN_004bccc0.  See
     * docs/findings/sgl-renderer.md §"Per-frame render path" and
     * docs/findings/winmain-and-bootstrap.md §"InitInstance call chain".
     * Fail-soft on each step: a window-only skeleton with no renderer
     * still boots, just without a SwapBuffer cycle.  */
    /* Parse gl.cfg + game.ini before any SGL work — needs cwd already
     * anchored to the game dir (above).  Always succeeds (failures
     * silently leave defaults in place). */
    glcfg_load(&g_glcfg);
    log_line("glcfg: dll=\"%s\" fullscreen=%d force_redraw=%d use_flip=%d "
             "%dx%d@%d smp=%dHz/%dch/%db",
             g_glcfg.dll, g_glcfg.fullscreen, g_glcfg.force_redraw,
             g_glcfg.use_flip, g_glcfg.width, g_glcfg.height,
             g_glcfg.col_depth, g_glcfg.smp_rate, g_glcfg.smp_channels,
             g_glcfg.smp_bits);

    /* Resolve the render resolution from gl.cfg (config-driven), falling back
     * to the compiled default.  Everything downstream — window, swapchain,
     * viewport, clip, present, scrollmap render — keys off g_rw/g_rh. */
    g_rw = (g_glcfg.width  > 0) ? g_glcfg.width  : DEFAULT_WIDTH;
    g_rh = (g_glcfg.height > 0) ? g_glcfg.height : DEFAULT_HEIGHT;
    log_line("render resolution: %dx%d (gl.cfg Size or %dx%d default)",
             g_rw, g_rh, DEFAULT_WIDTH, DEFAULT_HEIGHT);

    if (!g_skip_sgl) {
        sgl_boot_hardware();
    }

    if (!create_main_window()) {
        log_line("CreateWindowExA failed: %lu", GetLastError());
        timeEndPeriod(1);
        return 1;
    }

    if (!g_hide_window) {
        ShowWindow(g_hwnd, SW_SHOW);
        UpdateWindow(g_hwnd);
    }

    if (g_sgl_ready) {
        /* Windowed override: the GOG ddraw.dll wrapper forces the game
         * window to a borderless desktop popup + desktop-size swapchain
         * during sgl_InitScreen (see docs/findings/gog-ddraw-wrapper.md).
         * Install our in-process IAT/vtable hook of the wrapper's window
         * + D3D9 device-creation calls so it renders 1:1 in an 800x600
         * caption window instead.  Windowed default only; --fullscreen
         * leaves the wrapper's borderless-desktop behaviour intact.
         * ddraw.dll is loaded (SGL DLL dependency) by this point; the
         * takeover happens next, in sgl_attach_window -> sgl_InitScreen. */
        if (!g_fullscreen) {
            /* Pass g_hide_window so the wrapper's D3D9 windowed path can't
             * re-show the window (skipping our own ShowWindow isn't enough —
             * see winhook.h). */
            winhook_install_ddraw_windowed(g_rw, g_rh,
                                           g_hide_window, log_line);
        }
        if (!g_skip_arc) sgl_load_archives();
        sgl_attach_window();
        if (g_sgl_archive) sgl_load_title_assets();
        if (g_sgl_archive) sgl_load_test_font();
        /* New-game-setup sub-screen draws its "Game settings" dialog text with
         * three of the loaded font slots: values + Back/Start = slot 2
         * (tiepolo_black20), field labels = slot 4 (tiepolo_bold24), the ornate
         * banner = slot 5 (elgreco72) — RE'd from the scene-3 text trace.  Set
         * once here so they're ready whichever way the screen is entered.  See
         * src/subscreen.c §"Game settings dialog text". */
        if (g_sgl_archive)
            subscreen_newgame_set_fonts(g_fonts[2].font, g_fonts[4].font,
                                        g_fonts[5].font);
        /* M1: main-menu hover overlay + hit-test mask. Loads its own assets
         * (colormap via cpr, atlas via sgl_LoadTexture); fail-soft to the
         * plain baked BG. See findings/main-menu.md. */
        if (g_sgl_archive) menu_init();
        /* Wire the menu's scene_push to the port's sub-screen entry (Single
         * Game → new-game setup); see main_scene_push + src/subscreen.c. */
        menu_set_scene_push(main_scene_push);
        /* Inc-3 Phase B: stand up the per-item two-layer scene model and point
         * its terminal raster at the SGL gold-atlas blit. The frame loop now
         * drives selection + the walk (menu_scene_*) instead of the old inline
         * menu_draw; the gold fade lives in the scene model (Inc-4). */
        menu_scene_init();
        menu_scene_set_blit(menu_gold_blit);

        /* --load-town N — dev trigger for the M2 live world-load path. The
         * drop-in doesn't yet walk the menu→new-game flow that reaches the
         * loader naturally, so this exercises the now-ported read+decode
         * chain (FUN_0058eb30 data path + navmap + .tow square) against the
         * real CPR container, the precursor to the scrollmap render. The
         * world is kept in g_world for that render; navmap/.tow are probed
         * and freed. See src/worldload.c + docs/findings/save-load.md. */
        if (g_sgl_archive && g_load_town >= 0) {
            log_line("--load-town %d: exercising the M2 live world-load path",
                     g_load_town);
            g_world_loaded = worldload_town(&g_world, g_sgl_archive,
                                            (unsigned)g_load_town, log_line);
            /* Seed the top-bar date to the new-game default so this static
             * snapshot path (--render-town, no live Start/tick) still shows
             * the historical "12.Jul 1345" instead of the zero-init epoch —
             * deliberately NOT flipping ticking_enabled: this stays the
             * frozen baked-snapshot replay it's documented as (see
             * worldtick_step's call site in main_loop_body). */
            gameworld_init_new_game(&g_gameworld);
            navmap_t nm;
            if (worldload_navmap(&nm, g_sgl_archive, log_line))
                navmap_free(&nm);
            tow_square_t sq;
            if (worldload_tow(&sq, g_sgl_archive, (unsigned)g_load_town, log_line))
                tow_square_free(&sq);
        }
    }

    /* Open the --anchor-trace JSONL sink (stderr echo happens regardless). */
    if (g_anchor_active && g_anchor_trace_path[0]) {
        g_anchor_fp = fopen(g_anchor_trace_path, "w");
        if (g_anchor_fp)
            log_line("anchor trace → %s", g_anchor_trace_path);
        else
            log_line("anchor trace: failed to open %s for writing",
                     g_anchor_trace_path);
    }

    /* Load the --input-trace segtrace + arm the replay (gated on anchors). */
    if (g_input_trace_path[0]) {
        if (input_segtrace_load(&g_segtrace, g_input_trace_path) == 0) {
            input_replay_init(&g_replay, &g_segtrace);
            g_input_trace_active = 1;
            log_line("input trace → %s (%d segments)",
                     g_input_trace_path, g_segtrace.n_segs);
        } else {
            log_line("input trace: failed to load %s", g_input_trace_path);
        }
    }

    g_base_time_ms = timeGetTime();

    /* g_max_frames=0 means "run forever"; non-zero is the harness/smoke
     * pattern that lets us exit voluntarily so stderr flushes cleanly. */
    while (!g_shutdown && (g_max_frames == 0 || g_frame_counter < g_max_frames)) {
        main_loop_body();
        /* --click: headless dev hook — synthesize one left-click at the
         * seeded cursor once the menu is up, to exercise menu_on_click
         * (Exit → quit) without a real WM_LBUTTONDOWN. */
        if (g_click_test && g_frame_counter == 5) {
            g_click_test = 0;
            screen_on_click(g_mouse_x, g_mouse_y);
        }
    }

    log_line("OpenMare exiting after %u frames (%u ms wall)",
             g_frame_counter, g_total_ms);

    call_trace_shutdown();
    if (g_anchor_fp) { fclose(g_anchor_fp); g_anchor_fp = NULL; }
    sgl_shutdown();
    timeEndPeriod(1);
    dev_hooks_uninstall_messagebox();
    release_singleton();
    return 0;
}

/* Load the SGL DLL and call sgl_InitHardware().  Sets g_sgl_ready on
 * success; leaves it 0 on any failure (caller treats that as window-only
 * mode).  Mirrors retail's FUN_004bc680. */
static int sgl_boot_hardware(void)
{
    CALL_TRACE_ENTER(0x004bc680);   /* FUN_004bc680 — InitInstance SGL bring-up */
    /* Renderer DLL name from gl.cfg (defaults to "ddraw_dll.dll" if the
     * file is absent or doesn't carry a `DLL = ...` line).  Replaces the
     * old DEFAULT_SGL_DLL hardcode. */
    const char *dll = (g_glcfg.dll[0] != '\0') ? g_glcfg.dll : DEFAULT_SGL_DLL;
    if (!sgl_load(dll)) {
        log_line("sgl_load(\"%s\") failed — continuing as window-only skeleton",
                 dll);
        return 0;
    }
    if (!sgl_InitHardware) {
        log_line("sgl_InitHardware slot is NULL");
        return 0;
    }
    int rc = ((sgl_InitHardware_fn)sgl_InitHardware)();
    if (!rc) {
        log_line("sgl_InitHardware() returned 0 — renderer init failed");
        return 0;
    }

    /* Disable screensaver + low-power-monitor activation for the
     * lifetime of the process.  Retail's FUN_004bc680 calls these
     * after sgl_InitHardware succeeds; both are unconditional and
     * SPIF_SENDCHANGE (= 2) broadcasts WM_SETTINGCHANGE.  Two reasons
     * to mirror:
     *   - The screensaver can interfere with fullscreen DDraw + steal
     *     focus from windowed-mode hosts that wrap us.
     *   - The wrapper DDRAW.dll may observe the broadcast and key its
     *     own behaviour on whether the host has performed the call
     *     (we can't tell from static analysis; cheap to do either way).
     * Both calls return non-zero on success but we don't check — they
     * silently no-op under restricted user accounts. */
    SystemParametersInfoA(SPI_SETSCREENSAVEACTIVE, 0, NULL, SPIF_SENDCHANGE);
    SystemParametersInfoA(SPI_SETLOWPOWERACTIVE,   0, NULL, SPIF_SENDCHANGE);

    log_line("sgl_InitHardware() ok");
    g_sgl_ready = 1;
    return 1;
}

/* Wire the main window into the SGL renderer.  Mirrors retail's
 * FUN_004bb520 + FUN_004bccc0 first-call branch (the one taken when
 * DAT_006dccc0 == 0):
 *
 *   1. sgl_GetRectClipper()                          → render target
 *   2. sgl_InitScreen(hwnd, windowed, 0, &width_h)   → bind hwnd + mode
 *   3. sgl_SetScreenDimensions(0, 0, w, h, 1.0, 1000.0) → viewport / projection
 *
 * NOTE: the function the engine calls is sgl_InitScreen (slot 0x006da99c
 * via thunk FUN_004bb590), NOT sgl_InitHardware_vid (slot 0x006da9a4).
 * The first attempt at this port confused them via X-macro index
 * arithmetic — the X-macro order is the resolution iteration order, not
 * the .data slot order, so adjacent slots aren't adjacent in the X-macro.
 * Cross-check with tools/analyze/dump_sgl_table.py.
 *
 * Leaves g_render_target NULL on any failure; main loop's SGL block is
 * skipped in that case. */
static int sgl_attach_window(void)
{
    CALL_TRACE_ENTER(0x004bccc0);   /* FUN_004bccc0 — post-window SGL screen init */
    if (!sgl_GetRectClipper || !sgl_InitScreen || !sgl_SetScreenDimensions) {
        log_line("sgl_GetRectClipper / sgl_InitScreen / sgl_SetScreenDimensions slot is NULL");
        return 0;
    }
    g_render_target = ((sgl_GetRectClipper_fn)sgl_GetRectClipper)();
    if (!g_render_target) {
        log_line("sgl_GetRectClipper() returned NULL");
        return 0;
    }

    /* arg 2: the "fullscreen" flag.  Retail hard-codes DAT_006dcb90 = 1
     * in InitInstance just before sgl_InitHardware, which means retail
     * defaults to fullscreen; gl.cfg doesn't override it (the shipped
     * GOG gl.cfg has only TextureCacheSize, no Renderer section).  Our
     * drop-in deviates to windowed-default per the drop-in policy in
     * docs/archive/PLAN.md §3, so we pass 0 here.  Confirmed by the "setdisplaymode
     * failed" DDraw error that fires when we pass 1 — fullscreen needs
     * an exclusive cooperative-level our window isn't configured for.
     *
     * arg 3: a flags / cache field set by FUN_004bc010 (gl.cfg parser,
     * not yet ported).  Retail's gl.cfg only specifies TextureCacheSize
     * = 48000000 (= 0x2DC6C00); the parser may also push this into the
     * settings struct.  Starting with 0 — bump to 48000000 if the DLL
     * complains about texture allocation. */
    /* dims[] is 4 ints: width, height, bpp, refresh-Hz.  sgl_InitScreen
     * reads all four and writes them into the screen object (+0x58/+0x5c
     * /+0x60/+0x64).  Passing a 2-element array left bpp + Hz reading
     * uninitialised stack — surfaced by initscreen_window_probe.py on
     * the drop-in (screen.field_60_bpp came back as 0x323 garbage).
     *
     * bpp MUST come from gl.cfg (col_depth = 32 in the GOG install,
     * matching retail's actual display).  Hardcoding 16 here selected a
     * 16-bit secondary-surface blend path in the SGL rasterizer that
     * cannot composite the 32-bit RGBA cursor: source-alpha lands as
     * either an opaque box or a colourless white silhouette regardless of
     * the +0x37 blend index (see findings/sgl-renderer.md §"Texture
     * blend-mode byte" + engine-quirks #22).  At 32 bpp the source-alpha
     * path (blend index 3) composites the cursor correctly. */
    int bpp = (g_glcfg.col_depth > 0) ? g_glcfg.col_depth : 32;
    int wh[4] = { g_rw, g_rh, bpp, 60 };
    /* sgl_InitScreen fullscreen arg (PROGRESS pm70 — the 565 fix).
     *
     * RETAIL always passes fullscreen=1 (DAT_006dcb90), which drives the SGL
     * mode-set chain (FUN_050250e0) to RestoreDisplayMode + SetDisplayMode at
     * the requested bpp under an EXCLUSIVE DDraw cooperative level — so the GOG
     * wrapper hands the SGL a 32-bit DirectDraw back surface and the present is
     * 888.  Retail's *windowing* comes entirely from the wrapper override
     * (force_windowed / our winhook forcing the D3D9 device Windowed=1), NOT
     * from this arg — bbfmt-retail proves retail at fullscreen=1 + force_windowed
     * still grabs 888.
     *
     * The port previously passed fullscreen=0, taking the SGL's normal-
     * cooperative path: the wrapper then hands it a 16-bit 565 emulated surface
     * (GetSurfaceDesc on back_buffer+0x48: RGBBitCount=16, 565 masks) and the
     * Blt_RC composite truncates the 888 secondary → the port-wide "565 gap"
     * (the 2D render itself is 888-faithful; see render-565-quantization.md).
     *
     * So: mirror retail — pass 1 whenever the winhook is providing windowing
     * (windowed default) OR true fullscreen.  A real display-mode change can't
     * happen because the winhook pins the D3D9 device to Windowed=1.  Gate it
     * behind --sgl-coop-windowed=0 (g_sgl_coop_fs) for A/B. */
    int initscreen_fs = g_fullscreen ? 1 : g_sgl_coop_fs;
    int rc = ((sgl_InitScreen_fn)sgl_InitScreen)(
        g_hwnd, initscreen_fs, /*flags*/ 0, wh);
    if (!rc) {
        log_line("sgl_InitScreen(hwnd=%p, fullscreen=%d, flags=0, %dx%d)"
                 " returned 0", (void *)g_hwnd, initscreen_fs, wh[0], wh[1]);
        g_render_target = NULL;
        return 0;
    }

    /* M0b diagnostic (PROGRESS 2026-05-29): sgl_InitScreen returns the
     * Screen object pointer (as int).  Dump the fields that decide the
     * WS_POPUP-takeover hypothesis — screen+0x50 (the "fullscreen" flag
     * the activate gate reads, FUN_05024cb0), +0x58/+0x5c (back-buffer
     * dims), +0x60 (bpp) — plus the OS window's style + rect right after
     * the call.  The user reports a borderless desktop-sized window with
     * the 800x600 BG in the top-left; this pins which field drives it.
     * Frida's spawn-time hook (initscreen_window_probe.py) wouldn't fire
     * on the drop-in, so we read it from inside instead. */
    {
        unsigned char *screen = (unsigned char *)(uintptr_t)(unsigned)rc;
        unsigned f50 = *(unsigned *)(screen + 0x50);
        unsigned f58 = *(unsigned *)(screen + 0x58);
        unsigned f5c = *(unsigned *)(screen + 0x5c);
        unsigned f60 = *(unsigned *)(screen + 0x60);
        LONG style = GetWindowLongA(g_hwnd, GWL_STYLE);
        LONG exst  = GetWindowLongA(g_hwnd, GWL_EXSTYLE);
        RECT wr = {0};
        GetWindowRect(g_hwnd, &wr);
        log_line("M0b probe: screen=%p +0x50(full)=%#x +0x58(w)=%u "
                 "+0x5c(h)=%u +0x60(bpp)=%u", screen, f50, f58, f5c, f60);
        log_line("M0b probe: GWL_STYLE=%#010lx (WS_POPUP=%d WS_CAPTION=%d) "
                 "GWL_EXSTYLE=%#010lx rect=(%ld,%ld)-(%ld,%ld) =%ldx%ld",
                 (unsigned long)style,
                 (style & (LONG)0x80000000) != 0,
                 (style & 0x00C00000) == 0x00C00000,
                 (unsigned long)exst,
                 wr.left, wr.top, wr.right, wr.bottom,
                 wr.right - wr.left, wr.bottom - wr.top);

        /* M3 565-probe (PROGRESS pm70): the grab + present read the screen's
         * back_buffer (screen+0x6c), NOT the 32-bit secondary the 2D render
         * lands on.  back_buffer::Blt_RC (FUN_05003c50) composites the 888
         * secondary into it via AIM_CONVERT_RAW, whose DEST format is the
         * back_buffer object's static +0x24(bpp)/+0x25(fmt) — so if those say
         * 16-bit the 888 render is truncated to 565 at composite time (the
         * port-wide "565 gap").  Dump the back_buffer geometry + the SGL
         * display-mode flags (DAT_05080bd8 desktop-mode, DAT_05080bf8 bpp
         * override) to pin which knob leaves it 16-bit.  See
         * findings/render-565-quantization.md §"the back_buffer depth lever". */
        {
            void *bb = *(void **)(screen + 0x6c);
            if (bb) {
                unsigned char *b = (unsigned char *)bb;
                log_line("M3 bb-probe: back_buffer=%p +0x20(w)=%u +0x22(h)=%u "
                         "+0x24(bpp)=%u +0x25(fmt)=%u +0x28(stride)=%u +0x04(tag)=%#x",
                         bb, *(unsigned short *)(b + 0x20),
                         *(unsigned short *)(b + 0x22), b[0x24], b[0x25],
                         *(unsigned *)(b + 0x28), *(unsigned *)(b + 0x04));
                /* The SGL object's +0x24 is its NOMINAL bpp; the surface that's
                 * actually composited-into + presented is the wrapper DDraw
                 * surface at back_buffer+0x48 (DAT_050889b0).  Query its REAL
                 * pixel format via IDirectDrawSurface7::GetSurfaceDesc (vtable
                 * slot 22 = +0x58) — this is the decisive read: retail presents
                 * 888 (32-bit ddsurf), the port 565 (16-bit), per the UPDSURF
                 * 565-sig delta (findings/render-565-quantization.md Lever #2). */
                void *dds = *(void **)(b + 0x48);
                if (dds) {
                    unsigned char desc[0x6c];
                    memset(desc, 0, sizeof desc);
                    *(unsigned *)desc = 0x6c;   /* DDSURFACEDESC2.dwSize */
                    void **vt = *(void ***)dds;
                    long hr = ((long(__stdcall *)(void *, void *))vt[22])(dds, desc);
                    /* ddpfPixelFormat @ +0x48: dwFlags+0x4c, dwRGBBitCount+0x54,
                     * R/G/B masks +0x58/+0x5c/+0x60; dims dwHeight+0x08 W+0x0c. */
                    log_line("M3 bb-probe: ddsurf=%p hr=%#lx GetSurfaceDesc "
                             "%ux%u RGBBitCount=%u pf.flags=%#x "
                             "Rmask=%#x Gmask=%#x Bmask=%#x", dds, hr,
                             *(unsigned *)(desc + 0x0c), *(unsigned *)(desc + 0x08),
                             *(unsigned *)(desc + 0x54), *(unsigned *)(desc + 0x4c),
                             *(unsigned *)(desc + 0x58), *(unsigned *)(desc + 0x5c),
                             *(unsigned *)(desc + 0x60));
                } else {
                    log_line("M3 bb-probe: back_buffer+0x48 (ddsurf) is NULL");
                }
            } else {
                log_line("M3 bb-probe: back_buffer (screen+0x6c) is NULL");
            }
            unsigned char *mb = (unsigned char *)sgl_module_base();
            if (mb)
                log_line("M3 bb-probe: DAT_05080bd8(desktop?)=%#x "
                         "DAT_05080bf8(bpp-ovr)=%#x DAT_05080b94(modeidx)=%#x",
                         *(unsigned *)(mb + 0x80bd8),
                         *(unsigned *)(mb + 0x80bf8),
                         *(unsigned *)(mb + 0x80b94));
        }
    }
    ((sgl_SetScreenDimensions_fn)sgl_SetScreenDimensions)(
        0, 0, g_rw, g_rh, 1.0f, 1000.0f);
    log_line("sgl_attach_window ok — rt=%p, %dx%d",
             g_render_target, wh[0], wh[1]);

    /* M0b — true 800x600 windowed mode is NOT achievable here by us
     * restyling/resizing the window after sgl_InitScreen.  The window is
     * owned by the GOG ddraw.dll wrapper, which during its DirectDraw
     * setup forces the game window to a borderless WS_POPUP at the full
     * desktop size and PINS it (a post-hoc SetWindowLong/SetWindowPos
     * from us returns success but is reverted — the wrapper's window
     * subclass + D3D9 device hold the geometry).  Full RE in
     * docs/findings/gog-ddraw-wrapper.md: the takeover is gated on
     * GetClassNameA(hwnd) != "VideoRenderer" (a DirectShow special-case),
     * so the game window always gets borderless'd; the dxcfg.ini
     * display/presentation keys are read but don't decorate the game
     * window in this wrapper build.  The proven route to a real window is
     * to intercept the wrapper's own SetWindowLongA/SetWindowPos calls
     * (and size the swapchain to 800x600) — a hook, not a post-hoc fixup.
     * Tracked as a milestone-0b decision; not wired in yet. */
    return 1;
}

/* Port of retail's FUN_004bc880 — load the 2D sprite archives and hand
 * the resulting container to the SGL DLL via sgl_SetArchive.
 *
 * Retail:
 *   container = arc_CreateContainerEx("sgl2d", 1);
 *   for (i = 0; ; i++) {
 *       sprintf(buf, "p2arch%d_eng.cpr", i);
 *       if (!arc_AppendArchive(container, buf)) break;
 *   }
 *   if (no archives appended) { sgl_SetArchive(0); arc_ReleaseContainer(container); }
 *   else                      { sgl_SetArchive(container); }
 *
 * The format string "p2arch%d_eng.cpr" is at VA 0x006bef10 in retail
 * (caller passes a pointer to it via [ebx+ecx-derived] — see asm at
 * 0x004638a3 `push ecx` immediately before `call 0x4bc880`).  On the
 * shipped GOG install this matches `p2arch0_eng.cpr` + `p2arch1_eng.cpr`
 * sitting in the game dir.
 *
 * Fail-soft: missing archiver.dll, missing sgl_SetArchive slot, or zero
 * archives loaded all leave g_sgl_archive at 0 and continue.  Retail
 * itself tolerates the zero-archives case (calls sgl_SetArchive(0)),
 * so absence of CPRs is not fatal to renderer init. */
static int sgl_load_archives(void)
{
    CALL_TRACE_ENTER(0x004bc880);   /* FUN_004bc880 — archive (cpr) loader */
    if (!arc_load("archiver.dll")) {
        return 0;
    }
    int container = arc_CreateContainerEx("sgl2d", 1);
    if (!container) {
        log_line("arc_CreateContainerEx(\"sgl2d\", 1) returned 0");
        return 0;
    }
    int appended = 0;
    char buf[MAX_PATH];
    for (int i = 0; ; i++) {
        snprintf(buf, sizeof(buf), "p2arch%d_eng.cpr", i);
        if (!arc_AppendArchive(container, buf)) break;
        appended++;
    }
    if (appended == 0) {
        log_line("arc_AppendArchive found no p2arch*_eng.cpr — releasing container");
        if (sgl_SetArchive) ((sgl_SetArchive_fn)sgl_SetArchive)(0);
        arc_ReleaseContainer(container);
        return 0;
    }
    if (!sgl_SetArchive) {
        log_line("sgl_SetArchive slot is NULL — archive loaded but not registered");
        arc_ReleaseContainer(container);
        return 0;
    }
    ((sgl_SetArchive_fn)sgl_SetArchive)(container);
    g_sgl_archive = container;
    log_line("sgl_load_archives ok — %d archive(s) in container %d",
             appended, container);
    return 1;
}

/* Mirror of retail's renderer-shutdown sequence: sgl_ShotDown (slot
 * 0x006da884) then unload the DLL.  Idempotent — safe even when the
 * SGL bring-up never succeeded. */
static void sgl_shutdown(void)
{
    if (ingame_render_active()) { worldrender_shutdown(); minimap_shutdown(); }
    if (g_world_loaded) {     /* --load-town: release the held town world */
        world_free(&g_world);
        g_world_loaded = 0;
    }
    if (g_worldstate_loaded) {  /* --load-missav: release the loaded sim state */
        worldstate_free(&g_worldstate);
        g_worldstate_loaded = 0;
    }
    menu_shutdown();          /* free the CPU colormap (atlas is renderer-owned) */
    subscreen_newgame_shutdown();  /* drop the sub-screen BG handle (renderer-owned) */
    if (g_input_trace_active) input_segtrace_free(&g_segtrace);
    cpr_unload();
    if (g_sgl_ready && sgl_FreeFont) {
        for (int i = 0; i < OPENMARE_FONT_COUNT; i++) {
            if (g_fonts[i].font) {
                ((sgl_FreeFont_fn)sgl_FreeFont)(g_fonts[i].font);
                g_fonts[i].font = NULL;
            }
        }
    }
    if (g_sgl_ready && sgl_ShotDown) {
        ((sgl_ShotDown_fn)sgl_ShotDown)();
    }
    g_render_target = NULL;
    g_sgl_ready     = 0;
    g_sgl_archive   = 0;
    sgl_unload();
    arc_unload();
}

/* Load the three textures named by docs/findings/winmain-and-bootstrap.md
 * §"Title-screen render spec".  We use sgl_LoadTexture (slot-indexed)
 * rather than retail's sgl_LoadMemoryTexture (cache-keyed) — both paths
 * land on the same texture-build worker inside the SGL DLL; the slot
 * version returns a pointer we keep ourselves, no need to mimic retail's
 * (key_a, key_b) cache shape.  Slots 0/1 are chosen arbitrarily — we
 * never use sgl_GetTexture to look them back up.
 *
 * Fail-soft: BG load failure leaves the per-frame draw block emitting
 * a black background (the SGL DLL's ClearBuffer color), cursor failure
 * just hides the cursor.  Neither is fatal to the harness. */
static int sgl_load_title_assets(void)
{
    if (!sgl_LoadTexture) {
        log_line("sgl_LoadTexture slot is NULL — title-screen assets skipped");
        return 0;
    }
    g_tex_bg     = ((sgl_LoadTexture_fn)sgl_LoadTexture)(
        "images/options/Hauptmenu.jpg", 0, 0);
    /* Cursor: load with flags=1 to engage the SGL DLL's texture
     * alpha-init path — the ctor (FUN_05013500 @ 0x5013500) runs
     * `if ((this[0x37] == 0) && (flags & 1)) vtable[12](1);`, leaving
     * the blend-mode byte at +0x37 = 1 ("opaque, alpha discarded").
     * The blit-worker (FUN_05014740) reads +0x37 per draw and indexes a
     * per-surface-format blend routine; we override it to select
     * source-alpha so the feather's transparent border shows the BG.
     *
     * The correct index is surface-format-dependent.  At the 32-bpp
     * secondary surface (gl.cfg col_depth=32 → sgl_attach_window), index
     * 3 is true source-alpha and composites the 40×40 RGBA cursor
     * pixel-perfect.  (The earlier "index 2" reading was taken at an
     * uninitialised bpp and does not reproduce: at 32 bpp index 2 is an
     * opaque box, and at 16 bpp neither index composites correctly —
     * index 3 there loses all colour to a white silhouette.  See
     * engine-quirks #22 + findings/sgl-renderer.md.) */
    g_tex_cursor = ((sgl_LoadTexture_fn)sgl_LoadTexture)(
        "images/feder0003.tga", 1, 1);
    if (g_tex_cursor) {
        ((unsigned char *)g_tex_cursor)[0x37] = 3; /* additive @ 32bpp — closest the EXE blit can do; see cursor draw note */
    }
    log_line("title-screen assets: bg=%p cursor=%p", g_tex_bg, g_tex_cursor);
    return g_tex_bg != NULL;
}

/* Port of retail's FUN_004c1230 (per-font init), collapsed to one slot.
 * Brackets the LoadMemoryTexture call in sgl_SetArchive(g_sgl_archive)
 * + restore (mirrors retail's FUN_004bca00), then dispatches to one of
 * sgl_MemoryFont_Create{Proportional,Kerning,Fixed} based on the spec's
 * `kind` field — see docs/findings/sgl-renderer.md §"Font loader".
 *
 * Returns 1 on success, 0 on any failure (leaves the slot's tex/font
 * NULL).  Failure of a single slot is non-fatal — the outer loader
 * just skips that slot.
 *
 * mode=3 is retail's hardcode for .aim font atlases (see
 * sgl_LoadMemoryTexture asm at ddraw_Dll.dll RVA 0x1ce00 — arg2 reaches
 * FUN_0501de60 as the texture-build format flag).
 *
 * 6-arg Create call: without arg5/6 the SGL impl reads garbage stack
 * bytes (it pops 0x18, not 0x10) and width-scanner produces scrambled
 * widths.  See sgl.h note. */
static int sgl_load_font_slot(int idx)
{
    const struct font_spec *spec = &g_font_specs[idx];
    struct font_slot *slot = &g_fonts[idx];

    int prior = ((sgl_SetArchive_fn)sgl_SetArchive)(g_sgl_archive);
    void *tex = ((sgl_LoadMemoryTexture_fn)sgl_LoadMemoryTexture)(spec->path, 3);
    ((sgl_SetArchive_fn)sgl_SetArchive)(prior);
    if (!tex) {
        log_line("sgl_load_font_slot[%d]: sgl_LoadMemoryTexture(\"%s\")"
                 " returned NULL", idx, spec->path);
        return 0;
    }
    slot->tex = tex;

    void *font = NULL;
    switch (spec->kind) {
    case FONT_PROP:
        font = ((sgl_MemoryFont_CreateProportional_fn)
                sgl_MemoryFont_CreateProportional)(
            OPENMARE_FONT_CHARSET, tex, spec->cell_w, spec->cell_h,
            spec->baseline, spec->space_w);
        break;
    case FONT_KERN:
        font = ((sgl_MemoryFont_CreateKerning_fn)
                sgl_MemoryFont_CreateKerning)(
            OPENMARE_FONT_CHARSET, tex, spec->cell_w, spec->cell_h,
            spec->baseline, spec->space_w);
        break;
    case FONT_FIXED:
        /* 5-arg Create — fixed uses `advance` instead of (baseline,
         * space_width).  No shipped font uses this; keeps parity with
         * retail's three-way dispatch. */
        font = ((sgl_MemoryFont_CreateFixed_fn)
                sgl_MemoryFont_CreateFixed)(
            OPENMARE_FONT_CHARSET, tex, spec->cell_w, spec->cell_h,
            spec->space_w);
        break;
    }
    if (!font) {
        log_line("sgl_load_font_slot[%d]: Create%s returned NULL "
                 "(tex=%p, %dx%d)", idx,
                 spec->kind == FONT_PROP  ? "Proportional" :
                 spec->kind == FONT_KERN  ? "Kerning"      : "Fixed",
                 tex, spec->cell_w, spec->cell_h);
        return 0;
    }
    slot->font = font;
    return 1;
}

/* Mirror of retail's inline font loop in FUN_00463240 (InitInstance,
 * lines 257–263): iterate `&DAT_006dcd28` with 168-byte stride and
 * call the per-font init for each slot.  Our slot table is denser
 * (just `{tex, font}` per entry instead of the full 168-byte INI-state
 * blob) because the slot is read-only post-init.
 *
 * Returns the number of successfully-loaded slots.  Zero means none
 * of the fonts are usable; main_loop_body's text-draw block is
 * keyed off whether g_fonts[N].font is non-NULL. */
static int sgl_load_test_font(void)
{
    if (!sgl_SetArchive || !sgl_LoadMemoryTexture ||
        !sgl_MemoryFont_CreateProportional ||
        !sgl_MemoryFont_CreateKerning ||
        !sgl_MemoryFont_CreateFixed ||
        !sgl_SetFont || !sgl_DrawText) {
        log_line("sgl_load_test_font: required font slot is NULL");
        return 0;
    }
    int loaded = 0;
    for (int i = 0; i < OPENMARE_FONT_COUNT; i++) {
        if (sgl_load_font_slot(i)) loaded++;
    }
    log_line("sgl_load_test_font: %d/%d slots loaded", loaded, OPENMARE_FONT_COUNT);
    return loaded;
}

/* Acquire a session-scoped named mutex so only one openmare-*.exe runs
 * at a time.  On failure (i.e. another instance is alive), print a loud,
 * actionable error and return 0 — the caller exits.  This is gated by
 * --allow-multi, which is the escape hatch for the rare case of running
 * two instances on purpose. */
static int acquire_singleton(void)
{
    g_singleton_mutex = CreateMutexA(NULL, TRUE, SINGLETON_MUTEX_NAME);
    DWORD err = GetLastError();
    if (!g_singleton_mutex) {
        log_line("FATAL: CreateMutexA(\"%s\") failed: %lu",
                 SINGLETON_MUTEX_NAME, err);
        return 0;
    }
    if (err == ERROR_ALREADY_EXISTS) {
        log_line("FATAL: another OpenMare instance is already running.");
        log_line("  mutex \"%s\" is held — usually a stray .exe from a",
                 SINGLETON_MUTEX_NAME);
        log_line("  previous broken dev-loop run (SIGKILL leaves Windows");
        log_line("  processes orphaned via WSLInterop).");
        log_line("  find it:   tasklist.exe /v | grep -i openmare");
        log_line("  kill it:   taskkill.exe /F /IM openmare-debug.exe");
        log_line("             taskkill.exe /F /IM openmare.exe");
        log_line("             taskkill.exe /F /PID <pid>");
        log_line("  override:  pass --allow-multi (only if you really want");
        log_line("             two copies running at once).");
        CloseHandle(g_singleton_mutex);
        g_singleton_mutex = NULL;
        return 0;
    }
    return 1;
}

static void release_singleton(void)
{
    if (g_singleton_mutex) {
        ReleaseMutex(g_singleton_mutex);
        CloseHandle(g_singleton_mutex);
        g_singleton_mutex = NULL;
    }
}

/* sgl_GrabScreen(2,0) writes Grab_NNNN.bmp into <cwd>/grabs/ with an
 * SGL-internal index we can't predict, so to produce a label-addressable
 * artifact (anchor_<label>.bmp) we grab, then find the just-written newest
 * grabs\\*.bmp and copy it. `label` NULL = raw grab only (the legacy
 * --grab-frame path). Returns the sgl_GrabScreen rc (0 = ok). */
static int grab_screen_to(const char *basename)
{
    if (!sgl_GrabScreen) return -1;
    CreateDirectoryA("grabs", NULL);
    int rc = ((sgl_GrabScreen_fn)sgl_GrabScreen)(2, 0);
    if (rc != 0 || basename == NULL) return rc;

    /* Find the newest grabs\Grab_*.bmp (the one SGL just wrote) and copy it
     * to a stable, harness-collectable name. We match only Grab_*.bmp so our
     * own anchor_/seq_ copies from earlier frames never shadow it. */
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA("grabs\\Grab_*.bmp", &fd);
    if (h == INVALID_HANDLE_VALUE) {
        log_line("grab: '%s' — no grabs\\Grab_*.bmp after GrabScreen", basename);
        return rc;
    }
    char newest[MAX_PATH + 16] = {0};
    FILETIME best = {0, 0};
    do {
        if (CompareFileTime(&fd.ftLastWriteTime, &best) >= 0) {
            best = fd.ftLastWriteTime;
            snprintf(newest, sizeof newest, "grabs\\%s", fd.cFileName);
        }
    } while (FindNextFileA(h, &fd));
    FindClose(h);

    if (newest[0]) {
        char dst[MAX_PATH];
        snprintf(dst, sizeof dst, "grabs\\%s", basename);
        if (CopyFileA(newest, dst, FALSE))
            log_line("grab: captured %s (from %s)", dst, newest);
        else
            log_line("grab: CopyFileA(%s → %s) failed (err %lu)",
                     newest, dst, GetLastError());
    }
    return rc;
}

/* Anchor-relative capture: grabs/anchor_<label>.bmp. `label` NULL = raw
 * sgl_GrabScreen only (legacy --grab-frame path). */
static int grab_screen_labeled(const char *label)
{
    if (label == NULL) return grab_screen_to(NULL);
    char name[64];
    snprintf(name, sizeof name, "anchor_%s.bmp", label);
    return grab_screen_to(name);
}

/* Inject one replayed segtrace row into the port's input path — the port-side
 * mirror of the retail agent's input_via_globals replay (findings/input-trace.md).
 * Mouse coords come from lParam (CLIENT space), which == the port's 800x600 menu
 * logical space because the menu traces were recorded windowed at 800x600;
 * pt_x/pt_y (screen coords) vary with the window offset and are not used. The
 * actions mirror wndproc: a move updates the tracked cursor (the per-frame
 * hit-test latches the gold from it), a left-down dispatches the click. */
/* Port's scene_push handler, registered with the menu (menu_set_scene_push):
 * the seam where an activated menu item enters its sub-screen.  Mirrors retail
 * FUN_0042f4f0's jump-table → scene_push(controller, sceneId).  Today only
 * scene 3 (Single Game / new-game setup) is renderable; the others are logged
 * with their recovered target so the trace still shows the intended hop. */
static void main_scene_push(int item, unsigned controller_va, int scene_id)
{
    if (scene_id == SCREEN_SUBSCREEN_NEWGAME) {     /* 3 = Single Game */
        if (subscreen_newgame_init()) {
            g_screen = SCREEN_SUBSCREEN_NEWGAME;
            log_line("scene_push: item %d → SUBSCREEN (New-Game setup, "
                     "scene 3)", item);
        } else {
            log_line("scene_push: scene 3 BG failed to load — staying on menu");
        }
        return;
    }
    log_line("scene_push: item %d → scene %d controller [0x%06x] — sub-screen "
             "not ported (stub)", item, scene_id, controller_va);
}

/* Start button → load the new-game world and enter the in-game scrollmap.
 * Retail runs the Single-Game controller's Start handler — the new-game
 * orchestrator FUN_00498760 (docs/findings/save-load.md) — which loads the
 * world and pushes the in-game scene.  We don't reconstruct that controller;
 * we load the SAME world via the ported reader (worldload_town, town 0 =
 * Lübeck, the new-game start) and switch to SCREEN_INGAME, which the render
 * loop draws via the already-verified render_town_dev path (town-0 framing,
 * scroll 48,59 — findings/verified-parity.md).  This retires forced_state for
 * the menu round-trip: the port now replays MAIN_MENU → SUBSCREEN → INGAME on
 * its own.  The world load is synchronous (like retail's frame-336 load
 * burst); the anchor-gated replay is turbo-immune, so the INGAME segment just
 * waits on the (now port-emitted) INGAME anchor. */
/*
 * --load-missav N: boot the SIM from the shipped mission scenario
 * missav\N.pat — the M3 save chain (savegame_decompress + the worldsave
 * seven-block walk, quirks #90-#95) through the worldstate adapter.
 * Replaces the new-game tick/counts seed with the LOADED world: real
 * towns/merchants/offices arrays, the loaded sim tick (mission 1 decodes
 * to 13 May 1300 — the top-bar date will show it), and a live economy
 * the trade ops can execute against. The terrain render stays town-0
 * (the mission's town-id → terrain-index remap, retail DAT_006de4e0, is
 * still the M2 integration tail's job). Returns 1 on success.
 */
static int load_missav_state(int n)
{
    char name[64];
    void *raw = NULL;
    int rawlen = 0;
    uint8_t *dec = NULL;
    size_t declen = 0;
    int ok;

    snprintf(name, sizeof(name), "missav/%d.pat", n);
    if (!arc_read_member(g_sgl_archive, name, &raw, &rawlen)) {
        snprintf(name, sizeof(name), "missav\\%d.pat", n);
        if (!arc_read_member(g_sgl_archive, name, &raw, &rawlen)) {
            log_line("--load-missav %d: member not found in the archive", n);
            return 0;
        }
    }
    ok = savegame_decompress(raw, (size_t)rawlen, &dec, &declen);
    free(raw);
    if (!ok) {
        log_line("--load-missav %d: savegame_decompress failed", n);
        return 0;
    }
    ok = worldstate_from_pat(&g_worldstate, dec, declen);
    free(dec);
    if (!ok) {
        log_line("--load-missav %d: worldstate_from_pat failed", n);
        return 0;
    }
    g_worldstate_loaded = 1;
    g_gameworld = g_worldstate.gw;   /* struct copy; arrays owned by g_worldstate */
    {
        gameworld_date_t d = gameworld_date_from_tick(g_gameworld.tick);
        log_line("--load-missav %d: v%#x, %u towns / %u merchants / %u offices, "
                 "%u ships / %u convoys, tick %u = %u-%02u-%02u",
                 n, g_worldstate.ver, g_gameworld.town_count,
                 g_gameworld.merchant_count, g_gameworld.offices_count,
                 g_worldstate.ships.ships_size, g_worldstate.ships.convoys_size,
                 g_gameworld.tick, d.year, (unsigned)d.month + 1,
                 (unsigned)d.day);
        log_line("--load-missav %d: merchant 0 gold %d; town 0 grain stock %d, "
                 "10 barrels cost %d gold (the live loaded economy)",
                 n, g_worldstate.tmerch[0].gold, g_worldstate.econ[0].stock[0],
                 econ_price_buy(0, &g_worldstate.econ[0], 2000));
    }
    /* Top-bar gold <- the loaded player merchant. PLAYER-ID ASSUMPTION:
     * merchant 0 — retail resolves the local player from the save
     * DESCRIPTOR's 8-slot table (FUN_0043d030 reads desc+0x1d4/+0x204
     * -> DAT_006dfc14), which the port doesn't parse yet; the shipped
     * single-player missions put the human in slot 0. */
    if (g_gameworld.merchant_count > 0)
        worldrender_set_money_live(g_worldstate.tmerch[0].gold);

    /* Wire the daily economy tick (FUN_005315c0) + the merchant office-presence
     * tracker (FUN_00535450) to the loaded world so both evolve as the sim
     * clock advances. The hooks (g_worldtick_hooks.fn_005315c0/fn_00535450)
     * read this exact gameworld_t (+ the loaded mtrack state). */
    econ_tick_bind(&g_gameworld);
    mtrack_bind(&g_gameworld, &g_worldstate.mtrack);

    /* --econ-warp N: fast-forward N game-days of the economy at boot (a
     * headless-verifiable demonstration — the live tick advances only ~468
     * ms/tick, i.e. ~2 min real-time per game-day). Mirrors the dispatcher's
     * once-per-day case-0 firing: step the tick to each successive 256-tick
     * day boundary and run the economy tick with is_new_week = tick%1792==0. */
    if (g_econ_warp > 0 && g_gameworld.town_count > 0) {
        uint8_t *m0 = g_worldstate.merchants_raw;   /* merchant 0 turnover +0x4a4 */
        int32_t before = 0, after = 0;
        uint32_t t = g_gameworld.tick;
        int day;
        memcpy(&before, m0 + 0x4a4, 4);
        for (day = 0; day < g_econ_warp; day++) {
            t = (t / 256u + 1u) * 256u;             /* next day boundary */
            g_gameworld.tick = t;
            econ_tick_case0(&g_gameworld, (t % 1792u) == 0);
            /* the office-presence tracker is the same case-0 slot, run right
             * after the economy (retail order: fn_005315c0 then fn_00535450). */
            mtrack_daily(&g_gameworld, &g_worldstate.mtrack, t);
        }
        memcpy(&after, m0 + 0x4a4, 4);
        {
            gameworld_date_t d = gameworld_date_from_tick(g_gameworld.tick);
            log_line("--econ-warp %d: ran %d game-days -> %u-%02u-%02u; "
                     "merchant 0 turnover %d -> %d (+%d from office income)",
                     g_econ_warp, g_econ_warp, d.year, (unsigned)d.month + 1,
                     (unsigned)d.day, before, after, after - before);
        }
        /* keep the top-bar gold readout in step with the warped state */
        worldrender_set_money_live(g_worldstate.tmerch[0].gold);
    }
    return 1;
}

static void enter_ingame_from_subscreen(void)
{
    if (!g_world_loaded) {
        if (!g_sgl_archive) {
            log_line("Start: SGL archive not ready — holding at SUBSCREEN");
            return;
        }
        log_line("Start → loading new-game world (town 0)");
        g_world_loaded = worldload_town(&g_world, g_sgl_archive, 0u, log_line);
        if (g_world_loaded) {
            /* M3: seed GAME_WORLD's tick to the confirmed new-game epoch
             * (docs/findings/game-world-tick.md §"The new-game epoch,
             * RESOLVED") and flip ticking on — retail's STATIC_OPERATIONS
             * +0x914 flips 0→1 exactly at the INGAME frame (pm77). */
            gameworld_init_new_game(&g_gameworld);
            static_operations_init(&g_static_ops);
            g_static_ops.ticking_enabled = 1;
            log_line("gameworld: tick seeded to %u (new-game epoch, "
                     "STARTJAHR=1345 default), ticking enabled",
                     g_gameworld.tick);

            /* --load-missav N: swap the new-game seed for the LOADED
             * mission state (tick + counts + the packed record arrays).
             * Ticking stays enabled; the date/tick now advance from the
             * mission's start instant. */
            if (g_load_missav >= 0 && !g_worldstate_loaded)
                load_missav_state(g_load_missav);
        }
    }
    if (g_world_loaded) {
        g_screen = SCREEN_INGAME;
        log_line("Start → SUBSCREEN→INGAME (world loaded; live menu round-trip, "
                 "no forced_state)");
    } else {
        log_line("Start: world load failed — holding at SUBSCREEN");
    }
}

/* Route a left click to the active screen's handler.  The main menu consumes
 * clicks via its colormap; the new-game sub-screen wires only Back/Start
 * (subscreen_newgame_hit) — its setting fields are unported, so a click on
 * them is deliberately inert (the menu colormap would be the WRONG hit-test).
 * Mouse tracking (g_mouse_x/y) is updated by the caller. */
static void screen_on_click(int mx, int my)
{
    if (g_screen == SCREEN_MENU) {
        menu_on_click(mx, my);
        return;
    }
    if (g_screen == SCREEN_SUBSCREEN_NEWGAME) {
        switch (subscreen_newgame_hit(mx, my)) {
        case SUBSCREEN_HIT_START: enter_ingame_from_subscreen();          break;
        case SUBSCREEN_HIT_BACK:  g_screen = SCREEN_MENU;
                                  log_line("Back → main menu");            break;
        default:                  break;   /* setting fields: inert */
        }
        return;
    }
    /* SCREEN_INGAME: in-game click handling is a later milestone (M3). */
}

static void input_replay_dispatch(const struct seg_row *row, void *user)
{
    int cx = (int)(short)(row->lparam & 0xffff);
    int cy = (int)(short)((row->lparam >> 16) & 0xffff);
    switch (row->msg) {
    case WM_MOUSEMOVE:
        g_mouse_x = cx; g_mouse_y = cy;
        break;
    case WM_LBUTTONDOWN:
        g_mouse_x = cx; g_mouse_y = cy;
        screen_on_click(cx, cy);  /* menu only; inert in a sub-screen */
        break;
    default:
        break;                    /* button-up / keyboard: menu acts on the down edge */
    }
}

/* Anchor sink (tee): echo every emitted anchor to stderr + the optional
 * --anchor-trace JSONL file, advance any --input-trace replay parked on this
 * anchor, then resolve any --capture-at-anchor request matching this anchor
 * into a concrete scheduled grab at (frame + offset). Mirrors the retail
 * agent's anchor → (replay + screenshot) scheduling. */
static void anchor_emit_tee(const char *name, uint32_t frame, void *user)
{
    fprintf(stderr, "[openmare] anchor: {\"anchor\":\"%s\",\"frame\":%u}\n",
            name, frame);
    fflush(stderr);
    if (g_anchor_fp) anchor_trace_sink_jsonl(name, frame, g_anchor_fp);

    /* Open the next segtrace segment if it waits on this anchor (the replay's
     * turbo-immune gate — see input_segtrace.h). */
    if (g_input_trace_active)
        input_replay_on_anchor(&g_replay, name, frame,
                               input_replay_dispatch, NULL);

    for (int i = 0; i < g_anchor_caps_n; i++) {
        if (strcmp(g_anchor_caps[i].name, name) != 0) continue;
        long target = (long)frame + g_anchor_caps[i].offset;
        if (target < (long)frame) target = (long)frame;   /* never schedule the past */
        if (g_sched_grabs_n >= ANCHOR_CAP_MAX) {
            log_line("anchor: capture list full — dropping %s%+d",
                     name, g_anchor_caps[i].offset);
            continue;
        }
        struct sched_grab *g = &g_sched_grabs[g_sched_grabs_n++];
        g->frame = (uint32_t)target;
        if (g_anchor_caps[i].offset)
            snprintf(g->label, sizeof g->label, "%s%+d", name, g_anchor_caps[i].offset);
        else
            snprintf(g->label, sizeof g->label, "%s", name);
        log_line("anchor: scheduled capture %s → frame %u", g->label, g->frame);
    }
}

/* Tick the anchor emitter for the current frame, then fire any grab
 * scheduled for it. Called once per frame after the render + limiter, so
 * g_frame_counter is the just-finished frame's index. */
static void anchor_frame_tick(void)
{
    if (!g_anchor_active) return;
    struct anchor_world aw = {
        /* retail var_game_mode: 10 once the world is built + the in-game
         * render runs — the --render-town dev path OR the live Start→INGAME
         * walk, both with the world loaded (ingame_render_active) — else 1
         * (menu shell). Lets --capture-at-anchor INGAME fire on the port so
         * one anchor spec drives both targets (trace-studio S1). */
        .game_mode        = (ingame_render_active() && g_world_loaded) ? 10 : 1,
        /* A ported sub-screen is up ⟺ the port is in one (retail: subscreen_ptr
         * != 0).  Drives the SUBSCREEN anchor so the input-replay's SUBSCREEN
         * segment opens on the port exactly as on retail. */
        .subscreen_active = (g_screen == SCREEN_SUBSCREEN_NEWGAME),
        .menu_ready       = g_menu_rendered,
    };
    anchor_trace_tick(&g_anchor_state, g_frame_counter, aw, anchor_emit_tee, NULL);

    /* Dispatch this frame's due segtrace rows (after the anchor edge above may
     * have opened a new segment). Mirrors the retail agent firing on the
     * frame-limiter; the input lands a frame before it's rendered, like retail. */
    if (g_input_trace_active)
        input_replay_tick(&g_replay, g_frame_counter, input_replay_dispatch, NULL);

    for (int i = 0; i < g_sched_grabs_n; i++) {
        if (g_sched_grabs[i].frame == g_frame_counter && g_sched_grabs[i].label[0]) {
            grab_screen_labeled(g_sched_grabs[i].label);
            g_sched_grabs[i].label[0] = '\0';   /* one-shot */
        }
    }
}

/* Port of FUN_004b8a40's main-loop body, including the SGL frame
 * bracket: retail calls sgl_SetActiveClipper(rt) before the message
 * pump, runs the limiter + scene render, then sgl_SwapBuffer(2) +
 * sgl_ResetClipper() inside end_of_frame (FUN_004b8ff0).  We have no
 * scene to render yet, so the back buffer stays whatever the SGL DLL
 * cleared it to (probably black); swapping anyway exercises the full
 * present path so we can validate via sgl_GrabScreen. */
/* Apply the scripted --mouse-path waypoint for the current frame (step
 * function; latest waypoint with frame <= g_frame_counter wins). No-op unless
 * --mouse-path was given. Called at the top of the render body, before the
 * menu hit-test consumes g_mouse_x/y. */
static void apply_mouse_path(void)
{
    if (g_mpath_n == 0) return;
    int best = -1;
    for (int i = 0; i < g_mpath_n; i++)
        if (g_mpath[i].frame <= g_frame_counter &&
            (best < 0 || g_mpath[i].frame >= g_mpath[best].frame))
            best = i;
    if (best >= 0) { g_mouse_x = g_mpath[best].x; g_mouse_y = g_mpath[best].y; }
}

/* --render-town (M2 Inc-2) — draw the loaded g_world's terrain via the
 * ported tile load + iso walk (src/worldrender.c).  The tile table is built
 * once from iso/let/ on the first render frame (lazy so it runs after the
 * archive + SGL are up).  See docs/findings/save-load.md. */
static void render_town_dev(void)
{
    static int inited;
    if (!inited) {
        inited = 1;
        worldrender_init(g_sgl_archive, log_line);
        /* Top-bar text wants [GAMESCREEN0] TopFontID=2 (tiepolo_black20);
         * the slot was loaded by sgl_load_test_font at boot. */
        worldrender_set_topbar_font(g_fonts[2].font);
    }
    if (g_world_loaded) {
        worldrender_draw(&g_world, g_rw, g_rh, g_gameworld.tick);
        /* Dynamic panel widgets — drawn AFTER the static chrome so they
         * composite into the gray bands it leaves.  First widget: the minimap
         * (src/minimap.c).  NOTE: minimap_build() is NOT called here — it must
         * run OUTSIDE the Begin3D bracket (it renders to a vidmem offscreen
         * surface, which lands all-zero while Begin3D holds the 3D target).
         * main_loop_body builds it once before Begin3D; here we only draw. */
        minimap_draw(g_rw, g_rh);
    }
}

/* Build the minimap once, BEFORE the per-frame Begin3D bracket (see
 * minimap_build / render_town_dev).  No-op until the world is loaded + built. */
static void minimap_build_once(void)
{
    static int done;
    if (done || !ingame_render_active() || !g_world_loaded) return;
    done = 1;
    /* The minimap colorizer reads the tile-type table worldrender owns, so make
     * sure it's built first (idempotent — render_town_dev also calls it). */
    worldrender_init(g_sgl_archive, log_line);
    unsigned town = (g_load_town >= 0) ? (unsigned)g_load_town : 0u;
    minimap_build(g_sgl_archive, town, g_world.width, g_world.height,
                  g_world.town.layer[0], g_world.town.layer[1],
                  worldrender_tile_type, log_line);
}

/* retail's x87 CW, re-asserted once per frame: anything that changed it (a D3D device without FPU_PRESERVE, a DLL)
 * is logged the first time and undone, so every frame's float code runs at 0x027F as retail's does */
static void x87_cw_frame_check(void)
{
    static int reported;
    uint16_t cw = x87_get_cw();
    if (cw != X87_RETAIL_CW) {
        if (!reported) {
            log_line("x87 CW changed to 0x%04x before frame %u (restored to 0x%04x)", cw,
                     (unsigned)g_frame_counter, X87_RETAIL_CW);
            reported = 1;
        }
        x87_set_cw(X87_RETAIL_CW);
    }
}

static void main_loop_body(void)
{
    x87_cw_frame_check();
    /* Open the call-trace frame BEFORE any probe fires this frame (sets the
     * gate from the frame filter), then mark our entry. */
    call_trace_begin_frame(g_frame_counter);
    CALL_TRACE_ENTER(0x004b8a40);   /* FUN_004b8a40 — main_loop_body */
    apply_mouse_path();   /* scripted cursor for headless hover-anim capture */

    /* M3: advance the game-world tick once per frame while truly in-game —
     * NOT the --render-town dev flag, which stays a static baked-snapshot
     * replay (docs/STATUS.md "Current front"). now_ms = g_total_ms, retail's
     * own DAT_006dccf8 (quirk #24): FUN_00546620 reads that exact global,
     * already ported here as the frame limiter's own running total. Nothing
     * renders from gameworld_t yet, so this is inert w.r.t. every existing
     * visual/regression test — see docs/findings/game-world-tick.md. */
    if (g_screen == SCREEN_INGAME)
        worldtick_step(&g_gameworld, &g_static_ops, &g_worldtick_hooks, g_total_ms);
    if (g_render_target) {
        ((sgl_SetActiveClipper_fn)sgl_SetActiveClipper)(g_render_target);

        /* Push a full-window rect into the active clipper.  Without
         * this, the rasterizer's clip validator (FUN_05001a90 in
         * ddraw_Dll.dll) returns 0 for every FillSolidRect call —
         * draws are silently dropped, secondary's buffer stays zero,
         * end-of-frame Blt_RC composites empty pixels = black screen.
         * Verified via Frida pixel sampling (2026-05-24): with this
         * AddClipRect call, secondary's buffer fills with our color
         * data; without it, all zeros. */
        if (sgl_AddClipRect_4i) {
            ((sgl_AddClipRect_4i_fn)sgl_AddClipRect_4i)(
                0, 0, g_rw, g_rh);
        }

        /* Pre-pump 2D clipping mode. Retail's `main_loop_body`
         * (FUN_004b8a40 @ 0x4b8a40, line 34) calls
         * `sgl_Set2dClippingMode(uVar7)` immediately after
         * `sgl_SetActiveClipper`, with uVar7 = 1 in fullscreen
         * (DAT_006dcb94 != 0) or 2 in windowed (DAT_006dcb94 == 0).
         *
         * Validated 2026-05-24 (d3d9-trace side-by-side): without this
         * call the SGL DLL's per-frame draws never reach the wrapper's
         * d3d9 layer — wrapper opens BeginScene + Clear + EndScene per
         * frame with zero draws between, producing a black screen.
         * With it retail issues SetTexture×4 + UpdateSurface +
         * StretchRect + DrawPrimitiveUP per frame. */
        if (sgl_Set2dClippingMode) {
            ((sgl_Set2dClippingMode_fn)sgl_Set2dClippingMode)(
                g_fullscreen ? 1 : 2);
        }

        /* Per-frame render bracket — mirrors retail's `main_loop_body`
         * (FUN_004b8a40) lines 121–141.  The render block is gated by
         * the `in_ECX[0x228]` flag in retail (set during normal play,
         * cleared when paused); we just always render.
         *
         *   sgl_SetZoomFactor(400.0, 400.0, 1.0)    // FUN_004bba50, slot 0x006da888
         *   sgl_ClearBuffer  (2, 0, 1.0)            // FUN_004bb260, slot 0x006daa5c
         *   sgl_Begin3D      ()                     // FUN_004bb200, slot 0x006daa74
         *   ... draw calls ...
         *   sgl_Finish3D     ()                     // FUN_004bb440, slot 0x006da9f0
         *
         * First attempt at task #6 emitted only SetConstantColor +
         * FillSolidRect and got an all-black BMP — the SGL DLL silently
         * drops draws issued outside Begin3D/Finish3D. */
        ((sgl_SetZoomFactor_fn)sgl_SetZoomFactor)(400.0f, 400.0f, 1.0f);
        /* Clear to mid-gray (not black) so any text rendered with dark
         * glyphs is visible.  Retail passes `(2, 0, 1.0)` but secondary's
         * ClearBuffer impl (`FUN_05015440` @ SGL DLL `0x5015440`,
         * vtable slot 25) only clears COLOR when `mode & 1` is set —
         * `mode=2` is a no-op for our 2D-only secondary.  Retail can
         * pass mode=2 because it redraws the entire UI every frame
         * (parchment bg + buttons + text) so the no-op clear is
         * intentional.  Our drop-in needs `mode=3` (color+depth) AND
         * an opaque alpha byte (`0xFF` in MSB) — without the alpha,
         * SetConstantColor receives `A=0` which the rasterizer treats
         * as "skip" on most blend paths.  See docs/findings/sgl-renderer.md
         * §"ClearBuffer mode bits". */
        ((sgl_ClearBuffer_fn)  sgl_ClearBuffer)  (3, 0xFF808080, 1.0f);

        /* Build the minimap surface once, BEFORE Begin3D — its work→displayed
         * blit renders to a vidmem offscreen surface, which only succeeds
         * outside the 3D bracket (see minimap_build). */
        minimap_build_once();

        ((sgl_Begin3D_fn)      sgl_Begin3D)      ();

        /* Retail UI draw funcs (e.g. FUN_0040cda0 lines 60 + 115) save
         * the current 2D clip mode + set MODE 3 around each FillSolidRect
         * / text draw, then restore.  We mirror that pattern here for
         * fidelity.  Tested 2026-05-24: adding this bracket alone is
         * NOT enough to make the window contents visible — pixels still
         * black even with the full retail-shape d3d9 trace
         * (UpdateSurface+StretchRect+4×SetTexture+DrawPrimitiveUP per
         * frame).  Root cause TBD; see PROGRESS for the open hypotheses. */
        int saved_clip = 0;
        if (sgl_Set2dClippingMode) {
            /* Mode 2 = use active_clipper's iterator only.  Mode 3
             * additionally calls active_clipper->vtable[11](rect) which
             * returns 0 for our clipper state — every FillSolidRect
             * becomes a silent no-op.  Retail's UI draw funcs do save
             * the prior mode + set mode 3, but they're operating
             * against a clipper that has rects added by their own
             * per-frame code; we don't replicate the full retail dirty-
             * region accounting here, so mode 2 is the simpler match
             * for our single full-window rect. */
            saved_clip = ((sgl_Set2dClippingMode_fn)sgl_Set2dClippingMode)(2);
        }

        /* Title-screen render — the 3-instance spec from
         * docs/findings/winmain-and-bootstrap.md §"Title-screen render
         * spec".  Two visible blits on a freshly-spawned title:
         *   - BG (Hauptmenu.jpg) at (0, 0), 800×600
         *   - mouse cursor (feder0003.tga) at GetCursorPos, 40×40
         * The text-cursor third instance only draws when an edit field
         * has focus; the title has none, so it stays off.
         *
         * Fallback: BG-load failed → magenta wash so visual divergence
         * from retail is loud.  Cursor-load failed → engine renders BG
         * but the mouse is invisible (acceptable for screenshots). */
        if (ingame_render_active()) {
            /* In-game scrollmap — the --render-town dev spike OR the live
             * Start→INGAME walk (g_screen == SCREEN_INGAME).  Draw 0.town
             * tiles + chrome + minimap instead of the menu. */
            render_town_dev();
            g_menu_rendered = 1;
        } else if (g_screen == SCREEN_SUBSCREEN_NEWGAME) {
            /* Single Game / new-game-setup sub-screen (scene 3) — the menu's
             * scene_push entered it.  Full-screen "Game settings" backdrop, then
             * the dialog TEXT (title banner + field labels + values + Back/Start
             * labels, RE'd from the scene-3 text trace; subscreen.c).  The gold
             * pill/arrow widget art is still deferred.  Keeps g_menu_rendered set
             * so anchor capture stays armed across the hop. */
            subscreen_newgame_render();
            subscreen_newgame_render_text();
            g_menu_rendered = 1;
        } else if (g_tex_bg) {
            ((sgl_SetRenderSource_fn)sgl_SetRenderSource)((int)g_tex_bg);
            /* Hauptmenu.jpg is authored 800×600 — drawn in the menu's logical
             * space, not the render resolution (top-left of the surface at
             * >800×600 until menu-at-native-res lands). */
            ((sgl_DrawBitmapRect_fn) sgl_DrawBitmapRect) (
                0, 0, 0, 0, MENU_W, MENU_H);
            /* "V1.1" version string, bottom-right of the menu space.  Retail
             * draws it right after the menu BG, before the gold-hover blit
             * (the screen draw at 0x42f280 — a Ghidra-gap fn, recovered via
             * r2; pinned live by --text-trace: x=780 y=570 mode=2(right)
             * font slot 2 color 0xffffffff, string literal at 0x69719c). */
            if (g_fonts[2].font && sgl_SetFont && sgl_SetTextMode &&
                sgl_DrawText) {
                ((sgl_SetTextMode_fn)     sgl_SetTextMode)(2);
                ((sgl_SetFont_fn)         sgl_SetFont)(g_fonts[2].font);
                ((sgl_SetConstantColor_fn)sgl_SetConstantColor)(0xffffffffu);
                ((sgl_DrawText_fn)        sgl_DrawText)(780, 570, "V1.1");
            }
            /* The resting Hauptmenu is now on-screen — gates the MAIN_MENU
             * anchor (anchor_trace snapshot below). */
            g_menu_rendered = 1;
        } else {
            ((sgl_SetConstantColor_fn)sgl_SetConstantColor)(0xFFFF00FF);
            ((sgl_FillSolidRect_fn)   sgl_FillSolidRect)   (
                0, 0, g_rw, g_rh);
        }

        /* Main-menu gold hover, after the baked BG, before the cursor.
         * Hit-test the tracked mouse → set the scene's selected item, then walk
         * the view tree (menu_scene_render drives menu_gold_blit per gold layer
         * and steps the Inc-4 fade). Replaces the old inline menu_draw. */
        if (!g_render_town && g_screen == SCREEN_MENU) {
            menu_scene_set_selected(menu_hit_test(g_mouse_x, g_mouse_y));
            menu_scene_render();
        }

        if (g_tex_cursor && !ingame_render_active()) {
            /* Feather cursor at the tracked mouse pos (WM_MOUSEMOVE, see
             * wndproc) — mirrors retail's per-frame input read for the
             * cursor scene's (dx, dy): docs/findings/winmain-and-bootstrap.md
             * §"C2DAnimation vtable map" slot 0x27 (FUN_004ad540 takes dx/dy
             * threaded in from the engine's input tick). Channel rect is
             * 40×40 even though the source texture is 64×64 — the engine
             * samples just the top-left 40-square. */
            /* True source-alpha composite (pm40): the DLL's exposed blit
             * (FUN_05014740) can only do opaque / additive / modulate for a
             * 32-bit RGBA source — never the lerp the soft feather needs (the
             * light-grey feather RGB≈233 additively clamps toward white; the
             * baked drop-shadow vanishes).  The lerp kernels are runtime-
             * generated in the DLL's ASSEG segment, so there's nothing to call;
             * we CPU-composite dst*(1-a)+src*a straight into the secondary
             * instead (src/sgl_alpha.c — same primitive that landed the
             * toolbar).  See engine-quirks #22 (RESOLVED pm40) +
             * sgl-renderer.md §"runtime-GENERATED". */
            sgl_blit_alpha(g_tex_cursor, 0, 0, g_mouse_x, g_mouse_y, 40, 40);
        }

        if (sgl_Set2dClippingMode) {
            ((sgl_Set2dClippingMode_fn)sgl_Set2dClippingMode)(saved_clip);
        }

        ((sgl_Finish3D_fn)sgl_Finish3D)();
    }

    MSG msg;
    while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) {
        if (msg.message == WM_QUIT) {
            g_shutdown = 1;
            return;
        }
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }
    frame_limiter();

    if (g_render_target) {
        CALL_TRACE_ENTER(0x004b8ff0);   /* FUN_004b8ff0 — end_of_frame composite */
        /* End-of-frame composite — matches retail's FUN_004b8ff0
         * sequence verbatim.  The save/restore pair around Blt_RC(0)
         * is what actually composites our back-buffer draws into
         * whatever surface SwapBuffer presents.  Skipping it gives a
         * black BMP even when FillSolidRect calls succeed (we hit
         * this on the first attempt at task #6 — fills ran, grab
         * came back all zeros, present path was the missing link).
         *
         *   uVar1 = sgl_SetRenderSource(-1);  // save
         *   uVar2 = sgl_SetRenderDest  (-3);  // save+set
         *   sgl_Blt_RC(0);                    // composite
         *   sgl_SetRenderSource(uVar1);       // restore
         *   sgl_SetRenderDest  (uVar2);       // restore
         *   sgl_SwapBuffer(2);                // present
         */
        int saved_src = ((sgl_SetRenderSource_fn)sgl_SetRenderSource)(-1);
        int saved_dst = ((sgl_SetRenderDest_fn)  sgl_SetRenderDest)  (-3);
        ((sgl_Blt_RC_fn)sgl_Blt_RC)(0);
        ((sgl_SetRenderSource_fn)sgl_SetRenderSource)(saved_src);
        ((sgl_SetRenderDest_fn)  sgl_SetRenderDest)  (saved_dst);

        ((sgl_SwapBuffer_fn)sgl_SwapBuffer)(2);

        /* One-shot screenshot trigger.  Position matches retail's
         * end_of_frame (FUN_004b8ff0): after SwapBuffer, before
         * ResetClipper.  (The all-zero-BMP issue from the 2026-05-24
         * task-#6 entry is resolved — the SGL render target is configured
         * correctly since the M0/M0b renderer bring-up; grabs are real.) */
        if (g_grab_frame && g_frame_counter == g_grab_frame) {
            int rc = grab_screen_labeled(NULL);
            log_line("sgl_GrabScreen(2, 0) at frame %u → grabs/ rc=%d",
                     g_frame_counter, rc);
        }

        /* --grab-range LO,HI — dense multi-frame capture for animation diffs:
         * grabs/seq_<frame>.bmp for every frame in the window. */
        if (g_grab_hi && g_frame_counter >= g_grab_lo &&
            g_frame_counter <= g_grab_hi) {
            char name[32];
            snprintf(name, sizeof name, "seq_%04u.bmp", g_frame_counter);
            grab_screen_to(name);
        }

        /* Port-side anchor emission + anchor-relative capture (mirrors the
         * retail agent). Same end-of-frame position as the grab above. */
        anchor_frame_tick();

        ((sgl_ResetClipper_fn)sgl_ResetClipper)();
    }
    call_trace_end_frame();   /* fflush this frame's probes */
}

/* Verbatim port of FUN_004bd180. Increments the frame counter, computes
 * elapsed-since-base, sleeps to the next 20 ms slot if we're ahead of
 * schedule, Sleep(1) on the fast path. The dual-bump (+1 here AND +1 in
 * end_of_frame at retail's 0x004b8ff0) is intentional — we'll restore it
 * once end_of_frame lands. For now there's no end_of_frame, so the
 * frame counter ticks once per loop iteration instead of twice. */
static void frame_limiter(void)
{
    CALL_TRACE_ENTER(0x004bd180);   /* FUN_004bd180 — frame limiter */
    g_frame_counter += 1;

    uint32_t now = timeGetTime();
    uint32_t elapsed = now - g_base_time_ms;

    /* "<20 ms ahead of the previous frame's slot" = sleep to catch up. */
    if ((uint32_t)(elapsed - g_last_elapsed_ms) < FRAME_PERIOD_MS) {
        Sleep((g_last_elapsed_ms - elapsed) + FRAME_PERIOD_MS);
        now = timeGetTime();
        elapsed = now - g_base_time_ms;
    } else {
        Sleep(1);
    }

    uint32_t prev = g_last_elapsed_ms;
    g_last_elapsed_ms = elapsed;
    g_frame_delta_ms  = elapsed - prev;
    g_total_ms       += elapsed - prev;
}

static LRESULT CALLBACK wndproc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_CLOSE:
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    case WM_MOUSEMOVE:
        /* Track the cursor in client/logical space — retail's OnMouseMove
         * (FUN_004c0d30) is the engine's sole cursor-position source; we
         * mirror that so the feather cursor + menu hit-test read one place,
         * and so the windowed input harness can drive us via SendMessage
         * (no physical cursor needed). lParam is client coords. */
        if (!g_mouse_seeded) {       /* --mouse pins the cursor for capture */
            g_mouse_x = (int)(short)LOWORD(lp);
            g_mouse_y = (int)(short)HIWORD(lp);
        }
        return 0;
    case WM_LBUTTONDOWN:
        /* Click dispatch reads the same tracked position (matches retail's
         * button handlers, which read the cursor globals, not lParam). */
        screen_on_click((int)(short)LOWORD(lp), (int)(short)HIWORD(lp));
        return 0;
    case WM_ERASEBKGND:
        /* Suppress GDI background erase — DDraw owns the client area
         * through its back-buffer present.  Returning 1 tells the
         * window manager we already erased (lie), preventing GDI from
         * black-filling the area between our SwapBuffer and the next
         * frame.  Without this the wndproc paints over our pixels. */
        return 1;
    case WM_PAINT: {
        /* Acknowledge the paint without drawing — DDraw repaints the
         * client area every SwapBuffer.  Calling Begin/EndPaint
         * validates the invalid region so we don't get a paint storm. */
        PAINTSTRUCT ps;
        BeginPaint(hwnd, &ps);
        EndPaint(hwnd, &ps);
        return 0;
    }
    default:
        return DefWindowProcA(hwnd, msg, wp, lp);
    }
}

/* Mirror of MFC's AfxRegisterWndClass naming: the class name encodes
 * the four parameters that distinguish one CWnd class from another so
 * a single MFC program can register multiple classes without manual
 * name management.  Format from afxwin1.inl:
 *
 *   "Afx:<hInst:%x>:<style:%x>:<cursor:%x>:<brush:%x>:<icon:%x>"
 *
 * For retail Patrician3.exe with hInst=0x400000, style=3
 * (CS_HREDRAW|CS_VREDRAW), cursor=0, brush=GetStockObject(BLACK_BRUSH=4),
 * icon=0, this yields exactly "Afx:400000:3:0:900011:0" on the user's
 * Win10 machine (live-captured via Frida on retail).  Note retail uses
 * GetStockObject(4) which is BLACK_BRUSH (stock-id 4), commonly mis-read
 * as WHITE_BRUSH — both are stock brushes, the numeric id is what
 * matters.  Brush handle values are per-OS-build but our exe runs on
 * the same machine as retail so the four fields are byte-identical.  */
static void compose_afx_class_name(char *out, size_t out_sz,
                                   HINSTANCE hInst, UINT style,
                                   HCURSOR cursor, HBRUSH brush, HICON icon)
{
    snprintf(out, out_sz, "Afx:%x:%x:%x:%x:%x",
             (unsigned)(uintptr_t)hInst,
             style,
             (unsigned)(uintptr_t)cursor,
             (unsigned)(uintptr_t)brush,
             (unsigned)(uintptr_t)icon);
}

static int register_window_class(void)
{
    /* CS_HREDRAW | CS_VREDRAW = 0x3 — retail's class style (matches
     * the FUN_004c0a20 call to AfxRegisterWndClass(3, ...)).  The "no
     * forced redraws" rationale we had before is wrong: retail uses
     * these flags AND lives with DDraw windowed-mode blit timing.  The
     * SGL DLL handles WM_PAINT correctly through its end-of-frame
     * Blt_RC path; the only thing the class-style flags trigger is
     * WM_PAINT on resize, which our SwapBuffer overdraws anyway.
     *
     * No CS_OWNDC — DDraw doesn't need a private DC and some DDraw
     * paths get confused by it.
     *
     * hbrBackground = GetStockObject(BLACK_BRUSH=4) — retail picks
     * stock brush id 4 via GetStockObject(4) which is BLACK_BRUSH.
     * (Mis-read as WHITE_BRUSH on the first port pass — id 0 is white,
     * id 4 is black.)  We override WM_ERASEBKGND below so the brush is
     * never actually painted; the assignment exists only so the class-
     * name hash matches retail's exact byte-for-byte output.
     *
     * Validated 2026-05-24: with BLACK_BRUSH the live drop-in class
     * name is "Afx:3f0000:3:0:900011:0" — same brush hex (900011) as
     * retail's "Afx:400000:3:0:900011:0", only the hInst differs
     * (drop-in base is 0x3f0000 vs retail's 0x400000 because mingw-w64
     * picks a different prefer-load-address). */
    HBRUSH black_brush = (HBRUSH)GetStockObject(BLACK_BRUSH);
    UINT   class_style = CS_HREDRAW | CS_VREDRAW;
    compose_afx_class_name(g_class_name, sizeof g_class_name,
                           g_hInstance, class_style,
                           /*cursor*/ NULL, black_brush, /*icon*/ NULL);

    WNDCLASSA wc = {0};
    wc.style         = class_style;
    wc.lpfnWndProc   = wndproc;
    wc.hInstance     = g_hInstance;
    wc.hCursor       = NULL;          /* retail passes 0 — engine manages cursor itself */
    wc.hbrBackground = black_brush;
    wc.lpszClassName = g_class_name;
    return RegisterClassA(&wc) != 0;
}

/* Approximation of FUN_004c0a20: center a g_rw×g_rh client area on the
 * primary monitor, WS_CAPTION | WS_SYSMENU (= 0xc00000) for the fixed-
 * size window style. */
static int create_main_window(void)
{
    CALL_TRACE_ENTER(0x004c0a20);   /* FUN_004c0a20 — main-window creation */
    int sw = GetSystemMetrics(SM_CXSCREEN);
    int sh = GetSystemMetrics(SM_CYSCREEN);

    /* AdjustWindowRect for caption + frame insets so client area is g_rw×g_rh. */
    RECT rc = {0, 0, g_rw, g_rh};
    AdjustWindowRect(&rc, WS_CAPTION | WS_SYSMENU, FALSE);
    int w = rc.right - rc.left;
    int h = rc.bottom - rc.top;

    g_hwnd = CreateWindowExA(
        0,
        g_class_name,
        OPENMARE_TITLE,
        WS_CAPTION | WS_SYSMENU,
        (sw - w) / 2, (sh - h) / 2,
        w, h,
        NULL, NULL, g_hInstance, NULL);
    if (!g_hwnd) return 0;

    /* Retail's FUN_004c0a20 calls ShowCursor(0) immediately after
     * CreateWindowEx — the game uses an in-engine sprite cursor (the
     * SGL DLL renders one), not the OS pointer.  Calling this once
     * per process is sufficient (ShowCursor maintains a refcount;
     * negative-on-balance hides). */
    ShowCursor(FALSE);

    /* Retail's InitInstance, right after FUN_004c0a20:
     *   LoadIconA(hInst, 0x8e); SendMessage(hwnd, WM_SETICON, ?, hIcon);
     * Icon resource ID 142 ships inside Patrician3.exe.  We don't have
     * an .rc file yet (the drop-in is icon-less), so the LoadIcon call
     * for 0x8e returns NULL.  We still issue the SendMessage so the
     * wrapper DDRAW.dll's User32 IAT-hook surface (which intercepts
     * SendMessage + window-state APIs to spot the host's HWND) sees
     * the same boot-time message-traffic shape as retail.  The NULL
     * icon arg just leaves the window with the class-default icon,
     * which we also don't set, so the title bar uses the OS default. */
    HICON hIcon = LoadIconA(g_hInstance, MAKEINTRESOURCEA(0x8e));
    SendMessageA(g_hwnd, WM_SETICON, /*ICON_BIG=*/1, (LPARAM)hIcon);

    return 1;
}

/* Translate a possibly-WSL-style path (/mnt/X/...) into a Windows-style
 * path (X:\...) in-place into `out` (size `out_sz`). If `src` already
 * looks Windows-style (no leading `/mnt/`), it's copied verbatim. */
static void translate_wsl_path(const char *src, char *out, size_t out_sz)
{
    if (out_sz == 0) return;
    if (strncmp(src, "/mnt/", 5) == 0 && src[5] && src[6] == '/') {
        char drive = (char)toupper((unsigned char)src[5]);
        snprintf(out, out_sz, "%c:\\%s", drive, src + 7);
        for (char *p = out; *p; ++p) if (*p == '/') *p = '\\';
    } else {
        snprintf(out, out_sz, "%s", src);
    }
}

/* Read OPENMARE_GAME_DIR, translate WSL → Windows, then:
 *   1. SetCurrentDirectoryA — so our explicit LoadLibraryA("ddraw_dll.dll")
 *      resolves to the SGL DLL in the game dir.
 *   2. SetDllDirectoryA — so the SGL DLL's *static* DDRAW.dll import
 *      resolves to the game-dir wrapper, not system32/ddraw.dll.
 *
 * Why both?  SetCurrentDirectoryA changes CWD — which we use for the
 * explicit LoadLibraryA call and for grabs/ output etc.  But Windows'
 * SafeDllSearchMode (default since XP SP2) deliberately skips CWD when
 * resolving a loaded DLL's static imports, so the SGL DLL's `DDRAW.dll`
 * import goes app-dir → system32 → ... and lands on MS's ddraw.dll
 * instead of the game-dir wrapper.  `SetDllDirectoryA(game_dir)` inserts
 * game_dir AFTER app-dir but BEFORE system32 in the search order,
 * fixing this.  Without it, spawning from /tmp puts our renderer on
 * a totally different DDraw implementation than retail uses (and our
 * draws don't show up — see PROGRESS 2026-05-24 task-#6 entry).
 *
 * Quiet no-op if env var is unset.  Logs failure but doesn't fatal —
 * the caller may still be running from a path where SGL load works.
 */
static void init_game_dir(void)
{
    char winpath[MAX_PATH];
    const char *env = getenv("OPENMARE_GAME_DIR");
    int from_env = (env && env[0]);

    if (from_env) {
        translate_wsl_path(env, winpath, sizeof(winpath));
        if (!SetCurrentDirectoryA(winpath)) {
            log_line("SetCurrentDirectoryA(\"%s\") failed: %lu (env was \"%s\")",
                     winpath, GetLastError(), env);
            return;
        }
    } else {
        /* Frida's device.spawn() doesn't propagate WSL env vars to the
         * Windows-side process — but it DOES pass cwd explicitly. Fall
         * back to using the existing cwd as our game dir, so
         * SetDllDirectoryA still fires for the wrapper-DLL search-path
         * fix when launched under the harness. */
        DWORD n = GetCurrentDirectoryA((DWORD)sizeof winpath, winpath);
        if (n == 0 || n >= sizeof winpath) {
            log_line("OPENMARE_GAME_DIR unset and GetCurrentDirectoryA "
                     "failed: %lu", GetLastError());
            return;
        }
    }

    if (!SetDllDirectoryA(winpath)) {
        log_line("SetDllDirectoryA(\"%s\") failed: %lu — DDraw imports may "
                 "resolve to system32 instead of the game-dir wrapper",
                 winpath, GetLastError());
        /* Non-fatal — continue.  Renderer may still partially work. */
    }
    log_line("cwd + dll-dir → \"%s\" (%s)", winpath,
             from_env ? "from env" : "from cwd");
}

static void parse_cmdline(LPSTR lpCmdLine)
{
    if (!lpCmdLine) return;

    if (strstr(lpCmdLine, "--help") || strstr(lpCmdLine, "-h ")) {
        MessageBoxA(NULL,
            "OpenMare\n\n"
            "Flags:\n"
            "  --hide-window     Don't ShowWindow (harness mode).\n"
            "  --no-sgl          Skip LoadLibraryA(ddraw_dll.dll).\n"
            "  --no-arc          Skip arc_CreateContainerEx + sgl_SetArchive.\n"
            "  --no-cd           Skip auto-cd to OPENMARE_GAME_DIR.\n"
            "  --allow-multi     Skip the single-instance mutex check.\n"
            "  --frames N        Exit after N frames (default: run forever).\n"
            "  --load-town N     Dev: read+decode town N (.town/.spawn/.nodes\n"
            "                    + navdata + stadtplatz.tow) through the live\n"
            "                    CPR container and log the result (M2 path).\n"
            "  --load-missav N   Dev: boot the SIM from missav\\N.pat (the M3\n"
            "                    save chain + worldstate adapter) — loaded\n"
            "                    tick/date, towns, merchants, ships, economy.\n"
            "  --econ-warp N     Dev: with --load-missav, fast-forward N\n"
            "                    game-days of the daily economy tick at boot\n"
            "                    (the live tick is ~2 min real-time/day).\n"
            "  --grab-frame N    sgl_GrabScreen at frame N (default: 30, 0 = off).\n"
            "  --grab-range LO,HI  Grab every frame in [LO,HI] →\n"
            "                    grabs/seq_<frame>.bmp (animation capture).\n"
            "  --mouse-path f:x,y;f:x,y;...  Scripted per-frame cursor (no\n"
            "                    spaces); step-fn, overrides --mouse. Drives\n"
            "                    the hover overlay's fade for per-frame diffs.\n"
            "  --anchor-trace F  Emit MAIN_MENU/SUBSCREEN/INGAME anchors as\n"
            "                    JSONL to file F (also echoed to stderr).\n"
            "  --capture-at-anchor NAME[+k]\n"
            "                    Grab a BMP at (anchor_frame + k) when anchor\n"
            "                    NAME fires → grabs/anchor_<label>.bmp.\n"
            "                    Repeatable; mirrors the retail-side flag.\n"
            "  --show-msgbox     Disable the MessageBox→stderr dev hook.\n"
            "                    (Default: hooked; popups land in stderr + return IDOK.)\n"
            "  --fullscreen      Pass fullscreen=1 to sgl_InitScreen.\n"
            "                    (Default: windowed. Likely fails under WSLInterop.)\n"
            "\n"
            "By default, OpenMare reads OPENMARE_GAME_DIR from the\n"
            "environment and SetCurrentDirectoryA into it before loading\n"
            "the renderer DLL. /mnt/X/... WSL paths are translated to\n"
            "Windows X:\\... paths automatically.\n"
            "\n"
            "By default, OpenMare refuses to start if another instance is\n"
            "already running (session-scoped named mutex). This catches\n"
            "stray .exes left over from a SIGKILL'd dev-loop run.",
            "OpenMare", MB_OK | MB_ICONINFORMATION);
        ExitProcess(0);
    }
    if (strstr(lpCmdLine, "--hide-window")) g_hide_window = 1;
    if (strstr(lpCmdLine, "--no-sgl"))      g_skip_sgl    = 1;
    if (strstr(lpCmdLine, "--no-arc"))      g_skip_arc    = 1;
    if (strstr(lpCmdLine, "--no-mfc42"))    g_skip_mfc42  = 1;
    if (strstr(lpCmdLine, "--no-cd"))       g_skip_cd     = 1;
    if (strstr(lpCmdLine, "--allow-multi")) g_allow_multi = 1;
    if (strstr(lpCmdLine, "--show-msgbox")) g_show_msgbox = 1;
    if (strstr(lpCmdLine, "--fullscreen"))  g_fullscreen  = 1;
    if (strstr(lpCmdLine, "--sgl-coop-windowed")) g_sgl_coop_fs = 0; /* pm70 A/B: legacy normal-coop (16-bit 565) */
    if (strstr(lpCmdLine, "--click"))       g_click_test  = 1;

    const char *p = strstr(lpCmdLine, "--frames ");
    if (p) g_max_frames = (unsigned)strtoul(p + 9, NULL, 10);

    p = strstr(lpCmdLine, "--load-town ");
    if (p) g_load_town = (int)strtol(p + 12, NULL, 10);

    p = strstr(lpCmdLine, "--load-missav ");
    if (p) g_load_missav = (int)strtol(p + 14, NULL, 10);

    p = strstr(lpCmdLine, "--econ-warp ");
    if (p) g_econ_warp = (int)strtol(p + 12, NULL, 10);

    if (strstr(lpCmdLine, "--render-town")) {
        g_render_town = 1;
        if (g_load_town < 0) g_load_town = 0;   /* render implies loading town 0 */
    }

    /* --scroll-cell R,C — override the scrollmap origin (trace-studio sessions
     * pin the framing to what a given retail capture shows).  The minimap
     * viewport box follows the WORLD scroll cell, which sits one row below
     * the pixel-aligned render origin (live world field +0xc640 reads 48
     * where the aligned render row is 47 — the 47↔48 provenance gap,
     * findings/save-load.md); keep the two coupled here so a moved framing
     * moves the box. */
    p = strstr(lpCmdLine, "--scroll-cell ");
    if (p) {
        char *end = NULL;
        int r = (int)strtol(p + 14, &end, 10);
        if (end && *end == ',') {
            int c = (int)strtol(end + 1, NULL, 10);
            worldrender_set_scroll(r, c);
            minimap_set_view(r + 1, c);
            log_line("--scroll-cell %d,%d (scrollmap origin override)", r, c);
        }
    }

    p = strstr(lpCmdLine, "--grab-frame ");
    if (p) g_grab_frame = (unsigned)strtoul(p + 13, NULL, 10);

    /* --mouse X,Y — seed the cursor position for headless hover capture.
     * Normally g_mouse_x/y track WM_MOUSEMOVE; with a hidden window and no
     * real cursor over it, this parks the cursor so --grab-frame can capture
     * a deterministic menu hover (the harness drives live runs via real
     * WM_MOUSEMOVE instead). Dev/test affordance, like --frames/--grab-frame. */
    p = strstr(lpCmdLine, "--mouse ");
    if (p) {
        char *end = NULL;
        long mx = strtol(p + 8, &end, 10);
        if (end && *end == ',') {
            long my = strtol(end + 1, NULL, 10);
            g_mouse_x = (int)mx;
            g_mouse_y = (int)my;
            g_mouse_seeded = 1;
        }
    }

    /* --grab-range LO,HI — dense per-frame capture window (seq_<frame>.bmp). */
    p = strstr(lpCmdLine, "--grab-range ");
    if (p) {
        char *end = NULL;
        unsigned lo = (unsigned)strtoul(p + 13, &end, 10);
        if (end && *end == ',') {
            unsigned hi = (unsigned)strtoul(end + 1, NULL, 10);
            if (hi >= lo) { g_grab_lo = lo; g_grab_hi = hi; }
        }
    }

    /* --mouse-path "f:x,y;f:x,y;..." — scripted per-frame cursor (no spaces). */
    p = strstr(lpCmdLine, "--mouse-path ");
    if (p) {
        const char *s = p + 13;
        while (*s && g_mpath_n < MOUSE_PATH_MAX) {
            char *e = NULL;
            unsigned f = (unsigned)strtoul(s, &e, 10);
            if (e == s || *e != ':') break;
            s = e + 1;
            long x = strtol(s, &e, 10);
            if (*e != ',') break;
            s = e + 1;
            long y = strtol(s, &e, 10);
            g_mpath[g_mpath_n].frame = f;
            g_mpath[g_mpath_n].x = (int)x;
            g_mpath[g_mpath_n].y = (int)y;
            g_mpath_n++;
            if (*e == ';') s = e + 1; else break;
        }
    }

    /* --call-trace <path> [--call-trace-frames i,j,k] — port-side call
     * tracer for the structural-parity diff (docs/plans/parity-diff-
     * machinery.md). Path is read up to the next whitespace. */
    p = strstr(lpCmdLine, "--call-trace ");
    if (p) {
        const char *s = p + 13;
        size_t n = 0;
        while (s[n] && s[n] != ' ' && s[n] != '\t' && n < sizeof(g_call_trace_path) - 1)
            n++;
        memcpy(g_call_trace_path, s, n);
        g_call_trace_path[n] = '\0';
    }
    p = strstr(lpCmdLine, "--call-trace-frames ");
    if (p) {
        const char *s = p + 20;
        while (*s && g_call_trace_nframes < 64) {
            char *end = NULL;
            unsigned f = (unsigned)strtoul(s, &end, 10);
            if (end == s) break;
            g_call_trace_frames_arr[g_call_trace_nframes++] = f;
            s = (*end == ',') ? end + 1 : end;
            if (*end != ',') break;
        }
    }

    /* --anchor-trace <file> — emit the port's MAIN_MENU/SUBSCREEN/INGAME
     * anchor stream as JSONL (always also echoed to stderr). Path read up
     * to the next whitespace. */
    p = strstr(lpCmdLine, "--anchor-trace ");
    if (p) {
        const char *s = p + 15;
        size_t n = 0;
        while (s[n] && s[n] != ' ' && s[n] != '\t' && n < sizeof(g_anchor_trace_path) - 1)
            n++;
        memcpy(g_anchor_trace_path, s, n);
        g_anchor_trace_path[n] = '\0';
        g_anchor_active = 1;
    }

    /* --input-trace <file> — replay an anchor-gated segtrace on the port (the
     * inverse of tools/distill_segtrace.py). Implies anchor emission: the
     * replay gates each segment on its {wait} anchor firing on the port. Path
     * read up to the next whitespace. */
    p = strstr(lpCmdLine, "--input-trace ");
    if (p) {
        const char *s = p + 14;
        size_t n = 0;
        while (s[n] && s[n] != ' ' && s[n] != '\t' && n < sizeof(g_input_trace_path) - 1)
            n++;
        memcpy(g_input_trace_path, s, n);
        g_input_trace_path[n] = '\0';
        g_anchor_active = 1;
    }

    /* --capture-at-anchor NAME[+k|-k] — grab a BMP at (anchor_frame + k)
     * when anchor NAME fires, copied to grabs/anchor_<label>.bmp. Repeatable;
     * scan every occurrence. Implies anchor emission. */
    p = lpCmdLine;
    while ((p = strstr(p, "--capture-at-anchor ")) != NULL && g_anchor_caps_n < ANCHOR_CAP_MAX) {
        const char *s = p + 20;
        p = s;   /* advance past this match for the next strstr */
        /* token = NAME with optional trailing +k / -k */
        size_t n = 0;
        while (s[n] && s[n] != ' ' && s[n] != '\t' && s[n] != '+' && s[n] != '-'
               && n < sizeof(g_anchor_caps[0].name) - 1)
            n++;
        if (n == 0) continue;
        struct anchor_cap_req *req = &g_anchor_caps[g_anchor_caps_n];
        memcpy(req->name, s, n);
        req->name[n] = '\0';
        req->offset = 0;
        if (s[n] == '+' || s[n] == '-')
            req->offset = (int)strtol(s + n, NULL, 10);
        g_anchor_caps_n++;
        g_anchor_active = 1;
    }
}

/* Goes to stderr in the -debug build (console subsystem); silently drops
 * in the GUI build. OutputDebugString gets it either way for DbgView. */
static void log_line(const char *fmt, ...)
{
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);

    fprintf(stderr, "[openmare] %s\n", buf);
    fflush(stderr);

    char dbg[600];
    snprintf(dbg, sizeof(dbg), "[openmare] %s\n", buf);
    OutputDebugStringA(dbg);
}
