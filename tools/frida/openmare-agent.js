// RETIRED 2026-10-23 (owner decision): retail-side truth now comes from rhost — retail running inside our own process, hidden + deterministic (tools/rhost/README.md, docs/audits/2026-10-23-rhost-methodology.md). Kept for reference only; don't extend or run it for new work.
// tools/frida/openmare-agent.js
//
// Frida agent for the harness against the retail Patrician3.exe.
//
// Same shape and conventions as openrecet's agent (see
// /opt/src/openrecet/tools/frida/openmare-agent.js for the canonical
// reference): one module-level `init({...})` RPC sets every behavior,
// and the agent emits well-known `kind` events over send() that the
// Python driver consumes.
//
// Phase A — boot-level hooks (no engine-specific addresses yet):
//   * user32!ShowWindow      → optionally rewrite to SW_HIDE
//   * GetMessage/PeekMessage → tick counter (proxy for "engine ran a frame")
//
// As Ghidra resolves the engine clock, dispatcher, audio APIs, etc., we
// extend ADDR + install hooks behind init({turbo, silent_audio, …}) flags.
//
// Address convention: Patrician3.exe is a clean MSVC 6 PE, no DRM, preferred
// ImageBase 0x00400000. Windows loads it at its preferred base on modern
// systems (no /DYNAMICBASE in MSVC 6 builds), but we still recompute the
// runtime base on attach and translate via `rva()`.
//
// Message protocol (stringified JSON via send()):
//   {kind:"ready",    module, base, fridaVersion}
//   {kind:"log",      msg}
//   {kind:"error",    where, msg}
//   {kind:"hwnd_owned", hwnd, source}    // CreateWindowEx return tracked
//   {kind:"hide_force", api, hwnd, original}  // a show-path call was hidden
//   {kind:"msg",      kind:"GetMessage"|"PeekMessage", count}  // periodic
//   {kind:"frame",    frame, w, h, pitch, fmt, t_ms}  // + binary BGRA payload
//   {kind:"input_event", frame, api, hwnd, msg, msg_name, wparam, lparam,
//                        msg_time, pt_x, pt_y, t_ms, v_ms, seq}
//   {kind:"screenshot_triggered", requested_frame, actual_frame,
//                                 remaining, t_ms}
//   {kind:"game_main_hwnd", hwnd}                    // first CreateWindowExA return
//   {kind:"input_forced", requested_frame, actual_frame, msg, msg_name,
//                         wparam, lparam, ok, seq, t_ms}
//
// The agent stays defensive: a missing/unhooked subsystem logs `error`
// but never aborts. The Python driver tolerates partial information.

'use strict';

// ─── module identity ────────────────────────────────────────────────────
//
// MODULE_NAME is the name of the *retail* binary we built the ADDR table
// for. The init RPC may override the target module (e.g. when running
// against our drop-in `openmare-debug.exe`, which links to the same DLLs
// and engages the same wrapper but has a different .text layout). When
// g_target_module_name is the retail one, all RVA-based hooks arm. When
// it's something else, the engine-internal hooks (frame counter, sgl_trace,
// screenshot trigger, input force) skip arming since their addresses are
// meaningless against a different binary. Global hooks (CreateWindowEx,
// MessageBox, hide_window, ddraw_trace, d3d9_trace, force_windowed) work
// regardless because they target system DLL exports, not EXE RVAs.

const MODULE_NAME = 'Patrician3.exe';
const IMAGE_BASE  = ptr('0x00400000');
let   g_target_module_name = MODULE_NAME;
let   g_is_retail_target   = true;

// Address table. Resolved from Ghidra full auto-analysis (see
// docs/findings/winmain-and-bootstrap.md for the bootstrap chain and
// docs/findings/sgl-renderer.md for the SGL renderer / frame-capture
// path). Convention: store the Ghidra VA (preferred-base form); rva()
// translates to runtime addresses on attach.
const ADDR = {
    // Bootstrap chain — entry → MFC AfxWinMain → CYourApp::InitInstance
    // → main loop.
    fn_winmain:             0x0064be10,  // FUN_0064be10 — thin Win32 → AfxWinMain trampoline
    fn_afx_winmain:         0x00655732,  // FUN_00655732 — MFC AfxWinMain dispatcher
    fn_init_instance:       0x00463240,  // FUN_00463240 — CYourApp::InitInstance (2589 B)
    fn_main_loop_driver:    0x004b70c0,  // FUN_004b70c0 — do/while around main_loop_body
    fn_main_loop_body:      0x004b8a40,  // FUN_004b8a40 — PeekMessage pump + dispatch + render
    fn_frame_limiter:       0x004bd180,  // FUN_004bd180 — Sleep(20-elapsed) gate
    fn_end_of_frame:        0x004b8ff0,  // FUN_004b8ff0 — post-render: present + screenshot trigger

    // InitInstance sub-chain (in call order). Each one is the gate
    // immediately before the next; if any returns 0 the engine exits.
    fn_sgl_load_dll:        0x004bad00,  // FUN_004bad00 — LoadLibrary(dll) + GetProcAddress×180
    fn_sgl_load_config:     0x004bc010,  // FUN_004bc010 — parse gl.cfg + game.ini
    fn_sgl_init:            0x004bc680,  // FUN_004bc680 — renderer init (calls fn_sgl_load_dll)
    fn_create_main_window:  0x004c0a20,  // FUN_004c0a20 — register class + CreateWindowEx + ShowCursor(0)
    fn_load_sgl_assets:     0x004bc880,  // FUN_004bc880 — arc_CreateContainerEx("sgl2d", 1) + load
    fn_main_window_resize:  0x004bccc0,  // FUN_004bccc0 — SetWindowPos + render-target rebind

    // Miles audio init wrapper. Useful as an anchor for "audio is up"
    // — installing the silent-audio hook here would let us hook BEFORE
    // the engine plays anything, but the AIL_* imports are resolved at
    // DLL-load (LoadLibrary("mss32.dll")), so we can hook those at
    // module-attach time and don't need this anchor.
    fn_audio_init:          0x00441e10,

    // Statically-linked CRT rand seeder — `__cdecl srand(unsigned)` (writes
    // the thread _holdrand at [getptd()+0x14]). The engine has no custom LCG;
    // all 346 randomness sites go through CRT _rand (0x639c03), and the game
    // seeds it via srand(timeGetTime()) at init + new-game start (FUN_00547f10
    // @ 0x547f10). Pinning this seed is the determinism lever for the in-game
    // scene (harbor ships / fog / water). See findings/engine-quirks.md.
    fn_srand:               0x00639bf6,  // FUN_00639bf6 — CRT srand(seed)

    // SGL renderer thunks — 6-byte `jmp [slot]` indirections through
    // the 180-entry function-pointer table at sgl_table_base. The
    // slot addresses below are the `_DAT_<slot>` values each thunk
    // dereferences; the slot contents are populated at startup by
    // fn_sgl_load_dll. See docs/findings/sgl-renderer.md.
    fn_thunk_swap_buffer:   0x004bb460,  // FUN_004bb460 — jmp [sgl_slot_swap_buffer] — engine present
    fn_thunk_grab_screen:   0x004bb550,  // FUN_004bb550 — jmp [sgl_slot_grab_screen] — built-in BMP dump
    fn_thunk_set_clipper:   0x004bb780,  // FUN_004bb780 — jmp [sgl_slot_set_clipper]
    fn_thunk_reset_clipper: 0x004bb740,  // FUN_004bb740 — jmp [sgl_slot_reset_clipper]
    fn_thunk_finish_3d:     0x004bb440,  // FUN_004bb440 — jmp [sgl_slot_finish_3d]
    fn_thunk_init_hw:       0x004bb570,  // FUN_004bb570 — jmp [sgl_slot_init_hw]

    // SGL function-pointer table base + key slots. Dump the full table
    // with `nix develop --command python3 tools/analyze/dump_sgl_table.py`.
    sgl_table_base:         0x006bbc28,  // first name[0] in the 180×68B (name + out_ptr) table
    sgl_slot_flip:          0x006da9ec,  // sgl_Flip — UNREFERENCED (engine never calls it)
    sgl_slot_swap_buffer:   0x006da9e8,  // sgl_SwapBuffer — the actual present
    sgl_slot_grab_screen:   0x006da9ac,  // sgl_GrabScreen — writes BMP to <gamedir>/grabs/
    sgl_slot_offscreen_to_front: 0x006da958,  // sgl_OffscreenToFront — alt present path (TBD if called)
    sgl_slot_reset_clipper: 0x006da938,
    sgl_slot_set_clipper:   0x006da928,
    sgl_slot_init_hw:       0x006da9a0,
    sgl_slot_finish_3d:     0x006da9f0,
    sgl_slot_shutdown:      0x006da884,  // sgl_ShotDown (sic) — renderer teardown

    // Frame-limiter touch-globals (timing state). NOTE: var_frame_counter
    // is bumped TWICE per main-loop iteration — once in fn_frame_limiter
    // (mid-frame, pre-render) and once in fn_end_of_frame (post-present).
    // For absolute frame index, divide by 2; for frame phase (mid vs end)
    // take mod 2. See docs/findings/sgl-renderer.md.
    var_frame_counter:    0x006dccec,  // u32 — bumped per limiter + per end_of_frame
    var_last_elapsed_ms:  0x006dccf0,  // u32 — ms-since-base last frame
    var_frame_delta_ms:   0x006dccf4,  // u32 — last frame's delta
    var_total_ms:         0x006dccf8,  // u32 — accumulated total ms
    var_base_time_ms:     0x006dccfc,  // u32 — base (subtracted from timeGetTime)

    // Other globals seen in the main loop body:
    var_shutdown_flag:    0x006da846,  // u8 — set to 1 on WM_QUIT
    var_windowed_mode:    0x006dcb94,  // u32 — windowed/fullscreen marker
    var_render_target_ix: 0x006dcd04,  // u32 — index into render-target array (always 0 windowed)

    // Mouse-position globals — the engine's *sole* cursor-position source.
    // Written by OnMouseMove (FUN_004c0d30, registered in the CWnd message
    // map at msgmap+0x14 for WM_MOUSEMOVE=0x200), which scales the message's
    // client coords into LOGICAL 800×600 space. Read by the per-frame poll
    // (fn_main_loop_body, hover/hit-test) and by the L/R button handlers
    // (FUN_004c0c20/_c60/_ca0/_ce0 = WM_LBUTTONDOWN/UP, WM_RBUTTONDOWN/UP),
    // which read these globals and IGNORE the message lParam. The engine
    // does NOT poll GetCursorPos for position — the SetCursorPos calls in
    // FUN_004bce../FUN_004bd340 only re-confine the OS cursor on resize.
    // ⇒ writing these two ints drives hover + clicks WITHOUT moving the
    // physical mouse. See docs/findings/input-trace.md §"Mouse-position globals".
    var_mouse_x:          0x006dab50,  // i32 — current logical cursor X (0..799)
    var_mouse_y:          0x006dab48,  // i32 — current logical cursor Y (0..599)
    fn_on_mouse_move:     0x004c0d30,  // FUN_004c0d30 — OnMouseMove (writes the two globals)

    // Scene/screen-state globals — found 2026-06-01 via the mem-dump oracle
    // (tools/analyze/memdiff_state.py) across menu/single-player/in-game.
    // The anchor sources (see anchorTick + findings/main-menu.md).
    var_game_mode:        0x006c3b18,  // u32 — 1 = in menus, 10 = in-game
    var_scrollmap_ptr:    0x006e51ac,  // u32 — the live CLightningView scrollmap object (DAT_006e51ac)
    var_subscreen_ptr:    0x006c7b20,  // u32 — current sub-screen object (0 on main menu)
    var_world_alloc:      0x006cba64,  // u32 — non-null once the game world is built (in-game)
    var_menu_hititem:     0x006cc6c0,  // u32 — clicked menu-item index (255 = none; colormap palette idx)

    // Built-in screenshot trigger bytes. Both must be non-zero entering
    // fn_end_of_frame for the engine to dump a BMP to <gamedir>/grabs/
    // and reset both to 0. Per-frame capture = write 0xff to both onEnter.
    var_screenshot_trigger_1: 0x006dcbd1,  // u8 — likely "screenshot key currently held" bit
    var_screenshot_trigger_2: 0x006dcc13,  // u8 — likely "modifier currently held" bit
};

// ─── runtime state ──────────────────────────────────────────────────────

let g_base = null;
let g_start_real_ms = Date.now();

// Window-hide. When true, every show-path API call (ShowWindow,
// ShowWindowAsync, SetWindowPos w/ SWP_SHOWWINDOW, SetWindowLong w/
// WS_VISIBLE) targeting a process-owned HWND gets rewritten to a hide.
// "Process-owned" = returned from a CreateWindowEx{A,W} we observed —
// so MessageBox / system error popups (which take a different kernel
// path) still surface for the human running the harness. v1 was a
// single-call latch on user32!ShowWindow and it was insufficient: the
// engine's MFC main window plus the D3D9-wrapper-internal window each
// have multiple show paths the engine drives during init.
let g_hide_window         = false;
let g_keep_window_style   = false;
let g_owned_hwnds         = {};  // key = hwnd hex string, val = {source}
// PostMessage target for input replay (force_input). Two sources, in priority:
//   1. g_dispatch_hwnd — the most recent HWND the engine itself routed a
//      message to via user32!DispatchMessage*. This is THE correct target:
//      the engine has demonstrably valid input plumbing for whatever HWND
//      DispatchMessage just hit. Updated continuously from
//      installInputRecorderHooks (always active when force_input is on, even
//      without --record-input — see init RPC).
//      CAVEAT (2026-06-02): the message pump dispatches to *every* thread
//      window, not just the game's — including the foreign top-levels the
//      C-runtime / OLE / IME spin up on this thread (`MSCTFIME UI`,
//      `CicMarshalWnd`, `OleMainThreadWndName`). If one of those pumps a
//      message between two scripted clicks, the naive "latch the last
//      dispatched HWND" logic retargets the next injected click *to the IME
//      window*, and the engine never sees it. This was the `new_game.jsonl`
//      → INGAME stall: the f326 confirm click landed on `MSCTFIME UI` instead
//      of the game frame, non-deterministically (depends on OS IME timing),
//      so the replay reached SUBSCREEN but never INGAME. Fix: only latch
//      g_dispatch_hwnd onto the engine's own window — identified by class
//      (the MFC frame + views are `Afx:...`; the foreign helpers are
//      `MSCTFIME UI` / `CicMarshalWndClass` / `OleMainThreadWndName`). See
//      hwndBelongsToGame(). Class-based (not identity- or GetAncestor-based)
//      because the engine routes input straight to the Afx frame — which is
//      a *separate top-level* from any render child, so an ancestor-walk to
//      g_create_hwnd_a fails — and because the MFC frame can be destroyed +
//      recreated during init (a fresh Afx HWND still matches by class).
//   2. g_create_hwnd_a — the latest HWND returned from CreateWindowExA, as
//      a startup fallback before the engine has dispatched anything yet.
//      Beware: the MFC frame window the engine creates first is sometimes
//      destroyed during init (verified live, 2026-05-24, IsWindow returns 0
//      after the first ~200ms) — so the create-time HWND is only useful as
//      an early bootstrap value.
let g_dispatch_hwnd       = null;  // updated by installInputRecorderHooks
let g_create_hwnd_a       = null;  // most recent CreateWindowExA return
let g_get_class_name      = null;  // NativeFunction(user32!GetClassNameA), lazy
let g_class_name_buf      = null;  // reusable 256-byte out buffer for the above
let g_dispatch_game_cache = {};    // hwndStr -> bool: is this a game window?
let g_dispatch_filtered   = {};    // hwndStr -> true once logged (dedupe noise)

// Manual frame counter. We bump it once per Present/Flip equivalent on
// the DDraw side, just like openrecet bumps it on every IDirect3DDevice8
// Present. Until the DDraw hook lands, this counts message-pump iterations
// instead — close enough for Phase A bootstrapping.
let g_manual_frame_counter = 0;
let g_sgl_fmt_probed = false;
let g_shutdown_reported    = false;  // emit engine_shutdown once on WM_QUIT

// Turbo, silent audio, force-resolution, input injection — all init-RPC-
// gated. Implementation lands as the engine addresses do.
let g_turbo_enabled        = false;
let g_turbo_step_ms        = 17;
// Virtual clock state. When turbo v2 is on, winmm!timeGetTime returns
// g_virtual_now_ms (for the main thread only); g_virtual_now_ms is bumped
// by g_turbo_step_ms on every frame_limiter entry. This is what makes the
// engine's *simulation* run faster, not just the loop iteration rate —
// see the v1 trade-off note above installTurboSleepHook().
let g_virtual_now_ms       = 0;
let g_clock_virtualised    = false;
// One-shot latch: have we corrected the boot-contaminated time accumulator yet?
// (Determinism mode; reset each init.) See the frame-limiter onEnter fix.
let g_det_total_ms_fixed   = false;
// In determinism mode (--rng-seed set) the virtual clock starts from this
// FIXED base instead of the real wall-clock, so the *absolute* virtual time the
// engine sees at any given frame is identical run-to-run. Without this, even
// with the RNG pinned, time-driven animation (harbor water / fog) is sampled at
// a different absolute-time phase each run → ~90k px of residual in-game drift.
// 0x10000000 ms (~3.1 days) is a sane, large tick baseline the engine's
// base-time subtraction logic is happy with.
const DETERMINISTIC_CLOCK_BASE_MS = 0x10000000;
let g_main_thread_id       = -1;    // captured on first frame_limiter entry
let g_silent_audio_enabled = false;
let g_force_windowed       = false;
let g_force_resolution_w   = 0;
let g_force_resolution_h   = 0;
// Fixed CRT-rand seed (--rng-seed). null = leave the engine's srand(timeGetTime())
// alone (non-deterministic). When set, the srand hook overwrites every seed
// argument with this value, so the whole CRT _rand sequence — and thus the
// in-game scene — replays identically across runs. The determinism pin that
// makes anchor captures past the menu (INGAME) bit-exact.
let g_rng_seed             = null;
// Cursor-clip release. The GOG wrapper ddraw.dll (and MFC) call
// user32!ClipCursor(&rect) to confine the host OS cursor to the game
// window's client area. Patrician 3 does this even when the window is
// hidden/off-screen, so the host cursor gets trapped against an invisible
// edge — the user can't move it past the (hidden) window's left edge until a
// desktop switch makes Windows drop the clip. For the RE/test harness we
// never want the engine confining the host cursor, so by default rewrite
// every ClipCursor(non-NULL) → ClipCursor(NULL) (release). See
// installCursorClipReleaseHook().
let g_release_cursor_clip       = true;
let g_cursor_clip_release_count = 0;
// Window rect override. When set ({w,h,x,y}, client size + screen position),
// the wrapper's borderless desktop-size takeover SetWindowPos is rewritten to
// an outer rect that yields a w×h CLIENT at (x,y), and the style is forced to
// a caption window (same path as keep_window_style). Gives a reliable,
// movable, sized titled window. Implies the force_windowed D3D9 hooks (the
// Windowed flip) regardless of g_force_windowed.
//
// Content note: this does NOT make the render 1:1. The GOG wrapper always
// draws its scene at the desktop's fullscreen 4:3 geometry (computed
// internally — not from any interceptable GetSystemMetrics / GetDeviceCaps /
// GetAdapterDisplayMode / GetClientRect, all verified non-firing), then D3D9
// windowed Present scales that to the client. So content fills the window
// undistorted only when w×h matches the desktop ASPECT (e.g. 1280×720 on a
// 16:9 desktop); a 4:3 800×600 window squishes it. For pixel-exact scene
// inspection use the engine's headless BMP grabs (--capture-frames), which
// are the pre-wrapper 800×600 surface and always correct. Forcing a small
// back-buffer to "fix" this just crops the quad (left gutter + zoom) — see
// findings/gog-ddraw-wrapper.md.
let g_window_rect          = null;  // {w,h,x,y} or null = no override
let g_adjust_window_rect   = null;  // NativeFunction(user32!AdjustWindowRect), lazy
// Input replay. g_input_trace is a sorted (by frame) array of
// {frame, msg, wparam, lparam, msg_name?} records. The replay hook drains
// entries with frame <= frameNo() each main-loop iteration, posting each
// one into the engine's message queue via user32!PostMessageA against
// g_game_main_hwnd. See installInputForceHook() for the timing rationale.
// Call tracer (parity diff, docs/plans/parity-diff-machinery.md §Phase 1).
// When enabled, Interceptor.attach onEnter on every Ghidra VA in
// g_call_trace_vas and emit {va, ret_va, frame} batched per frame. ret_va is
// module-relative (caller PC − module base). Pair with g_call_trace_frames
// to bound output on hot functions. The VA set should be Frida-safe-vetted
// (some functions destabilise the engine when hooked — see the planned
// bisect tool); until then scope it to a subsystem band from the harness.
let g_call_trace_enabled   = false;
let g_call_trace_vas       = [];      // [int] Ghidra VAs to hook
let g_call_trace_frames    = null;    // Set<int> or null (null = every frame)
let g_call_trace_buffer    = [];

// Memory-dump oracle: read LEN bytes from ADDR at the given engine frames and
// ship them to the driver as a binary blob. Diffing dumps across known states
// (menu-stable vs setup-stable) localises the discriminating state global —
// see tools/analyze/memdiff_state.py. [{addr, len, frame}], consumed once each.
let g_memdump_specs        = [];

// Anchor emission (mirrors openrecet anchor_trace / anchorTick): each frame,
// derive the named screen-state from the scene globals and emit
// {kind:'anchor', anchor:NAME, frame} on entry to a new state. The deterministic
// timeline pin for port↔retail alignment. Retail-only (RVAs are retail's).
let g_anchor_enabled       = false;
let g_anchor_last_state    = null;   // last emitted anchor name (edge detect)
let g_call_trace_hooked    = false;
let g_call_trace_n_ok      = 0;
let g_call_trace_n_fail    = 0;
const CALL_TRACE_FLUSH_AT  = 50000;   // hard cap on buffered events per batch

let g_input_force_active   = false;
let g_input_force_sync     = true;  // SendMessageA (sync) by default; PostMessageA when false
let g_input_trace          = [];    // raw-trace path: flat, ABSOLUTE-frame rows
let g_input_force_count    = 0;
// Anchor-gated segtrace replay (S3 piece 3). g_input_segs mirrors the parsed
// shape of src/input_segtrace.c (host-tested there): segment 0 (wait "") holds
// pre-anchor / raw-trace rows — base 0, i.e. absolute replay, the proven path —
// and each later segment waits on an anchor NAME, its rows' `frame`s RELATIVE to
// the frame that anchor fires on (rebased at replay time → turbo-immune: a load
// that stretches can't desync the inputs after it). The replay cursor
// (seg_i/row_i/seg_base) advances when an awaited anchor fires; g_pending_anchor
// is set by anchorTick on the state edge and consumed in installInputForceHook's
// onLeave (which owns the dispatch machinery) — the two run 1:1 per frame, the
// anchor note first. See findings/input-trace.md.
let g_input_segs           = [];    // [{wait:"NAME"|"", rows:[{frame,msg,wparam,lparam,msg_name}]}]
let g_seg_i                = 0;     // index of the current OPEN segment
let g_row_i                = 0;     // next row to dispatch in the current segment
let g_seg_base             = 0;     // abs frame the current segment opened on
let g_pending_anchor       = null;  // {name, frame} set by anchorTick, consumed by the drain
let g_post_message_a       = null;  // NativeFunction(user32!PostMessageA), bound at install
// Global-poke replay (default). Instead of injecting WM_MOUSEMOVE and hoping
// Windows/the wrapper preserve the lParam, write the engine's logical cursor
// globals (var_mouse_x/y) directly — the only thing the engine reads for
// position. Clicks still go through SendMessageA so the button handlers fire,
// but they read the globals we set (not the lParam), so position is exact.
// Crucially this never touches the OS cursor, so a replay can run while the
// user does other things. While replay is live we re-assert the held position
// every frame so a stray real WM_MOUSEMOVE (cursor wandering over the window)
// can't clobber the scripted position.
let g_input_via_globals    = true;
// Real-input suppression for hidden-window tests. When on, the engine's
// PeekMessage/GetMessage pump drops real mouse + keyboard messages (rewritten
// to WM_NULL), so the user moving/clicking over the (hidden) window can't
// perturb a replay. Our injected input is unaffected: in this mode ALL
// injected mouse events go via SendMessage, which bypasses the message queue
// entirely (the pump filter only ever sees real, queued input). Default on
// when replaying hidden (set by the harness); off for interactive / record.
let g_suppress_real_input  = false;
let g_mouse_x_ptr          = null;  // rva(var_mouse_x), bound at install
let g_mouse_y_ptr          = null;  // rva(var_mouse_y), bound at install
let g_mouse_hold_x         = null;  // last logical X written (null = nothing to hold yet)
let g_mouse_hold_y         = null;
// Lossless input recording (DispatchMessage* WM_* events → JSONL via send()).
let g_input_record_enabled = false;
let g_input_event_count    = 0;
// Screenshot trigger. Sorted-ascending list of engine frame numbers at which
// to poke the engine's built-in BMP-dump trigger bytes. Each frame fires
// once: we shift() the head off when the engine's frame counter reaches it.
// See installScreenshotTriggerHook() for the firing rule (≥-match, not ==).
let g_screenshot_frames_remaining = [];
let g_screenshot_fire_count       = 0;
// Anchor-relative capture (--capture-at-anchor NAME[+k]). Each spec fires once,
// on the frame the named anchor is *entered* (edge), arming an absolute
// screenshot at (entry_frame + offset) — it just computes the target frame at
// anchor-fire time and hands it to the existing g_screenshot_frames_remaining
// machinery, so anchor-relative and absolute captures share one code path.
// Robust to the frame-count non-determinism absolute --capture-frames suffers.
let g_capture_at_anchor = [];        // [{name, offset, done}]
// Native trace-studio proxy arm (cfg.sgl_arm = {anchor, offset, count}). When the
// named anchor first fires, call the staged proxy ddraw_Dll.dll's
// OrSglArmRelative(offset,count) so it captures `count` presents starting `offset`
// presents AFTER the anchor — relative to the proxy's OWN present clock, so no
// agent↔proxy clock alignment is needed. Gated: null ⇒ a silent no-op for every
// non-trace-studio capture. See tools/trace_studio_native/.
let g_sgl_arm = null;                // {anchor, offset, count}
let g_sgl_arm_done = false;
let g_sgl_arm_fn = null;             // NativeFunction(ddraw_Dll.dll!OrSglArmRelative), lazy
// Map of armed target-frame → human label ("INGAME" / "SUBSCREEN+5") so the
// fired screenshot_triggered event can carry a name the driver uses to write
// anchor_<label>.bmp instead of frame_<NNNNN>.bmp.
let g_capture_labels    = {};

// ─── state watch ─────────────────────────────────────────────────────────
// --watch NAME=0xVA:type probes: each frame we read the chosen engine globals
// and emit a {kind:'watch'} message ON CHANGE (the transitions are what
// localise behavior — see openrecet TAS framework). The ground-truth substrate
// for discovering scene/menu/in-game state globals before they become anchors.
let g_watches      = [];     // [{name, va, type}]
let g_watch_last   = {};     // name -> last stringified value (change detection)

// ─── helpers ────────────────────────────────────────────────────────────

function rva(va) { return g_base.add(va - IMAGE_BASE.toUInt32()); }
function nowMs()  { return (Date.now() - g_start_real_ms) | 0; }

// Read one watch spec's current value off the engine (rebased VA), typed.
// Returns a JS number (or hex string for ptr) or null on read fault.
function readWatch(w) {
    try {
        const p = rva(w.va);
        switch (w.type) {
            case 'u8':  return p.readU8();
            case 'i8':  return p.readS8();
            case 'u16': return p.readU16();
            case 'i16': return p.readS16();
            case 'i32': return p.readS32();
            case 'f32': return p.readFloat();
            case 'f64': return p.readDouble();
            case 'ptr': return p.readPointer().toString();
            case 'u32':
            default:    return p.readU32();
        }
    } catch (e) {
        return null;
    }
}

// Sample every watch; emit a {kind:'watch'} message listing only the values
// that changed since last frame (plus the full snapshot for context). No-op
// when no watches are configured. Called once per frame from the frame tick.
function watchTick(frame) {
    if (!g_watches.length) return;
    const values = {};
    const changed = [];
    for (let i = 0; i < g_watches.length; i++) {
        const w = g_watches[i];
        const v = readWatch(w);
        values[w.name] = v;
        const key = String(v);
        if (g_watch_last[w.name] !== key) {
            changed.push(w.name);
            g_watch_last[w.name] = key;
        }
    }
    if (changed.length) {
        send({kind: 'watch', frame: frame, values: values, changed: changed,
              t_ms: nowMs()});
    }
}

// Derive the current named screen-state from the scene globals and emit an
// anchor on entry to a new state. States (found via the mem-dump oracle):
//   INGAME      var_game_mode == 10 (game world built)
//   SUBSCREEN   in menus (mode==1) with a sub-screen object allocated
//               (single-player / new-game setup / in-game pause→quit menu)
//   MAIN_MENU   in menus, no sub-screen (the resting Hauptmenu)
//   BOOT        before any of the above resolve
// Mirrors openrecet's anchor_trace; retail-only (the RVAs are retail's).
function anchorTick(frame) {
    if (!g_is_retail_target) return;
    // Run the state derivation if ANY consumer is active: anchor emission
    // (writes anchors.jsonl), anchor-relative capture (arms a screenshot on the
    // entry edge), or segtrace replay (gates each segment on its {wait} anchor).
    // The edge detection is shared.
    if (!g_anchor_enabled && g_capture_at_anchor.length === 0 &&
        !inputSegActive() && !g_sgl_arm && !g_probe_mode &&
        !(g_sim_write_enabled && g_sim_write_active)) return;
    let state;
    try {
        const mode      = rva(ADDR.var_game_mode).readU32();
        const subscreen = rva(ADDR.var_subscreen_ptr).readU32();
        if (mode === 10)            state = 'INGAME';
        else if (subscreen !== 0)   state = 'SUBSCREEN';
        else                        state = 'MAIN_MENU';
    } catch (e) {
        return;  // globals not mapped yet (very early boot)
    }
    if (state !== g_anchor_last_state) {
        g_anchor_last_state = state;
        if (g_anchor_enabled) {
            send({kind: 'anchor', anchor: state, frame: frame, t_ms: nowMs()});
        }
        // Tee the firing to the segtrace replay: if the next segment waits on
        // this state, note it so the drain opens that segment (base = `frame`).
        inputReplayNoteAnchor(state, frame);
        if (state === 'INGAME') {
            dumpScrollmapGeom(frame); dumpScrollmapObjects(frame);
            simWriteFinalize(frame);   // build done — emit the creator-chain summary
            simObjArm(state, frame);   // arm the leaf-blit trace for the next pass
            g_tick_diff_armed = true;  // real daily ticks start now
        }
        armCaptureAtAnchor(state, frame);
        armSglProxy(state, frame);
    }
}

// Native trace-studio: when the configured anchor first fires, call the staged
// proxy's OrSglArmRelative(offset,count) (relative to the proxy's own present
// clock). Resolved lazily off the loaded ddraw_Dll.dll module. No-op unless
// cfg.sgl_arm was set (so it never touches a normal capture).
function armSglProxy(state, frame) {
    if (!g_sgl_arm || g_sgl_arm_done || state !== g_sgl_arm.anchor) return;
    try {
        if (!g_sgl_arm_fn) {
            let m = Process.findModuleByName('ddraw_Dll.dll') ||
                    Process.findModuleByName('ddraw_dll.dll');
            const fn = m ? m.findExportByName('OrSglArmRelative') : null;
            if (!fn) { log('sgl_arm: OrSglArmRelative not found (proxy ddraw_Dll.dll not staged?)'); return; }
            g_sgl_arm_fn = new NativeFunction(fn, 'void', ['uint', 'uint'], 'stdcall');
        }
        g_sgl_arm_fn(g_sgl_arm.offset >>> 0, g_sgl_arm.count >>> 0);
        g_sgl_arm_done = true;
        send({kind: 'sgl_arm', anchor: g_sgl_arm.anchor, offset: g_sgl_arm.offset,
              count: g_sgl_arm.count, frame: frame, t_ms: nowMs()});
        log('sgl_arm: OrSglArmRelative(+' + g_sgl_arm.offset + ', ' + g_sgl_arm.count +
            ') on anchor ' + state + ' @ f=' + frame);
    } catch (e) { log('sgl_arm fault: ' + e); }
}

// On first INGAME entry, dump the live CLightningView scrollmap geometry off
// DAT_006e51ac — the ground-truth framing the port must match (the one piece
// the port can't derive offline: findings/save-load.md "bring-up map"). Reads
// the viewport rect (+0x14/0x18 origin, +0x2c/0x30 extent), tile geometry
// (+0x510/0x514 tile, +0x4d0/0x4d4 half), scroll cell (+0xc640 row/+0xc644
// col), render origin (+0xc650/0xc654), grid dims (+0xc314/0xc318) and the
// tile-sprite table (+0x98). Emits {kind:'scrollmap_geom'} + a log line.
let g_scrollmap_geom_done = false;
function dumpScrollmapGeom(frame) {
    if (g_scrollmap_geom_done) return;
    try {
        const obj = rva(ADDR.var_scrollmap_ptr).readU32();
        if (!obj) return;                 // not built yet — retry next entry
        g_scrollmap_geom_done = true;
        const base = ptr(obj);
        const i32 = (off) => base.add(off).readS32();
        const u32 = (off) => base.add(off).readU32();
        const g = {
            obj:        '0x' + obj.toString(16),
            vp_x:       i32(0x14),  vp_y:    i32(0x18),
            vp_w:       i32(0x2c),  vp_h:    i32(0x30),
            tile_w:     i32(0x510), tile_h:  i32(0x514),
            half_w:     i32(0x4d0), half_h:  i32(0x4d4),
            scroll_row: i32(0xc640), scroll_col: i32(0xc644),
            origin_x:   i32(0xc650), origin_y: i32(0xc654),
            grid_w:     i32(0xc314), grid_h:  i32(0xc318),
            tile_table: '0x' + u32(0x98).toString(16),
        };
        send({kind: 'scrollmap_geom', frame: frame, t_ms: nowMs(), geom: g});
        log('SCROLLMAP_GEOM ' + JSON.stringify(g));
    } catch (e) {
        log('SCROLLMAP_GEOM read fault: ' + e);
    }
}

// On first INGAME entry, dump the live in-game SIM-OBJECT layer off the
// CLightningView (DAT_006e51ac) — the keystone for M3 (the buildings / city
// wall / warehouses absent in the port). RE (this session, findings/save-load
// §pm26 + FUN_00591440/FUN_0055d700): the static `.town` carries only terrain
// (layer0 @ +0xc308) + vegetation (layer1 @ +0xc30c); the BUILDINGS are runtime
// SIM OBJECTS referenced through a third, world-build-populated structure —
//   * `+0xc310`  = a per-cell OBJECT-ID grid (W·H, 4-byte cells: u16 id@0, u8@2)
//   * `+0x3fc`   = the OBJECT TABLE: id → object* (linked-list head; next =
//                  FUN_00559970); each object draws itself via vtable[8]
//                  (FUN_00591440's c310 walk) — NOT the +0x98 tile table.
// This dump confirms the mechanism empirically + captures the fresh-new-game
// placements so the port can render them. Reads c310 in one byteArray (fast),
// histograms the object ids, and samples the +0x3fc objects (vtable + a couple
// of fields). Emits {kind:'scrollmap_objects'} + a log line. Read-only.
let g_scrollmap_objects_done = false;
function dumpScrollmapObjects(frame) {
    if (g_scrollmap_objects_done) return;
    try {
        const obj = rva(ADDR.var_scrollmap_ptr).readU32();
        if (!obj) return;                 // not built yet — retry next entry
        g_scrollmap_objects_done = true;
        const base = ptr(obj);
        const i32 = (off) => base.add(off).readS32();
        const u32 = (off) => base.add(off).readU32();
        const grid_w = i32(0xc314), grid_h = i32(0xc318);
        const c308 = u32(0xc308), c30c = u32(0xc30c), c310 = u32(0xc310);
        const tbl_3fc = u32(0x3fc);

        // Helper: count non-zero u16-id cells in a W·H·4 grid (one readByteArray).
        function gridStats(gptr, cap) {
            const out = {nz: 0, sample: [], hist: {}};
            if (!gptr || grid_w <= 0 || grid_h <= 0 ||
                grid_w > 4096 || grid_h > 4096) return out;
            const raw = ptr(gptr).readByteArray(grid_w * grid_h * 4);
            const dv = new DataView(raw);
            for (let i = 0; i < grid_w * grid_h; i++) {
                const id = dv.getUint16(i * 4, true);
                if (id === 0) continue;
                out.nz++;
                out.hist[id] = (out.hist[id] | 0) + 1;
                if (out.sample.length < (cap | 0)) {
                    out.sample.push({
                        r: (i / grid_w) | 0, c: i % grid_w, id: id,
                        b2: dv.getUint8(i * 4 + 2), b3: dv.getUint8(i * 4 + 3),
                    });
                }
            }
            return out;
        }

        const ov = gridStats(c310, 140);                 // the object-id overlay
        const l0 = gridStats(c308, 0);                    // terrain (sanity)
        const l1 = gridStats(c30c, 0);                    // vegetation (sanity)

        // Probe the +0x3fc object table for the most-common object ids.
        const ids = Object.keys(ov.hist).map(Number)
                          .sort((a, b) => ov.hist[b] - ov.hist[a]);
        const objs = [];
        if (tbl_3fc) {
            const t = ptr(tbl_3fc);
            for (let k = 0; k < Math.min(16, ids.length); k++) {
                const id = ids[k];
                const op = t.add(id * 4).readU32();
                const info = {id: id, count: ov.hist[id],
                              obj: '0x' + op.toString(16)};
                if (op) {
                    try {
                        const o = ptr(op);
                        info.vtbl = '0x' + o.readU32().toString(16);
                        info.f16  = o.add(0x16).readU16();   // the sVar3 field
                    } catch (e) { info.err = String(e); }
                }
                objs.push(info);
            }
        }

        // +0xc634 object array.  pm63 CORRECTION: this is NOT the buildings.
        // +0xc638 is a u16 COUNT (the walker FUN_0059a320 reads `word
        // [esi+0xc638]`); the dword reads 0x00400002 = {count 2, capacity 0x40}.
        // So +0xc634 holds only 2 objects — the buildings render through the
        // OBJECT PASS (FUN_00591440 @ 0x591596) over the c30c (layer-1) tile
        // grid, NOT this list (see the c30c_grid dump below).  Read the true
        // u16 count; sample ptr + vtable + type byte (+0x2c).
        const c634 = u32(0xc634), c638 = base.add(0xc638).readU16();
        const c634_cap = base.add(0xc63a).readU16();
        const c634_sample = [];
        if (c634 && c638 > 0 && c638 < 100000) {
            const arr = ptr(c634);
            for (let k = 0; k < Math.min(20, c638); k++) {
                try {
                    const op = arr.add(k * 4).readU32();
                    const e = {i: k, obj: '0x' + op.toString(16)};
                    if (op > 0x10000) {
                        const o = ptr(op);
                        e.vtbl = '0x' + o.readU32().toString(16);
                        e.t2c = o.add(0x2c).readU8();
                    }
                    c634_sample.push(e);
                } catch (_) { break; }
            }
        }

        // Full live c30c (layer-1) grid → c30c_grid.bin (binary payload). The
        // faithful building overlay (pm63): the runtime world-build adds the
        // building/dock/structure tiles to this grid (live ~2815 tile!=0 cells
        // vs the .town file's 2242); the diff vs the file IS the building set,
        // drawn through FUN_00591440's object pass (the port's draw_objects).
        if (c30c && grid_w > 0 && grid_h > 0 && grid_w * grid_h < 4000000) {
            const gb = ptr(c30c).readByteArray(grid_w * grid_h * 4);
            send({kind: 'c30c_grid', frame: frame, grid_w: grid_w,
                  grid_h: grid_h, c30c: '0x' + c30c.toString(16)}, gb);
        }

        // Full live c308 (layer-0 TERRAIN) grid → c308_grid.bin (pm68): the
        // faithful terrain co-registration check. The captured shadows align
        // with retail's LIVE layer-0; if the runtime scatters/edits terrain
        // detail (grass variations, dirt, flowers) vs the .town file, the
        // port's draw_layer (which reads the file) won't co-register. The diff
        // vs the .town file is exactly that runtime delta.
        if (c308 && grid_w > 0 && grid_h > 0 && grid_w * grid_h < 4000000) {
            const gb0 = ptr(c308).readByteArray(grid_w * grid_h * 4);
            send({kind: 'c308_grid', frame: frame, grid_w: grid_w,
                  grid_h: grid_h, c308: '0x' + c308.toString(16)}, gb0);
        }

        send({kind: 'scrollmap_objects', frame: frame, t_ms: nowMs(),
              grid_w: grid_w, grid_h: grid_h,
              c308: '0x' + c308.toString(16), l0_nonzero: l0.nz,
              c30c: '0x' + c30c.toString(16), l1_nonzero: l1.nz,
              c310: '0x' + c310.toString(16), c310_nonzero: ov.nz,
              tbl_3fc: '0x' + tbl_3fc.toString(16),
              c634: '0x' + c634.toString(16), c634_count: c638,
              c634_cap: c634_cap, c634_sample: c634_sample,
              marker_count: i32(0xc6d0), overlay_count: i32(0x520),
              c310_distinct_ids: ids.length, c310_id_hist: ov.hist,
              c310_sample: ov.sample, objs: objs});
        log('SCROLLMAP_C634 count=' + c638 + ' base=0x' + c634.toString(16));
        log('SCROLLMAP_OBJECTS c310_nz=' + ov.nz + ' distinct=' + ids.length +
            ' (l0=' + l0.nz + ' l1=' + l1.nz + ') markers=' + i32(0xc6d0) +
            ' overlay=' + i32(0x520));
    } catch (e) {
        log('SCROLLMAP_OBJECTS read fault: ' + e);
    }
}

// ─── SIM-OBJECT leaf-blit trace (M3 first pixels) ───────────────────────
// Capture the live object-render pass (FUN_00591440 → composite walk
// FUN_00558560/FUN_005599d0 → leaf blit FUN_00559470) at the first settled
// INGAME frame, FULLY EXPANDED into individual leaf blits. The port has no
// sim/placement, so this snapshot drives the first buildings on screen (baked
// as a static table, rendered through the ported lcr_parse + a new blit_anim;
// see docs/findings/ingame-sim-objects.md §"Port plan").
//
// Mechanism (RE this session, r2 on FUN_00559470 — the leaf contract):
//   FUN_00559470(anim, plc):                  // plc = drawn_obj+8
//     rot   = (plc[0xc]*anim[0x14] + 0x80)>>8 & (anim[0x14]-1)   // orient→rot
//     frame = anim[0x18][rot] + plc[0xd]*12   // {src_x@0,src_y@2,w@4,h@6,
//                                             //  off_x@8,off_y@0xa}  (all s16)
//     sgl_SetRenderSource(anim[0x34])         // the texture handle
//     dst_y = scrollmap.vtbl[0x70]() + frame.off_y + plc[0xa] - scrollmap[0xc654]
//     dst_x = scrollmap.vtbl[0x6c]() + frame.off_x + plc[6]   - scrollmap[0xc650]
//     sgl_DrawBitmapRect(frame.src_x, frame.src_y, dst_x, dst_y, frame.w, frame.h)
//
// We hook FUN_00559470 (anim/plc context) + DrawBitmapRect (the final rect,
// filtered to the leaf's call-site retaddr 0x559516 so terrain blits are
// excluded), and a handle→.aim map (texture-load DLL exports). Each leaf emits
// {kind:'simleaf', ...} with the resolved frame record AND the final blit rect
// — self-validating ground truth: the port's lcr_frame() must reproduce `fr`,
// and its transform the `blit` rect. Armed once at INGAME for a single frame.
// The sim-object render pass FUN_00591440 walks the c310 object grid and
// composite-recurses each object. There are TWO leaf-blit variants, both
// SetRenderSource(anim+0x34) → DrawBitmapRect:
//   * FUN_00559470 (call-site 0x559516) — the creature/NPC/animal/market path
//     (classes 0x6753e8/0x6765c8/0x6766f8, getter → registry[+0x78]).
//   * FUN_0056b980 (call-site 0x56ba82) — the multi-cell LANDMARK/building path
//     (class 0x6758f8, inline registry 0x6e1950, with a per-object
//     SetConstantColor tint + a 2-level frame table).
// Rather than special-case both, capture EVERY DrawBitmapRect whose return
// address falls in the creature/landmark draw region [0x558000,0x56c000) — i.e.
// both leaves and anything they recurse into — with the bound source + the
// active constant color. That is the full building+population snapshot the port
// replays. (FUN_00559470's args additionally enrich the creature leaves with
// plc/orient/frame-record context, for the eventual lcr_parse-driven port +
// cross-validation.) See docs/findings/ingame-sim-objects.md.
const SIMOBJ_LEAF_VA   = 0x00559470;   // FUN_00559470 creature leaf blit
const SIMOBJ_LEAF_RET  = 0x00559516;   // its DrawBitmapRect call-site retaddr
const SIMOBJ_DRAWRECT_VA = 0x004bb330; // FUN_004bb330 sgl_DrawBitmapRect thunk
const SIMOBJ_SRC_VA      = 0x004bb9c0; // FUN_004bb9c0 sgl_SetRenderSource thunk
const SIMOBJ_COLOR_VA    = 0x004bb870; // FUN_004bb870 sgl_SetConstantColor thunk
// Scrollmap render region: the tile-blit helpers (0x55xxxx), the terrain/object
// walkers (0x58xxxx–0x59xxxx) and the creature leaves all live here. Captures
// the full scrollmap draw (terrain/trees/buildings/creatures); the distiller
// filters by texture to the categories the port doesn't already draw. Excludes
// UI/chrome/text blits (0x42xxxx/0x4axxxx).
const SIMOBJ_REGION_LO   = 0x00550000;
const SIMOBJ_REGION_HI   = 0x005a0000; // (exclusive)
const SIMOBJ_EVENT_CAP = 16000;
let g_simobj_trace_enabled = false;
let g_simobj_armed   = false;   // INGAME reached → capture next frame's pass
let g_simobj_done    = false;   // one frame captured → stop
let g_simobj_target  = -1;      // the frame number being captured (latched)
let g_simobj_count   = 0;
let g_simobj_pending = null;    // creature {anim,plc...} from FUN_00559470 entry
let g_simobj_cur_src = 0;       // last sgl_SetRenderSource arg (bound texture)
let g_simobj_cur_color = 0xffffffff; // last sgl_SetConstantColor arg (tint)
const g_simobj_tex_names = {};  // texture handle (u32) → loaded path
const g_simobj_bt_seen = {};    // call-site ret → #backtraces emitted (discovery)
const SIMOBJ_BT_PER_SITE = 2;   // backtraces to emit per distinct call-site

function simObjArm(state, frame) {
    if (!g_simobj_trace_enabled || g_simobj_done || g_simobj_armed) return;
    if (state !== 'INGAME') return;
    g_simobj_armed = true;
    log('simobj: armed at INGAME f=' + frame + ' (capturing the next pass)');
}

// handle→path map: hook the texture-load DLL exports onLeave. The handle a
// loader returns is what gets stored at anim+0x34 and bound via
// SetRenderSource (the port's ensure_tex does the identical thing). The SGL
// DLL is NOT loaded at init time (it's LoadLibrary'd during InitInstance), so
// this is installed lazily from the frame tick — by frame 1 the DLL is up,
// well before the world-load texture burst (~frame 337). One-shot.
let g_simobj_texhook_done = false;
let g_simobj_cur_key = 0;       // last sgl_SetColorKey arg (active at next load)
const g_simobj_tex_keys = {};   // .aim path → colorkey it was loaded with
function installSimObjTexHooks() {
    if (g_simobj_texhook_done) return;
    const sgl = Process.findModuleByName(SGL_DLL_NAME);
    if (!sgl) return;             // DLL not loaded yet — retry next tick
    g_simobj_texhook_done = true;
    // Track the colorkey set right before each load (the port must load each
    // sprite with the same key for transparency to match).
    const ck = sgl.findExportByName('sgl_SetColorKey');
    if (ck) Interceptor.attach(ck, {
        onEnter: function (a) { g_simobj_cur_key = a[0].toInt32() >>> 0; },
    });
    let n = 0;
    ['sgl_LoadMemoryTexture', 'sgl_LoadTexture', 'sgl_LoadTextureFromMem']
    .forEach(function (name) {
        const exp = sgl.findExportByName(name);
        if (!exp) return;
        Interceptor.attach(exp, {
            onEnter: function (a) {
                try { this.p = a[0].readAnsiString(); } catch (_) { this.p = null; }
                this.k = g_simobj_cur_key >>> 0;
            },
            onLeave: function (ret) {
                if (this.p) {
                    g_simobj_tex_names[ret.toUInt32() >>> 0] = this.p;
                    if (!(this.p in g_simobj_tex_keys))
                        g_simobj_tex_keys[this.p] = this.k;
                }
            },
        });
        n++;
    });
    log('simobj: texture-name hooks installed (' + n + ' loaders)');
}

function installSimObjTrace() {
    // Leaf blit FUN_00559470(anim, plc): stash the anim/plc context + resolve
    // the frame record exactly as the engine does, so the next DrawBitmapRect
    // (the leaf's own) can emit a complete event.
    Interceptor.attach(rva(SIMOBJ_LEAF_VA), {
        onEnter: function (args) {
            if (!g_simobj_armed || g_simobj_done) return;
            try {
                const anim = args[0], plc = args[1];
                const rotcount = anim.add(0x14).readU32();
                const orient   = plc.add(0xc).readU8();
                const subframe = plc.add(0xd).readU8();
                const tex      = anim.add(0x34).readU32() >>> 0;
                let rot = 0, fr = null;
                if (rotcount > 0) {
                    rot = (((orient * rotcount + 0x80) >>> 8) & (rotcount - 1)) >>> 0;
                    try {
                        const base = anim.add(0x18).readPointer();
                        const bank = base.add(rot * 4).readPointer();
                        const f    = bank.add(subframe * 12);
                        fr = {sx: f.add(0).readS16(),  sy: f.add(2).readS16(),
                              w:  f.add(4).readS16(),  h:  f.add(6).readS16(),
                              ox: f.add(8).readS16(),  oy: f.add(0xa).readS16()};
                    } catch (_) {}
                }
                g_simobj_pending = {
                    anim: anim.toUInt32() >>> 0, tex: tex,
                    plc_x: plc.add(6).readS16(), plc_y: plc.add(0xa).readS16(),
                    orient: orient, subframe: subframe, rotcount: rotcount,
                    rot: rot, fr: fr};
            } catch (e) { g_simobj_pending = null; }
        },
    });

    // Track the bound source + tint color (both leaf variants set them before
    // the blit). Always on (cheap) so they're current at DrawBitmapRect time.
    Interceptor.attach(rva(SIMOBJ_SRC_VA), {
        onEnter: function (args) { g_simobj_cur_src = args[0].toInt32() >>> 0; },
    });
    Interceptor.attach(rva(SIMOBJ_COLOR_VA), {
        onEnter: function (args) { g_simobj_cur_color = args[0].toInt32() >>> 0; },
    });

    // DrawBitmapRect(sx,sy,dx,dy,w,h): capture every blit issued from the
    // creature/landmark draw region (both leaf variants + their recursion).
    Interceptor.attach(rva(SIMOBJ_DRAWRECT_VA), {
        onEnter: function (args) {
            if (!g_simobj_armed || g_simobj_done) return;
            let ret = 0;
            try { ret = this.returnAddress.sub(g_base).add(IMAGE_BASE).toUInt32(); }
            catch (_) { return; }
            if (ret < SIMOBJ_REGION_LO || ret >= SIMOBJ_REGION_HI) {
                g_simobj_pending = null; return;   // not a sim-object leaf
            }
            // Latch the first captured frame; stop once it advances.
            if (g_simobj_target < 0) g_simobj_target = g_manual_frame_counter;
            if (g_manual_frame_counter !== g_simobj_target) {
                g_simobj_done = true; g_simobj_armed = false;
                send({kind: 'simleaf_summary', frame: g_simobj_target,
                      count: g_simobj_count, t_ms: nowMs()});
                log('simobj: captured ' + g_simobj_count + ' leaf blits @ f=' +
                    g_simobj_target);
                return;
            }
            if (g_simobj_count >= SIMOBJ_EVENT_CAP) return;
            g_simobj_count++;
            // Creature-leaf context (plc/orient/fr) iff this blit came straight
            // from FUN_00559470 (its pending matches; landmark leaves have none).
            const p = (ret === SIMOBJ_LEAF_RET) ? g_simobj_pending : null;
            g_simobj_pending = null;
            const tex = g_simobj_cur_src >>> 0;
            const tname = g_simobj_tex_names[tex] || null;
            const ev = {kind: 'simleaf', frame: g_simobj_target, i: g_simobj_count,
                  ret: '0x' + ret.toString(16),
                  tex: '0x' + tex.toString(16),
                  tex_name: tname,
                  key: (tname && (tname in g_simobj_tex_keys))
                       ? '0x' + (g_simobj_tex_keys[tname] >>> 0).toString(16) : null,
                  color: '0x' + (g_simobj_cur_color >>> 0).toString(16),
                  blit: {sx: args[0].toInt32(), sy: args[1].toInt32(),
                         dx: args[2].toInt32(), dy: args[3].toInt32(),
                         w:  args[4].toInt32(), h:  args[5].toInt32()}};
            if (p) {
                ev.anim = '0x' + p.anim.toString(16);
                ev.plc_x = p.plc_x; ev.plc_y = p.plc_y;
                ev.orient = p.orient; ev.subframe = p.subframe;
                ev.rotcount = p.rotcount; ev.rot = p.rot; ev.fr = p.fr;
            }
            // Discovery: emit a backtrace the first few times each distinct
            // call-site appears, to map the renderer chain (which grid walker
            // drives the building/terrain tile blits).
            const seen = g_simobj_bt_seen[ev.ret] | 0;
            if (seen < SIMOBJ_BT_PER_SITE) {
                g_simobj_bt_seen[ev.ret] = seen + 1;
                try {
                    ev.bt = Thread.backtrace(this.context, Backtracer.ACCURATE)
                                  .slice(0, 12).map(gva);
                } catch (_) {}
            }
            send(ev);
        },
    });
    log('simobj: leaf-blit trace installed (arms at INGAME)');
}

// On entry to `state` at `frame`, arm any pending --capture-at-anchor spec for
// that state: compute target = frame + offset, splice it into the sorted
// screenshot list (so the existing fn_end_of_frame hook fires it), and remember
// its label. Each spec fires once (first entry only). If target is already past
// (offset 0 and this iteration's end_of_frame ran first), the hook's ≥-rule
// still fires it on the next end_of_frame — the same +1 behaviour absolute
// --capture-frames has.
function armCaptureAtAnchor(state, frame) {
    if (g_capture_at_anchor.length === 0) return;
    for (let i = 0; i < g_capture_at_anchor.length; i++) {
        const spec = g_capture_at_anchor[i];
        if (spec.done || spec.name !== state) continue;
        spec.done = true;
        const target = (frame + spec.offset) >>> 0;
        let j = 0;
        while (j < g_screenshot_frames_remaining.length &&
               g_screenshot_frames_remaining[j] < target) j++;
        g_screenshot_frames_remaining.splice(j, 0, target);
        const label = spec.offset ? (spec.name + '+' + spec.offset) : spec.name;
        g_capture_labels[target] = label;
        send({kind: 'capture_at_anchor_armed', anchor: spec.name,
              offset: spec.offset, target_frame: target, frame: frame,
              label: label, t_ms: nowMs()});
        log('capture-at-anchor armed: ' + label + ' → target f=' + target +
            ' (anchor ' + state + ' entered @ f=' + frame + ')');
    }
}

// Fire any memory-dump spec due at `frame` (>=-match so turbo skips can't miss
// it). Ships LEN bytes from ADDR as a binary blob alongside a {kind:'mem_dump'}
// envelope. Each spec fires once.
function memDumpTick(frame) {
    if (!g_memdump_specs.length) return;
    for (let i = 0; i < g_memdump_specs.length; i++) {
        const m = g_memdump_specs[i];
        if (m.done || frame < m.frame) continue;
        m.done = true;
        try {
            const bytes = rva(m.addr).readByteArray(m.len);
            send({kind: 'mem_dump', frame: frame, addr: m.addr, len: m.len,
                  t_ms: nowMs()}, bytes);
        } catch (e) {
            err('memDumpTick', 'addr=0x' + (m.addr >>> 0).toString(16) +
                ' len=' + m.len + ': ' + e.message);
        }
    }
}
function log(msg) { send({kind: 'log',   msg: String(msg)}); }
function err(where, msg) { send({kind: 'error', where: String(where), msg: String(msg)}); }

function vtableSlot(thisPtr, idx) {
    return thisPtr.readPointer().add(idx * Process.pointerSize).readPointer();
}

function frameNo() { return g_manual_frame_counter; }

// Best-effort "which module issued this call" tag, for root-cause logging.
// Walks the first few accurate-backtrace frames and returns the first
// owning module name (e.g. "ddraw.dll", "mfc42.dll"). '?' if undeterminable.
function callerModuleTag(ctx) {
    try {
        const bt = Thread.backtrace(ctx, Backtracer.ACCURATE).slice(0, 5);
        for (let i = 0; i < bt.length; i++) {
            const m = Process.findModuleByAddress(bt[i]);
            if (m) return m.name;
        }
    } catch (e) {}
    return '?';
}

// Compute the OUTER window size (cx, cy for SetWindowPos) that yields a
// clientW×clientH client area for a standard caption window. Uses
// user32!AdjustWindowRect so the caption/frame insets are exact for the
// running theme instead of the hard-coded 806×629 fudge in force_windowed.py.
// Falls back to a +6/+29 inset if AdjustWindowRect can't be bound.
function adjustedOuterSize(clientW, clientH) {
    try {
        if (!g_adjust_window_rect) {
            const u32 = Process.findModuleByName('user32.dll');
            const fn = u32 && u32.findExportByName('AdjustWindowRect');
            if (fn) {
                g_adjust_window_rect = new NativeFunction(
                    fn, 'int', ['pointer', 'uint32', 'int'], 'stdcall');
            }
        }
        if (g_adjust_window_rect) {
            const rect = Memory.alloc(16);
            rect.add(0).writeS32(0);
            rect.add(4).writeS32(0);
            rect.add(8).writeS32(clientW);
            rect.add(12).writeS32(clientH);
            // WS_CAPTION|WS_SYSMENU|WS_VISIBLE, no menu.
            g_adjust_window_rect(rect, 0x10c80000, 0);
            const cw = rect.add(8).readS32() - rect.add(0).readS32();
            const ch = rect.add(12).readS32() - rect.add(4).readS32();
            if (cw > 0 && ch > 0) return {cw: cw, ch: ch};
        }
    } catch (e) {}
    return {cw: clientW + 6, ch: clientH + 29};
}

// ─── window-hide multi-API hooks ────────────────────────────────────────
// SW_HIDE = 0, SW_SHOW = 5 (WinUser.h, fixed since 9x).
// SWP_SHOWWINDOW = 0x40, SWP_HIDEWINDOW = 0x80 (winuser.h).
// GWL_STYLE = -16, WS_VISIBLE = 0x10000000 (winuser.h).
//
// Show paths the engine actually drives during init (mapped from
// docs/decompiled/all.c and confirmed live by 2026-05-24 smoke runs):
//
//   1. user32!ShowWindow(hwnd, SW_SHOW=5)  — first call from FUN_0065348d
//      (MFC CWnd::ShowWindow), reached via FUN_004c0a20 right after the
//      sole CreateWindowExA call site at FUN_00650acb:333232. This was
//      what the old single-call latch caught; latch alone wasn't enough.
//   2. wrapper ddraw.dll's D3D9 device-init path likely re-shows the
//      focus HWND (D3D9 windowed-mode CreateDevice tends to call
//      ShowWindow + SetWindowPos on the focus window). Not visible in
//      Patrician3.exe's decompile because the call originates from
//      ddraw.dll (the D3D9 wrapper, not MS DDraw — see engine-quirks.md).
//
// Strategy: track every HWND returned by CreateWindowEx{A,W} in
// g_owned_hwnds. For each of the four show-path APIs, if the target
// HWND is owned, force the call to a hide. MessageBox / system error
// popups take a kernel-internal create path that doesn't surface as a
// user32!CreateWindowEx return, so they pass through untouched.
const SW_HIDE          = 0;
const SW_SHOW          = 5;
const SWP_SHOWWINDOW   = 0x40;
const SWP_HIDEWINDOW   = 0x80;
const SWP_NOSIZE       = 0x01;
const SWP_NOMOVE       = 0x02;
const SWP_FRAMECHANGED = 0x20;
const GWL_STYLE        = -16;
const GWL_EXSTYLE      = -20;
const WS_VISIBLE       = 0x10000000;
const WS_CAPTION       = 0x00c00000;
const WS_SYSMENU       = 0x00080000;
const WS_POPUP         = 0x80000000;
const WS_EX_TOPMOST    = 0x00000008;

function hwndKey(h) { return h.toString(); }
function isOwnedHwnd(h) {
    return h && !h.isNull() && hwndKey(h) in g_owned_hwnds;
}

function markOwnedHwnd(h, source) {
    if (!h || h.isNull()) return;
    const k = hwndKey(h);
    if (k in g_owned_hwnds) return;  // first-seen only
    g_owned_hwnds[k] = {source: source};
    send({kind: 'hwnd_owned', hwnd: k, source: source});
}

function installCreateWindowExHooks() {
    const u32 = Process.findModuleByName('user32.dll');
    if (!u32) { err('installCreateWindowExHooks', 'user32.dll not loaded'); return; }
    let count = 0;
    ['CreateWindowExA', 'CreateWindowExW'].forEach(function (name) {
        const fn = u32.findExportByName(name);
        if (!fn) { err('installCreateWindowExHooks', name + ' not found'); return; }
        Interceptor.attach(fn, {
            onEnter: function (args) {
                // Stash the lpClassName (args[1]) and lpWindowName (args[2])
                // so we can log them on leave — extremely useful for
                // identifying which CreateWindowEx call produces the
                // engine's main visible window vs internal helpers.
                this.cls = null;
                this.wn  = null;
                try {
                    const clsArg = args[1];
                    if (clsArg && !clsArg.isNull()) {
                        // High word == 0 means class atom, not a string.
                        // (LOWORD set, HIWORD clear → 16-bit ATOM cast to LPCSTR.)
                        const lo = clsArg.toUInt32() & 0xffff;
                        const hi = (clsArg.toUInt32() >>> 16) & 0xffff;
                        if (hi === 0 && lo !== 0) {
                            this.cls = '#atom_' + lo.toString(16);
                        } else {
                            this.cls = (name === 'CreateWindowExA')
                                ? clsArg.readCString()
                                : clsArg.readUtf16String();
                        }
                    }
                    const wnArg = args[2];
                    if (wnArg && !wnArg.isNull()) {
                        this.wn = (name === 'CreateWindowExA')
                            ? wnArg.readCString()
                            : wnArg.readUtf16String();
                    }
                } catch (_) { /* unreadable strings are harmless */ }
            },
            onLeave: function (retval) {
                markOwnedHwnd(retval, name);
                if (retval && !retval.isNull()) {
                    // Emit class + title alongside the bare HWND so we can
                    // see exactly which window is which in agent.log.
                    send({kind:  'hwnd_owned_detail',
                          hwnd:  hwndKey(retval),
                          api:   name,
                          cls:   this.cls || '',
                          title: this.wn  || ''});
                    if (name === 'CreateWindowExA') {
                        g_create_hwnd_a = retval;
                    }
                }
            },
        });
        count++;
    });
    log('CreateWindowEx tracking installed (' + count + '/2)');
}

function installWindowHideHooks() {
    const u32 = Process.findModuleByName('user32.dll');
    if (!u32) { err('installWindowHideHooks', 'user32.dll not loaded'); return; }

    // ShowWindow(hwnd, nCmdShow). nCmdShow > 0 == any visibility variant;
    // we replace with SW_HIDE only when the hwnd is one of ours.
    const showWindow = u32.findExportByName('ShowWindow');
    if (showWindow) {
        Interceptor.attach(showWindow, {
            onEnter: function (args) {
                if (!g_hide_window) return;
                const hwnd = args[0];
                const cmd  = args[1].toInt32();
                if (cmd === SW_HIDE) return;
                if (!isOwnedHwnd(hwnd)) return;
                args[1] = ptr(SW_HIDE);
                send({kind: 'hide_force', api: 'ShowWindow',
                      hwnd: hwndKey(hwnd), original: cmd});
            },
        });
    } else { err('installWindowHideHooks', 'ShowWindow not found'); }

    // ShowWindowAsync — posts the show via async message. Same arg shape
    // as ShowWindow; same treatment.
    const showWindowAsync = u32.findExportByName('ShowWindowAsync');
    if (showWindowAsync) {
        Interceptor.attach(showWindowAsync, {
            onEnter: function (args) {
                if (!g_hide_window) return;
                const hwnd = args[0];
                const cmd  = args[1].toInt32();
                if (cmd === SW_HIDE) return;
                if (!isOwnedHwnd(hwnd)) return;
                args[1] = ptr(SW_HIDE);
                send({kind: 'hide_force', api: 'ShowWindowAsync',
                      hwnd: hwndKey(hwnd), original: cmd});
            },
        });
    }
    // ShowWindowAsync is optional — Windows always ships it, but be
    // permissive: warn instead of erroring.

    // SetWindowPos(hwnd, hwndInsertAfter, x, y, cx, cy, uFlags).
    //   --hide-window: if SWP_SHOWWINDOW is set on owned hwnd → flip to
    //                  SWP_HIDEWINDOW.
    //   --keep-window-style: force SWP_NOSIZE|SWP_NOMOVE so the wrapper
    //                  can't grow/move our 800×600 caption window into
    //                  a fullscreen overlay. Drops SWP_FRAMECHANGED too
    //                  so a SetWindowLong-driven style flip doesn't get
    //                  applied via SetWindowPos's frame-recompute.
    const setWindowPos = u32.findExportByName('SetWindowPos');
    if (setWindowPos) {
        Interceptor.attach(setWindowPos, {
            onEnter: function (args) {
                const hwnd = args[0];
                if (!isOwnedHwnd(hwnd)) return;
                let flags = args[6].toInt32();
                let changed = false;
                let original = flags;
                if (g_hide_window && (flags & SWP_SHOWWINDOW) !== 0) {
                    flags = (flags & ~SWP_SHOWWINDOW) | SWP_HIDEWINDOW;
                    changed = true;
                }
                if (g_window_rect) {
                    // Rewrite the wrapper's borderless desktop-size takeover
                    // (heuristic: a big cx/cy, same gate as force_windowed.py)
                    // to an outer rect that yields our w×h client at (x,y).
                    // Smaller SetWindowPos calls (the engine's own little
                    // repositions) pass through untouched.
                    const cx = args[4].toInt32();
                    const cy = args[5].toInt32();
                    if (cx > 1000 || cy > 800) {
                        const r = g_window_rect;
                        const outer = adjustedOuterSize(r.w, r.h);
                        args[2] = ptr(r.x);
                        args[3] = ptr(r.y);
                        args[4] = ptr(outer.cw);
                        args[5] = ptr(outer.ch);
                        flags = flags & ~(SWP_NOSIZE | SWP_NOMOVE | SWP_FRAMECHANGED);
                        changed = true;
                    }
                } else if (g_keep_window_style) {
                    const want = SWP_NOSIZE | SWP_NOMOVE;
                    if ((flags & want) !== want || (flags & SWP_FRAMECHANGED)) {
                        flags = (flags | want) & ~SWP_FRAMECHANGED;
                        changed = true;
                    }
                }
                if (!changed) return;
                args[6] = ptr(flags >>> 0);
                send({kind: 'hide_force', api: 'SetWindowPos',
                      hwnd: hwndKey(hwnd), original: original});
            },
        });
    } else { err('installWindowHideHooks', 'SetWindowPos not found'); }

    // SetWindowLong{A,W}(hwnd, nIndex, dwNewLong).
    //   --hide-window: if GWL_STYLE adds WS_VISIBLE on owned hwnd →
    //                  strip the bit.
    //   --keep-window-style: if GWL_STYLE on owned hwnd, ensure
    //                  WS_CAPTION|WS_SYSMENU stay set + WS_POPUP stays
    //                  cleared so the wrapper can't make us borderless.
    //                  Same for GWL_EXSTYLE: strip WS_EX_TOPMOST.
    ['SetWindowLongA', 'SetWindowLongW'].forEach(function (name) {
        const fn = u32.findExportByName(name);
        if (!fn) return;
        Interceptor.attach(fn, {
            onEnter: function (args) {
                const hwnd   = args[0];
                if (!isOwnedHwnd(hwnd)) return;
                const nIndex = args[1].toInt32();
                let newLong = args[2].toInt32();
                let changed = false;
                const original = newLong;
                if (nIndex === GWL_STYLE) {
                    if (g_hide_window && (newLong & WS_VISIBLE) !== 0) {
                        newLong = newLong & ~WS_VISIBLE;
                        changed = true;
                    }
                    if (g_keep_window_style || g_window_rect) {
                        let v = newLong;
                        v = (v | WS_CAPTION | WS_SYSMENU) >>> 0;
                        v = (v & ~WS_POPUP) >>> 0;
                        if (v !== (newLong >>> 0)) {
                            newLong = v;
                            changed = true;
                        }
                    }
                } else if (nIndex === GWL_EXSTYLE && (g_keep_window_style || g_window_rect)) {
                    if ((newLong & WS_EX_TOPMOST) !== 0) {
                        newLong = (newLong & ~WS_EX_TOPMOST) >>> 0;
                        changed = true;
                    }
                }
                if (!changed) return;
                args[2] = ptr(newLong >>> 0);
                send({kind: 'hide_force', api: name,
                      hwnd: hwndKey(hwnd), original: original});
            },
        });
    });

    log('hide_window hooks installed: ShowWindow + ShowWindowAsync + ' +
        'SetWindowPos + SetWindowLong{A,W}');
}

// ─── MessageBox → stderr redirect (always on) ─────────────────────────
// Same workflow rationale as the C-side dev_hooks in src/dev_hooks.c:
// any modal popup from the vendor exe (engine error path, SGL DLL's
// internal "SetDisplayMode failed" textbox, MFC asserts, anything) will
// stop the process dead in agent-mode runs where nobody's watching the
// screen.  We replace MessageBoxA / MessageBoxW with a callback that
// emits a loud `messagebox_intercepted` event and returns IDOK (1)
// immediately, so the calling code's "did the user click OK?" branch
// always takes the positive path and we don't lose the next 20 minutes
// to "wait, why isn't the harness emitting anything?".
//
// Always-on (no flag). If you specifically want to see a popup during
// an interactive run, you'll want to not be using the harness anyway.
//
// Module-level refs to keep the NativeCallback objects alive past
// init() — Frida GC's local NativeCallbacks otherwise, which has
// produced spectacular crashes on .replace targets before.
let g_msgbox_a_cb = null;
let g_msgbox_w_cb = null;

function installMessageBoxRedirectHook() {
    const u32 = Process.findModuleByName('user32.dll');
    if (!u32) { err('installMessageBoxRedirect', 'user32.dll not loaded'); return; }

    const mbA = u32.findExportByName('MessageBoxA');
    if (mbA) {
        g_msgbox_a_cb = new NativeCallback(function (hwnd, text, caption, type) {
            let captionStr = '(empty)';
            let bodyStr    = '(empty)';
            try { if (!caption.isNull()) captionStr = caption.readAnsiString(); } catch (e) {}
            try { if (!text   .isNull()) bodyStr    = text   .readAnsiString(); } catch (e) {}
            send({kind: 'messagebox_intercepted',
                  api: 'MessageBoxA',
                  hwnd: hwnd.toString(),
                  caption: captionStr,
                  body: bodyStr,
                  type: type >>> 0});
            return 1;  // IDOK
        }, 'int', ['pointer', 'pointer', 'pointer', 'uint32'], 'stdcall');
        Interceptor.replace(mbA, g_msgbox_a_cb);
        log('msgbox_redirect: MessageBoxA → IDOK @ ' + mbA);
    } else {
        err('installMessageBoxRedirect', 'user32!MessageBoxA not exported');
    }

    const mbW = u32.findExportByName('MessageBoxW');
    if (mbW) {
        g_msgbox_w_cb = new NativeCallback(function (hwnd, text, caption, type) {
            let captionStr = '(empty)';
            let bodyStr    = '(empty)';
            try { if (!caption.isNull()) captionStr = caption.readUtf16String(); } catch (e) {}
            try { if (!text   .isNull()) bodyStr    = text   .readUtf16String(); } catch (e) {}
            send({kind: 'messagebox_intercepted',
                  api: 'MessageBoxW',
                  hwnd: hwnd.toString(),
                  caption: captionStr,
                  body: bodyStr,
                  type: type >>> 0});
            return 1;  // IDOK
        }, 'int', ['pointer', 'pointer', 'pointer', 'uint32'], 'stdcall');
        Interceptor.replace(mbW, g_msgbox_w_cb);
        log('msgbox_redirect: MessageBoxW → IDOK @ ' + mbW);
    } else {
        err('installMessageBoxRedirect', 'user32!MessageBoxW not exported');
    }
}

function installOutputDebugStringCapture() {
    const k32 = Process.findModuleByName('kernel32.dll');
    if (!k32) {
        err('installOutputDebugStringCapture', 'kernel32.dll not loaded');
        return;
    }
    const arm = function (name, isWide) {
        const exp = k32.findExportByName(name);
        if (!exp) return;
        Interceptor.attach(exp, {
            onEnter: function (args) {
                let s = null;
                try {
                    s = isWide ? args[0].readUtf16String()
                               : args[0].readAnsiString();
                } catch (_) {}
                if (s && s.length > 0) {
                    // Trim trailing newlines for nicer log lines.
                    s = s.replace(/[\r\n]+$/, '');
                    send({kind: 'odbg', api: name, msg: s,
                          t_ms: nowMs(), thread: Process.getCurrentThreadId()});
                }
            },
        });
    };
    arm('OutputDebugStringA', false);
    arm('OutputDebugStringW', true);
    log('odbg: OutputDebugString{A,W} capture installed');
}

// ─── frame counter — read engine's own var_frame_counter ──────────────
// Once turbo is on, our `g_manual_frame_counter` (pump-driven) and the
// engine's own counter at var_frame_counter both advance together. We
// emit the engine's counter on every frame_limiter exit so events from
// audio / input / capture hooks share a common notion of "frame N".

function installFrameCounterHook() {
    Interceptor.attach(rva(ADDR.fn_frame_limiter), {
        onEnter: function () {
            // Capture the engine's main thread the first time we see it;
            // the virtual-clock hook uses this to gate which threads get
            // virtual vs real timeGetTime returns.
            if (g_main_thread_id === -1) {
                g_main_thread_id = Process.getCurrentThreadId();
            }
            // Turbo v2: each main-loop iteration advances the virtual
            // clock by g_turbo_step_ms. The engine's frame_limiter is
            // about to call timeGetTime() (line 11 of FUN_004bd180) and
            // compute its frame delta from it — by the time that read
            // happens, virtual time has already moved forward.
            if (g_clock_virtualised) {
                if (!g_probe_mode || g_turbo_enabled) {
                    g_virtual_now_ms = (g_virtual_now_ms + g_turbo_step_ms) >>> 0;
                } else {
                    // Probe realtime: advance the virtual timeline by the real
                    // wall-clock elapsed (clamped to one sane frame) so the
                    // game runs at ~1× yet the clock stays monotonic across
                    // runtime turbo toggles (a backwards jump would confuse
                    // the limiter; a forward clamp reads as one long frame).
                    const now = Date.now();
                    let d = now - g_probe_real_last_ms;
                    if (d < 0) d = 0;
                    if (d > 100) d = 100;
                    g_probe_real_last_ms = now;
                    g_virtual_now_ms = (g_virtual_now_ms + d) >>> 0;
                }
            }
            // Determinism mode: scrub the boot-contaminated time accumulator on
            // the first limiter frame, BEFORE the body computes its delta.
            // The boot path left var_last_elapsed_ms (0x006dccf0) holding a
            // stale REAL timeGetTime value (the lazy main-thread latch means
            // boot clock reads weren't virtualised). The limiter is about to do
            //   delta = (virtual_now − base) − var_last_elapsed_ms
            //   var_total_ms += delta
            // so with a real `prev` that delta is a huge, run-VARYING number
            // (≈ virtual_base − real_boot_ticks). var_total_ms (0x006dccf8) is
            // the terrain's animation-phase source → the per-launch tree drift.
            // Pin prev to the current virtual elapsed (delta→0) and zero the
            // accumulator; from here it grows by g_turbo_step_ms/frame,
            // deterministically. Mirrors what natural retail produces (small
            // real frame deltas) — the huge value is purely our virtual clock's
            // artifact. One-shot.
            if (g_rng_seed !== null && g_clock_virtualised &&
                !g_det_total_ms_fixed) {
                g_det_total_ms_fixed = true;
                try {
                    const base = rva(ADDR.var_base_time_ms).readU32();
                    const cur  = (g_virtual_now_ms - base) >>> 0;
                    rva(ADDR.var_last_elapsed_ms).writeU32(cur);
                    rva(ADDR.var_total_ms).writeU32(0);
                    send({kind: 'det_total_ms_scrubbed',
                          last_elapsed: cur, frame: g_manual_frame_counter,
                          t_ms: nowMs()});
                } catch (e) { err('det_total_ms_fix', e.message); }
            }
        },
        onLeave: function (retval) {
            // After the engine bumps its counter + Sleeps, we publish
            // the new value as our manual frame counter. This is the
            // scene-agnostic per-frame heartbeat for downstream events.
            try {
                // Flush this frame's call-trace events under the frame number
                // they were tagged with, BEFORE the counter advances.
                if (g_call_trace_enabled) callTraceFlush(g_manual_frame_counter);
                g_manual_frame_counter = rva(ADDR.var_frame_counter).readU32();
                send({kind: 'frame_tick',
                      frame: g_manual_frame_counter,
                      delta_ms: rva(ADDR.var_frame_delta_ms).readU32(),
                      t_ms: nowMs()});
                // Ground-truth state probe (--watch): emit changed globals.
                watchTick(g_manual_frame_counter);
                // Deterministic anchors: emit on screen-state transitions.
                anchorTick(g_manual_frame_counter);
                // SIM-object texture-name hooks: install once the SGL DLL is up
                // (lazy — it isn't loaded at init), before the world-load burst.
                if (g_simobj_trace_enabled && !g_simobj_texhook_done)
                    installSimObjTexHooks();
                // Water-bake texture-name hook: same lazy-install reason
                // (SGL DLL isn't mapped at agent-init).
                if (g_water_bake_trace_enabled && !g_water_bake_texhook_done)
                    installWaterBakeTexHook();
                // Minimap blit / text traces: refresh the in-game gate once
                // per frame (cheap; avoids per-event memory reads in hooks).
                if (g_minimap_trace_enabled || g_text_trace_enabled) {
                    try {
                        const ig = rva(ADDR.var_game_mode).readU32() === 10;
                        g_minimap_in_game = ig;
                        g_text_in_game    = ig;
                    } catch (_) { /* globals not mapped yet */ }
                }
                // Memory-dump oracle: ship any range due at this frame.
                memDumpTick(g_manual_frame_counter);
                // One-shot SGL surface-format probe (565 investigation):
                // read DAT_05080b3c (active screen) → +0x6c (back_buffer the
                // grab reads) → its base-surface fields, plus the screen's own
                // +0x60 bpp. Tells us the real composite-surface depth.
                if (!g_sgl_fmt_probed && g_manual_frame_counter >= 335) {
                    g_sgl_fmt_probed = true;
                    try {
                        const dll = Process.findModuleByName('ddraw_Dll.dll');
                        if (dll) {
                            // Describe a surface object: w/h/bpp/fmt/stride at
                            // the base-surface fields (+0x20..+0x28).
                            const surf = function (lbl, p) {
                                if (p.isNull()) return lbl + '=null';
                                return lbl + '[w=' + p.add(0x20).readU16() +
                                    ' h=' + p.add(0x22).readU16() +
                                    ' bpp=' + p.add(0x24).readU8() +
                                    ' fmt=' + p.add(0x25).readU8() +
                                    ' str=' + p.add(0x28).readU32() + ']';
                            };
                            const screen = dll.base.add(0x80b3c).readPointer();
                            const bb   = screen.add(0x6c).readPointer();
                            const secondary = dll.base.add(0x80b38).readPointer();
                            const adest = dll.base.add(0x6e984).readPointer();
                            const asrc  = dll.base.add(0x6e980).readPointer();
                            send({kind: 'log', msg:
                                'SGLFMT: screen=' + screen + ' bpp=' +
                                screen.add(0x60).readU32() + ' ' +
                                screen.add(0x58).readU32() + 'x' +
                                screen.add(0x5c).readU32() + ' | ' +
                                surf('back_buffer', bb) + ' | ' +
                                surf('secondary', secondary) + ' | ' +
                                surf('active_dest', adest) + ' | ' +
                                surf('active_src', asrc)});
                        } else {
                            send({kind: 'log', msg: 'SGLFMT: ddraw_Dll.dll not found'});
                        }
                    } catch (e) { err('sgl_fmt_probe', e.message); }
                }
                // Engine self-quit detector: var_shutdown_flag flips to 1 when
                // the main loop sees WM_QUIT (e.g. menu Exit → PostQuitMessage).
                // Report it once so the driver can distinguish "engine quit on
                // its own" from "we hit the duration/max-frame ceiling" — the
                // objective success signal for click-replay scenarios.
                if (!g_shutdown_reported &&
                    rva(ADDR.var_shutdown_flag).readU8() !== 0) {
                    g_shutdown_reported = true;
                    send({kind: 'engine_shutdown',
                          frame: g_manual_frame_counter,
                          t_ms: nowMs()});
                }
            } catch (e) {
                err('frame_limiter.onLeave', e.message);
            }
        },
    });
    log('frame counter hook installed @ ' + rva(ADDR.fn_frame_limiter));
}

// ─── rng seed pin — force CRT srand(seed) to a fixed value ─────────────
// The engine seeds CRT rand with srand(timeGetTime()) at init and at new-game
// start (FUN_00547f10). Under turbo the clock is virtual, but game-start lands
// on a jittering frame, so the seed — and the whole downstream _rand sequence
// driving the harbor scene — varies run-to-run. Pinning the seed argument makes
// every srand() use the same value, so in-game captures become deterministic
// (cf openrecet's rng_set_seed pin). srand is __cdecl: the seed is the first
// stack arg at [esp+4] on entry; overwrite it before the body reads it.

function installRngSeedHook() {
    let n = 0;
    Interceptor.attach(rva(ADDR.fn_srand), {
        onEnter: function (args) {
            const prev = this.context.esp.add(4).readU32();
            this.context.esp.add(4).writeU32(g_rng_seed >>> 0);
            n++;
            send({kind: 'rng_seed_pinned', call: n,
                  was: prev >>> 0, now: g_rng_seed >>> 0,
                  frame: g_manual_frame_counter, t_ms: nowMs()});
        },
    });
    log('rng seed hook installed @ ' + rva(ADDR.fn_srand) +
        ' (pin=' + (g_rng_seed >>> 0) + ')');
}


// ─── turbo ──────────────────────────────────────────────────────────────
// Two cooperating pieces:
//
//   v1) kernel32!Sleep → no-op. The engine's frame_limiter at FUN_004bd180
//       is the only Sleep call site that matters for the game loop; zeroing
//       it out lets the loop spin as fast as the host CPU allows.
//
//   v2) winmm!timeGetTime → virtual clock, gated to the engine main thread.
//       Bumped by g_turbo_step_ms on every frame_limiter entry. The 10
//       timeGetTime call sites in Patrician3.exe (verified via grep on the
//       full decompile) include the frame_limiter + DAT_006dccf0 base-time
//       reads and a handful of animation timers; all see a clock that
//       advances g_turbo_step_ms per main-loop iteration regardless of
//       actual wall-clock elapsed time.
//
// Without v2, v1 alone makes the loop spin pointlessly: timeGetTime still
// returns wall-clock, DAT_006dccf4 (frame delta) shrinks to ~0 ms, and
// every wall-clock-driven animation either freezes or barely advances.
// User-observed symptom (2026-05-24): Fraps still shows ~60 FPS (DWM
// VSync on present) and in-game animations look normal-speed despite the
// main loop spinning at ~900 iters/sec. With v2, the engine's perceived
// time advances faster than wall-clock so simulation + animations
// fast-forward; present rate stays at whatever the OS allows.
//
// Audio threads keep wall-clock (thread-gated) so Miles' internal scheduling
// isn't disrupted. Combined with silent_audio, side-thread time consistency
// is mostly cosmetic anyway.
function installTurboSleepHook() {
    const k32 = Process.findModuleByName('kernel32.dll');
    if (!k32) { err('installTurbo', 'kernel32.dll not loaded'); return; }
    const sleepAddr = k32.findExportByName('Sleep');
    if (!sleepAddr) { err('installTurbo', 'kernel32!Sleep not found'); return; }

    // Don't call the real Sleep at all — just return immediately. The
    // engine's timeGetTime delta computations will reflect the actual
    // host wall-clock advance between our return and the next iteration,
    // which is close enough to 0 ms that the limiter's Sleep gate is
    // skipped on the next pass too.
    //
    // Runtime toggle (probe mode): the replacement checks g_turbo_enabled
    // per call, sleeping for real via kernel32!SleepEx when turbo is OFF.
    // SleepEx (not Sleep) because a NativeFunction on the replaced Sleep
    // address would recurse into our own callback. Non-probe callers only
    // install this hook when turbo is on and never flip the flag, so the
    // behavior there is identical to the old unconditional swallow.
    const sleepExAddr = k32.findExportByName('SleepEx');
    const realSleepEx = sleepExAddr
        ? new NativeFunction(sleepExAddr, 'uint32', ['uint32', 'int'], 'stdcall')
        : null;
    Interceptor.replace(sleepAddr, new NativeCallback(
        function (ms) {
            if (g_turbo_enabled || realSleepEx === null) return;  // swallow
            realSleepEx(ms >>> 0, 0);
        },
        'void',
        ['uint32'],
        'stdcall'));
    log('turbo v1: kernel32!Sleep hook installed (swallow while turbo on' +
        (realSleepEx ? ', SleepEx passthrough while off)' : ')'));
}

function installVirtualClockHook() {
    const winmm = Process.findModuleByName('winmm.dll');
    if (!winmm) {
        err('installVirtualClock', 'winmm.dll not loaded');
        return;
    }
    const tgt = winmm.findExportByName('timeGetTime');
    if (!tgt) {
        err('installVirtualClock', 'winmm!timeGetTime not found');
        return;
    }

    // Seed virtual clock with current wall-clock before any virtualisation
    // happens, so the engine's first var_base_time_ms read sees a sane
    // baseline. (Using Interceptor.attach further down, not .replace —
    // .replace would make this NativeFunction call recurse through our
    // own handler.)
    const realTGT = new NativeFunction(tgt, 'uint32', [], 'stdcall');
    // Determinism mode pins the clock ORIGIN too (see DETERMINISTIC_CLOCK_BASE_MS):
    // a fixed base makes absolute virtual time — and thus every time-driven
    // animation phase — reproducible. Otherwise seed from the real clock for a
    // sane baseline.
    g_virtual_now_ms = (g_rng_seed !== null)
        ? DETERMINISTIC_CLOCK_BASE_MS
        : (realTGT() >>> 0);

    // Use attach + retval.replace so the real timeGetTime still runs
    // (cheap — it's a single QueryPerformanceCounter shim on modern
    // Windows) and we only overwrite its return for main-thread callers
    // once virtualisation is active. Side threads (audio mixer, Miles'
    // callback thread, etc.) see the real return untouched.
    Interceptor.attach(tgt, {
        onLeave: function (retval) {
            if (!g_clock_virtualised) return;
            if (g_main_thread_id === -1) return;
            if (Process.getCurrentThreadId() !== g_main_thread_id) return;
            retval.replace(ptr(g_virtual_now_ms >>> 0));
        },
    });

    g_clock_virtualised = true;
    log('turbo v2: winmm!timeGetTime virtualised ' +
        '(step=' + g_turbo_step_ms + ' ms/frame, main-thread-gated, ' +
        'origin=' + (g_rng_seed !== null ? 'FIXED ' + g_virtual_now_ms
                                         : 'wallclock') + ')');
}

// ─── silent audio (Miles per-stream/sample volume clamp) ───────────────
// The engine never calls AIL_set_digital_master_volume (verified via grep
// on the full decompile — 0 hits). It manages volume per-stream and
// per-sample. We hook both volume setters and clamp the LONG arg to 0.
// Engine fade animations / queue states / playback flow are untouched —
// only the audible output is muted.
function installSilentAudioHooks() {
    const mss32 = Process.findModuleByName('mss32.dll');
    if (!mss32) {
        // Audio init runs early but not at module-load; defer install
        // until audio_init has actually loaded mss32.dll. (In practice
        // Patrician 3 links mss32.dll at boot so this is always present
        // by attach time, but be defensive.)
        log('silent_audio: mss32.dll not yet loaded; deferring');
        return;
    }
    // Miles exports are stdcall with @N suffix per the binary's import
    // table.  Frida's findExportByName handles the decoration.
    const fns = [
        '_AIL_set_stream_volume@8',
        '_AIL_set_sample_volume@8',
        // Defensive: hook the master setter too even though we don't
        // see it called. If a future engine version starts using it,
        // we want silence-by-default to still hold.
        '_AIL_set_digital_master_volume@8',
    ];
    let hooked = 0;
    for (const name of fns) {
        const addr = mss32.findExportByName(name);
        if (!addr) {
            log('silent_audio: mss32!' + name + ' not exported (skipping)');
            continue;
        }
        Interceptor.attach(addr, {
            onEnter: function (args) {
                // Stdcall: args[0] is the first stack arg (handle),
                // args[1] is the volume LONG. Force to 0 — Miles
                // documents 0..127 for sample, 0..127 for stream,
                // 0..127 for master (all the same 0 = silence).
                args[1] = ptr(0);
            },
        });
        hooked++;
    }
    log('silent_audio: ' + hooked + '/' + fns.length + ' Miles volume hooks installed');
}

// ─── cursor-clip release (fix host-cursor confinement) ─────────────────
// See the g_release_cursor_clip note above. Always installed; early-outs
// on the flag so it can be left resident like the hide hooks. Rewrites
// every confining ClipCursor(&rect) to ClipCursor(NULL). We spawn the
// process suspended and load the agent before device.resume(pid), so every
// ClipCursor call the wrapper/MFC makes passes through this onEnter — there
// is no pre-existing clip we could miss.
function installCursorClipReleaseHook() {
    const u32 = Process.findModuleByName('user32.dll');
    if (!u32) { err('installCursorClipReleaseHook', 'user32.dll not loaded'); return; }
    const fn = u32.findExportByName('ClipCursor');
    if (!fn) { err('installCursorClipReleaseHook', 'ClipCursor not found'); return; }
    Interceptor.attach(fn, {
        onEnter: function (args) {
            if (!g_release_cursor_clip) return;
            const rect = args[0];
            if (rect.isNull()) return;  // already a release — leave it
            // Log the first few confining rects (root-cause evidence: which
            // module clips to what), then go quiet to avoid flooding.
            if (g_cursor_clip_release_count < 8) {
                try {
                    send({kind: 'cursor_clip_release',
                          left:   rect.add(0).readS32(),
                          top:    rect.add(4).readS32(),
                          right:  rect.add(8).readS32(),
                          bottom: rect.add(12).readS32(),
                          caller: callerModuleTag(this.context)});
                } catch (e) {}
            }
            args[0] = ptr(0);  // NULL → release confinement
            g_cursor_clip_release_count++;
        },
    });
    log('cursor-clip release hook installed (ClipCursor → NULL when enabled)');
}

// ─── force windowed (block desktop takeover) ───────────────────────────
// Two-layer fix. The retail game install ships its own ddraw.dll (~1.5 MB)
// that's actually a DirectDraw → D3D9 wrapper (verified: it imports
// d3d9.dll!Direct3DCreate9 and user32!EnumDisplaySettingsA, but neither
// ChangeDisplaySettings* nor any DDraw-real export). So the resolution /
// exclusive-mode change actually happens through D3D9, not through GDI.
//
// Why it matters: openrecet's DX8 harness running in parallel on the same
// GPU loses its device when an exclusive D3D9 device comes up. Either of
// the two layers below should be enough on its own; we install both so
// that any future wrapper change still gets caught.
//
//   Layer 1 — GDI: stub user32!ChangeDisplaySettings*A/W to return
//             DISP_CHANGE_SUCCESSFUL. Defense for engines or wrappers
//             that go through GDI (Patrician 3's current wrapper does
//             not, but newer or alternate wrappers might).
//
//   Layer 2 — D3D9: hook d3d9!Direct3DCreate9, walk the returned
//             IDirect3D9 vtable to find CreateDevice at offset 0x40,
//             intercept it onEnter and force d3dpp.Windowed (offset
//             0x20 in D3DPRESENT_PARAMETERS) to TRUE plus
//             FullScreen_RefreshRateInHz (offset 0x30) to 0 — the
//             two fields D3D9 requires for windowed mode. The
//             back-buffer width/height in d3dpp are left alone; the
//             wrapper picks them based on its dxcfg.ini.
//
// Trade-off: if some subsystem genuinely needs exclusive fullscreen
// (vsync timing, gamma ramp), it'll be silently downgraded. For our
// retail-mirror tests we never want exclusive mode anyway.
function installForceWindowedHooks() {
    // ── Layer 1: GDI ChangeDisplaySettings* ──
    const u32 = Process.findModuleByName('user32.dll');
    if (u32) {
        const DISP_OK = 0;  // DISP_CHANGE_SUCCESSFUL
        let stubbed = 0;
        // ChangeDisplaySettingsA/W(LPDEVMODE, DWORD) → LONG
        ['ChangeDisplaySettingsA', 'ChangeDisplaySettingsW'].forEach(function (name) {
            const exp = u32.findExportByName(name);
            if (!exp) return;
            Interceptor.replace(exp, new NativeCallback(function (devmode, flags) {
                send({kind: 'log',
                      msg: 'force_windowed[L1]: blocked ' + name + ' flags=0x' + flags.toString(16)});
                return DISP_OK;
            }, 'int32', ['pointer', 'uint32'], 'stdcall'));
            stubbed++;
        });
        // ChangeDisplaySettingsExA/W(LPCSTR, LPDEVMODE, HWND, DWORD, LPVOID) → LONG
        ['ChangeDisplaySettingsExA', 'ChangeDisplaySettingsExW'].forEach(function (name) {
            const exp = u32.findExportByName(name);
            if (!exp) return;
            Interceptor.replace(exp, new NativeCallback(function (devname, devmode, hwnd, flags, param) {
                send({kind: 'log',
                      msg: 'force_windowed[L1]: blocked ' + name + ' flags=0x' + flags.toString(16)});
                return DISP_OK;
            }, 'int32', ['pointer', 'pointer', 'pointer', 'uint32', 'pointer'], 'stdcall'));
            stubbed++;
        });
        log('force_windowed[L1]: ' + stubbed + '/4 ChangeDisplaySettings* stubbed');
    } else {
        err('installForceWindowed[L1]', 'user32.dll not loaded');
    }

    // ── Layer 2: D3D9 IDirect3D9::CreateDevice ──
    // Direct3DCreate9 might be in d3d9.dll already, or it might not load
    // until the wrapper ddraw.dll's first call. Try now; if not loaded,
    // fall back to a one-shot LoadLibrary*A/W hook that retries.
    // Rewrite a D3DPRESENT_PARAMETERS* to windowed. Used by BOTH CreateDevice
    // and Device::Reset (the wrapper may Reset the swapchain after creation).
    // We deliberately do NOT touch BackBufferWidth/Height: the wrapper always
    // computes its present quad from the desktop's fullscreen 4:3 geometry
    // (internal — not from any interceptable Win32/D3D9 screen query), so
    // shrinking the back-buffer just crops the quad (left gutter + zoom). We
    // let the back-buffer stay desktop-sized; D3D9 windowed Present scales it
    // to the client. See findings/gog-ddraw-wrapper.md "windowed present".
    // D3DPRESENT_PARAMETERS (x86): +0x20 Windowed, +0x30 FullScreen_RefreshRate.
    function patchPresentParams(d3dpp, where) {
        if (d3dpp.isNull()) return;
        const bw = d3dpp.add(0x00).readU32();
        const bh = d3dpp.add(0x04).readU32();
        const bbfmt = d3dpp.add(0x08).readU32();   // BackBufferFormat (D3DFORMAT)
        const win_was = d3dpp.add(0x20).readU32();
        d3dpp.add(0x20).writeS32(1);
        d3dpp.add(0x30).writeU32(0);
        send({kind: 'log',
              msg: 'force_windowed[L2]: ' + where + ' Windowed ' +
                   win_was + ' → 1, backbuffer ' + bw + 'x' + bh +
                   ' BackBufferFormat=' + bbfmt + ' (kept)'});
    }

    // Hook IDirect3DDevice9::Reset (vtable slot 0x10 = offset 0x40) on a
    // freshly-created device so later swapchain rebuilds keep our overrides.
    const g_reset_hooked = {};
    function hookDeviceReset(devicePtr) {
        if (devicePtr.isNull()) return;
        const vt = devicePtr.readPointer();
        const resetFn = vt.add(0x40).readPointer();
        const k = resetFn.toString();
        if (g_reset_hooked[k]) return;  // vtable shared across devices — once
        g_reset_hooked[k] = true;
        Interceptor.attach(resetFn, {
            // IDirect3DDevice9::Reset(this, D3DPRESENT_PARAMETERS*)
            onEnter: function (args) { patchPresentParams(args[1], 'Device::Reset'); },
        });
        log('force_windowed[L2]: IDirect3DDevice9::Reset intercepted @ ' + resetFn);
    }

    function attachCreateDeviceWindowedFlip(createDevice) {
        Interceptor.attach(createDevice, {
            onEnter: function (args) {
                // COM stdcall: args[0] = this, then
                // (Adapter, DeviceType, hFocusWindow,
                //  BehaviorFlags, pPresentationParameters,
                //  ppReturnedDeviceInterface). So d3dpp = args[5],
                // ppReturnedDeviceInterface = args[6].
                patchPresentParams(args[5], 'CreateDevice');
                this.ppDevice = args[6];
            },
            onLeave: function () {
                try {
                    if (this.ppDevice && !this.ppDevice.isNull()) {
                        hookDeviceReset(this.ppDevice.readPointer());
                    }
                } catch (e) { err('hookDeviceReset', e.message); }
            },
        });
        log('force_windowed[L2]: IDirect3D9::CreateDevice intercepted @ ' +
            createDevice);
    }

    function patchCreateDeviceVtable() {
        // Mirrors the d3d9-trace approach (see installD3D9PresentTrace):
        // force-load d3d9.dll, self-call Direct3DCreate9 to obtain the
        // process-global IDirect3D9 vtable, patch CreateDevice
        // directly.  The wrapper's later IDirect3D9 instance shares
        // the vtable, so its CreateDevice call hits our hook — even
        // when its Direct3DCreate9 went through a bypass loader
        // (delay-load / LdrLoadDll) that our kernel32 LoadLibrary*
        // watch never saw.  This is the path on the drop-in.
        let d3d9 = Process.findModuleByName('d3d9.dll');
        if (!d3d9) {
            try { d3d9 = Module.load('d3d9.dll'); }
            catch (_) { return false; }
        }
        const dc9 = d3d9.findExportByName('Direct3DCreate9');
        if (!dc9) {
            err('installForceWindowed[L2]', 'd3d9!Direct3DCreate9 not exported');
            return true;
        }
        try {
            const dc9Fn = new NativeFunction(
                dc9, 'pointer', ['uint32'], 'stdcall');
            const iface = dc9Fn(32); // D3D_SDK_VERSION = 32
            if (!iface.isNull()) {
                const vtable = iface.readPointer();
                const createDevice = vtable.add(0x40).readPointer();
                attachCreateDeviceWindowedFlip(createDevice);
                try {
                    // IUnknown::Release at slot 2 (offset 8).
                    const releaseAddr = vtable.add(8).readPointer();
                    const release = new NativeFunction(
                        releaseAddr, 'uint32', ['pointer'], 'stdcall');
                    release(iface);
                } catch (_) {}
            } else {
                err('installForceWindowed[L2]',
                    'Direct3DCreate9 self-call returned NULL');
            }
        } catch (e) {
            err('installForceWindowed[L2]', e.message);
        }
        log('force_windowed[L2]: Direct3DCreate9 hook armed (waiting for first call)');
        return true;
    }

    if (!patchCreateDeviceVtable()) {
        // d3d9.dll not loaded yet. Watch LoadLibraryA/W and arm the
        // hook once the wrapper pulls d3d9.dll in.
        const k32 = Process.findModuleByName('kernel32.dll');
        if (!k32) {
            err('installForceWindowed[L2]', 'kernel32.dll not loaded — cannot wait for d3d9');
            return;
        }
        const arm = function (name, isWide) {
            const exp = k32.findExportByName(name);
            if (!exp) return;
            Interceptor.attach(exp, {
                onEnter: function (args) {
                    this.lib = isWide ? args[0].readUtf16String() : args[0].readCString();
                },
                onLeave: function () {
                    if (!this.lib) return;
                    if (!/d3d9\.dll/i.test(this.lib)) return;
                    if (patchCreateDeviceVtable()) {
                        // patched — could detach this hook but it's
                        // cheap enough to leave; subsequent calls just
                        // see patched_vtable=true and bail out.
                    }
                },
            });
        };
        arm('LoadLibraryA',   false);
        arm('LoadLibraryW',   true);
        arm('LoadLibraryExA', false);
        arm('LoadLibraryExW', true);
        log('force_windowed[L2]: d3d9.dll not loaded yet; armed LoadLibrary* watch');
    }
}

// ─── input trace recorder (DispatchMessage* WM_* → JSONL) ─────────────
// Hook user32!DispatchMessage{A,W} onEnter, read the LPMSG arg, filter to
// the keyboard + mouse WM_* codes we care about for scenario replay, and
// emit one {kind:"input_event", ...} per message. The driver writes the
// stream losslessly to runs/<dir>/input.jsonl; a separate analyser
// (tools/analyze/input_summary.py) condenses that into the sparse
// "press + mouse-at-press" trace that scenario files consume.
//
// Why DispatchMessage and not TranslateMessage / a low-level hook:
//   * TranslateMessage only fires for keyboard messages, and only for
//     those that produce a WM_CHAR — we'd miss every mouse event.
//   * PeekMessage's onLeave can give us the same MSG, but it also fires
//     for the "no message available" return — extra work to filter, and
//     it's already used for the pump-counter heartbeat.
//   * SetWindowsHookEx WH_MOUSE_LL / WH_KEYBOARD_LL run OUTSIDE the
//     process boundary, catching system input the game may never see
//     (different focused window, kernel-injected events, etc.).
//   * DispatchMessage is the engine's own "I am about to consume this
//     message" point — the exact stream we want to replay.
//
// MSG layout (x86, WinUser.h):
//      +0  HWND   hwnd
//      +4  UINT   message
//      +8  WPARAM wParam
//     +12  LPARAM lParam
//     +16  DWORD  time
//     +20  POINT  pt   (x:+20  y:+24, screen-relative at GetMessage time)
//     +28  DWORD  lPrivate  (modern Windows only — we don't read it)

const WM_RECORD_CODES = {
    // Keyboard
    0x0100: 'WM_KEYDOWN',    0x0101: 'WM_KEYUP',
    0x0102: 'WM_CHAR',
    0x0104: 'WM_SYSKEYDOWN', 0x0105: 'WM_SYSKEYUP',
    0x0106: 'WM_SYSCHAR',
    // Mouse
    0x0200: 'WM_MOUSEMOVE',
    0x0201: 'WM_LBUTTONDOWN', 0x0202: 'WM_LBUTTONUP', 0x0203: 'WM_LBUTTONDBLCLK',
    0x0204: 'WM_RBUTTONDOWN', 0x0205: 'WM_RBUTTONUP', 0x0206: 'WM_RBUTTONDBLCLK',
    0x0207: 'WM_MBUTTONDOWN', 0x0208: 'WM_MBUTTONUP', 0x0209: 'WM_MBUTTONDBLCLK',
    0x020A: 'WM_MOUSEWHEEL',  0x020E: 'WM_MOUSEHWHEEL',
};

// True iff `hwndRaw` is one of the engine's own windows — identified by
// window class. The MFC frame + any child views are `Afx:...`; the foreign
// thread top-levels that share this pump (`MSCTFIME UI`, `CicMarshalWndClass`,
// `OleMainThreadWndName`, `#atom_*`) are not. Used to keep g_dispatch_hwnd
// from latching onto those foreigns (see the g_dispatch_hwnd comment block).
// Identity against g_create_hwnd_a is the fast path; otherwise we read the
// class once and cache the verdict per-HWND (the pump calls this hundreds of
// times/sec, so a GetClassName syscall per dispatched message would be
// wasteful). If we can't classify (GetClassNameA unavailable), fall back to
// the identity test alone — still excludes the foreigns.
function hwndBelongsToGame(hwndRaw) {
    const key = hwndRaw.toString();
    const cached = g_dispatch_game_cache[key];
    if (cached !== undefined) return cached;
    let isGame = (g_create_hwnd_a !== null && hwndRaw.equals(g_create_hwnd_a));
    if (!isGame && g_get_class_name !== null) {
        try {
            const n = g_get_class_name(hwndRaw, g_class_name_buf, 256);
            if (n > 0) {
                const cls = g_class_name_buf.readCString();
                // MFC window classes are `Afx:<base>:<...>`; views included.
                isGame = cls !== null && cls.indexOf('Afx') === 0;
            }
        } catch (_) { /* unreadable → treat as non-game */ }
    }
    g_dispatch_game_cache[key] = isGame;
    if (!isGame && !g_dispatch_filtered[key]) {
        g_dispatch_filtered[key] = true;
        log('input_force: ignoring non-game dispatch HWND ' + hwndKey(hwndRaw) +
            ' as an input target');
    }
    return isGame;
}

function installInputRecorderHooks() {
    const u32 = Process.findModuleByName('user32.dll');
    if (!u32) { err('installInputRecorder', 'user32.dll not loaded'); return; }
    // Bind GetClassNameA for the game-window class filter (hwndBelongsToGame).
    if (g_get_class_name === null) {
        const gcn = u32.findExportByName('GetClassNameA');
        if (gcn) {
            g_get_class_name = new NativeFunction(gcn, 'int',
                ['pointer', 'pointer', 'int'], 'stdcall');
            g_class_name_buf = Memory.alloc(256);
        }
    }

    const attachOne = function (name) {
        const exp = u32.findExportByName(name);
        if (!exp) {
            log('input_record: user32!' + name + ' not exported (skipping)');
            return false;
        }
        Interceptor.attach(exp, {
            onEnter: function (args) {
                const msgPtr = args[0];
                if (msgPtr.isNull()) return;
                // Always read MSG.hwnd — needed by input_force to know
                // the engine's current dispatchable HWND, even when
                // record_input is off. Cheap; one pointer deref.
                try {
                    const hwndRaw = msgPtr.readPointer();
                    // Only follow dispatches to the engine's own windows —
                    // never the foreign IME/OLE/Cic top-levels that share this
                    // thread's pump (else a scripted click can be retargeted
                    // onto the IME window; see g_dispatch_hwnd comment block).
                    if (!hwndRaw.isNull() && hwndBelongsToGame(hwndRaw))
                        g_dispatch_hwnd = hwndRaw;
                } catch (_) { /* nothing else to do */ }

                if (!g_input_record_enabled) return;
                // Read message code — cheapest filter, skips the ~90% of
                // dispatched messages that are timer/paint/etc.
                const message = msgPtr.add(4).readU32();
                if (!WM_RECORD_CODES[message]) return;
                try {
                    const hwnd    = msgPtr.readU32();
                    const wparam  = msgPtr.add(8).readU32();
                    const lparam  = msgPtr.add(12).readU32();
                    const mtime   = msgPtr.add(16).readU32();
                    const ptx     = msgPtr.add(20).readS32();
                    const pty     = msgPtr.add(24).readS32();
                    g_input_event_count++;
                    send({kind:     'input_event',
                          frame:    frameNo(),
                          api:      name,
                          hwnd:     hwnd,
                          msg:      message,
                          msg_name: WM_RECORD_CODES[message],
                          wparam:   wparam,
                          lparam:   lparam,
                          msg_time: mtime,
                          pt_x:     ptx,
                          pt_y:     pty,
                          t_ms:     nowMs(),
                          v_ms:     g_clock_virtualised ? (g_virtual_now_ms >>> 0) : 0,
                          seq:      g_input_event_count});
                } catch (e) {
                    err('input_record.' + name, e.message);
                }
            },
        });
        log('input_record: ' + name + ' hooked');
        return true;
    };
    let n = 0;
    if (attachOne('DispatchMessageA')) n++;
    if (attachOne('DispatchMessageW')) n++;
    log('input_record: ' + n + '/2 DispatchMessage* hooks installed');
}

// ─── screenshot trigger (engine's built-in BMP dump) ──────────────────
// Hook fn_end_of_frame onEnter. When the current engine frame matches the
// head of g_screenshot_frames_remaining, write 0xff to both trigger bytes
// (var_screenshot_trigger_1/_2). The engine's own end-of-frame block then
// sees both as non-zero, calls sgl_GrabScreen(2, 0), and clears them.
// Result: one BMP per fire under <gamedir>/grabs/ — same on-disk path the
// engine uses for its native F12-style screenshot, so we piggy-back the
// engine's own writer instead of building a DDraw frame extractor.
//
// Firing rule is ≥-match, not ==-match: the engine's var_frame_counter
// bumps twice per loop iter (once in frame_limiter, once in end_of_frame),
// and the hook reads it onEnter — so the value visible here is exactly
// what frameNo() returned in the most recent frame_limiter onLeave + 0.
// If a caller asks for frame N but the counter goes N-1 → N+1 between
// dispatcher cycles (unlikely but possible with turbo / external events),
// the ≥ rule still fires on the next end_of_frame instead of silently
// missing. Each frame entry fires exactly once.
//
// See docs/findings/sgl-renderer.md §"Built-in BMP capture" for the
// engine-side trigger structure and the open question on the BMP
// filename pattern (we'll learn it on first live fire).
function installScreenshotTriggerHook() {
    Interceptor.attach(rva(ADDR.fn_end_of_frame), {
        onEnter: function () {
            if (g_screenshot_frames_remaining.length === 0) return;
            const f = frameNo();
            if (f < g_screenshot_frames_remaining[0]) return;
            const requested = g_screenshot_frames_remaining.shift();
            // Anchor-relative captures carry a label (set in armCaptureAtAnchor)
            // so the driver names the BMP anchor_<label>.bmp; absolute
            // --capture-frames have none → frame_<NNNNN>.bmp.
            const label = g_capture_labels[requested];
            if (label !== undefined) delete g_capture_labels[requested];
            try {
                rva(ADDR.var_screenshot_trigger_1).writeU8(0xff);
                rva(ADDR.var_screenshot_trigger_2).writeU8(0xff);
                g_screenshot_fire_count++;
                send({kind:            'screenshot_triggered',
                      requested_frame: requested,
                      actual_frame:    f,
                      label:           (label !== undefined ? label : null),
                      remaining:       g_screenshot_frames_remaining.length,
                      seq:             g_screenshot_fire_count,
                      t_ms:            nowMs()});
            } catch (e) {
                err('screenshot_trigger', e.message);
            }
        },
    });
    log('screenshot trigger hook installed @ ' +
        rva(ADDR.fn_end_of_frame) + ' for ' +
        g_screenshot_frames_remaining.length + ' frame(s)');
}

// ─── call tracer (parity diff) ─────────────────────────────────────────
// Emit one event per invocation of each hooked engine VA, batched per frame.
function callTraceShouldEmit() {
    if (!g_call_trace_enabled) return false;
    if (g_call_trace_frames === null) return true;
    return g_call_trace_frames.has(g_manual_frame_counter);
}

function callTraceFlush(frameNumber) {
    if (g_call_trace_buffer.length === 0) return;
    const events = g_call_trace_buffer;
    g_call_trace_buffer = [];
    send({kind: 'call_trace_batch', frame: frameNumber,
          count: events.length, events: events});
}

function installCallTraceHooks() {
    if (g_call_trace_hooked) return;
    if (!g_is_retail_target) {
        log('call_trace: non-retail target, VAs are meaningless — skipped');
        return;
    }
    const base = g_base;
    for (let i = 0; i < g_call_trace_vas.length; i++) {
        const va = g_call_trace_vas[i];
        let addr;
        try { addr = rva(va); } catch (e) { g_call_trace_n_fail++; continue; }
        try {
            Interceptor.attach(addr, {
                onEnter: function () {
                    if (!callTraceShouldEmit()) return;
                    // ret_va module-relative; va stays the Ghidra VA so the
                    // diff keys on it directly.
                    let ret = 0;
                    try { ret = this.returnAddress.sub(base).toUInt32(); }
                    catch (_) { ret = 0; }
                    g_call_trace_buffer.push(
                        {va: va, ret_va: ret, frame: g_manual_frame_counter});
                    if (g_call_trace_buffer.length >= CALL_TRACE_FLUSH_AT)
                        callTraceFlush(g_manual_frame_counter);
                },
            });
            g_call_trace_n_ok++;
        } catch (e) {
            g_call_trace_n_fail++;
        }
    }
    g_call_trace_hooked = true;
    log('call_trace: hooked ' + g_call_trace_n_ok + '/' +
        g_call_trace_vas.length + ' VAs (' + g_call_trace_n_fail + ' failed), ' +
        (g_call_trace_frames ? g_call_trace_frames.size + ' frame(s)' : 'every frame'));
}

// ─── tick-diff dumper (--tick-diff-va) ───────────────────────────────────
// M3 determinism-diff ground truth. Hooks the ported case-0 daily callees
// (FUN_005315c0 the economy, FUN_00535450 the office-presence tracker) and,
// on their g_tick_diff_nth-th day-boundary firing, dumps the GAME_WORLD
// econ+tracker state at onEnter (the callee's input) and onLeave (its
// output). The port replays each callee over the 'enter' dump; its result
// must reproduce the 'leave' dump byte-for-byte. Fully gated: inert unless
// cfg.tick_diff_vas is non-empty, and it only READS memory + send()s — never
// touches game or input state, so it can't perturb the replay path.
const TD_GW = 0x6de4a0;                 // GAME_WORLD fixed VA (quirk #57)
let g_tick_diff_vas    = [];            // [int] Ghidra VAs to hook
let g_tick_diff_nth    = 1;             // capture the Nth (week-)boundary firing
let g_tick_diff_week   = false;         // only count firings AT a week boundary
                                        // (live tick % 1792 == 0), so the
                                        // capture targets is_new_week=1 without
                                        // depending on turbo tick pacing
let g_tick_diff_hits   = {};            // va -> firings seen so far
let g_tick_diff_done   = {};            // va -> enter+leave captured
let g_tick_diff_hooked = false;
// Only count firings AFTER the world is live (INGAME, var_game_mode==10):
// these callees also fire during world CONSTRUCTION / pre-sim with non-live
// args (is_new_week seen as 1536, tick behind the epoch), which are not the
// dispatcher-driven daily ticks we want to diff. Set in anchorTick.
let g_tick_diff_armed  = false;

// Ship one GAME_WORLD region (already an absolute NativePointer) as a blob.
function tickDiffRegion(phase, va, arg, region, addr, len) {
    if (len <= 0) return;
    try {
        send({kind: 'tick_diff', phase: phase, va: va, arg: arg,
              region: region, len: len, t_ms: nowMs()},
             ptr(addr).readByteArray(len));
    } catch (e) {
        err('tickDiffRegion', region + ' @' + ptr(addr) + ' len=' + len +
            ': ' + e.message);
    }
}

// Dump the whole econ+tracker slice of GAME_WORLD for one phase of one callee.
function tickDiffDump(phase, va, arg) {
    try {
        const office_count   = rva(TD_GW + 0x08).readU16();
        const merchant_count = rva(TD_GW + 0x0a).readU16();
        const town_count     = rva(TD_GW + 0x10).readU32();
        const tick           = rva(TD_GW + 0x14).readU32();
        send({kind: 'tick_diff_meta', phase: phase, va: va, arg: arg,
              town_count: town_count, office_count: office_count,
              merchant_count: merchant_count, tick: tick, t_ms: nowMs()});
        // the GAME_WORLD header (0x0..0x20): clock, counts, tick — lets the
        // offline comparator derive counts + tick + is_new_week with no
        // manifest, straight from the dumps.
        tickDiffRegion(phase, va, arg, 'gwhdr', rva(TD_GW), 0x20);
        // the three parallel arrays (each behind a GAME_WORLD pointer)
        tickDiffRegion(phase, va, arg, 'towns',
            rva(TD_GW + 0x68).readPointer(), town_count * 0x9f8);
        tickDiffRegion(phase, va, arg, 'offices',
            rva(TD_GW + 0x74).readPointer(), office_count * 0x44c);
        tickDiffRegion(phase, va, arg, 'merchants',
            rva(TD_GW + 0x78).readPointer(), merchant_count * 0x650);
        // the town-distance byte matrix (+0x6c), town_count x town_count
        const mat = rva(TD_GW + 0x6c).readPointer();
        if (!mat.isNull())
            tickDiffRegion(phase, va, arg, 'matrix', mat, town_count * town_count);
        // the SUBOBJ (+0xe8): 0xa00 history + 8 slot-index bytes (the 8
        // pointers at +0xa08 are runtime-only — the buffers dump separately)
        const subobj = rva(TD_GW + 0xe8);
        tickDiffRegion(phase, va, arg, 'subobj', subobj, 0xa08);
        // the up-to-8 per-slot 0x28 aging buffers, dumped where the slot index
        // (subobj+0xa00+i) is live (!= 0xff), keyed slotbuf<i> so the port maps
        // them back onto slot_buf[i].
        for (let i = 0; i < 8; i++) {
            const idx = subobj.add(0xa00 + i).readU8();
            const p   = subobj.add(0xa08 + i * 4).readPointer();
            if (idx !== 0xff && !p.isNull())
                tickDiffRegion(phase, va, arg, 'slotbuf' + i, p, 0x28);
        }
    } catch (e) {
        err('tickDiffDump', 'va=0x' + (va >>> 0).toString(16) + ' ' + phase +
            ': ' + e.message);
    }
}

function installTickDiffHooks() {
    if (g_tick_diff_hooked || !g_tick_diff_vas.length) return;
    if (!g_is_retail_target) {
        log('tick_diff: non-retail target, VAs meaningless — skipped');
        return;
    }
    for (let i = 0; i < g_tick_diff_vas.length; i++) {
        const va = g_tick_diff_vas[i];
        let addr;
        try { addr = rva(va); } catch (e) { continue; }
        try {
            Interceptor.attach(addr, {
                onEnter: function (args) {
                    if (g_tick_diff_done[va] || !g_tick_diff_armed) return;
                    // --tick-diff-week: only count week-boundary firings. The
                    // dispatcher increments GAME_WORLD.tick (+0x14) BEFORE the
                    // case-0 callees, so it reads the boundary tick here.
                    if (g_tick_diff_week) {
                        let tk = 0;
                        try { tk = rva(TD_GW + 0x14).readU32(); } catch (_) { return; }
                        if ((tk % 1792) !== 0) return;
                    }
                    const n = (g_tick_diff_hits[va] || 0) + 1;
                    g_tick_diff_hits[va] = n;
                    if (n < g_tick_diff_nth) return;
                    this.td_cap = true;
                    // __thiscall: this=ecx (GAME_WORLD[+0xe8]); param_1 = args[0]
                    // = is_new_week (0x5315c0) / tick (0x535450).
                    this.td_arg = args[0].toUInt32();
                    tickDiffDump('enter', va, this.td_arg);
                },
                onLeave: function () {
                    if (!this.td_cap || g_tick_diff_done[va]) return;
                    tickDiffDump('leave', va, this.td_arg);
                    g_tick_diff_done[va] = true;
                    log('tick_diff: captured va=0x' + (va >>> 0).toString(16) +
                        ' (firing #' + g_tick_diff_hits[va] + ')');
                },
            });
        } catch (e) { err('installTickDiffHooks', e.message); }
    }
    g_tick_diff_hooked = true;
    log('tick_diff: hooked ' + g_tick_diff_vas.length + ' VA(s), nth=' +
        g_tick_diff_nth);
}

// ─── arc_* file-load trace (--arc-file-trace) ────────────────────────────
// Maps the engine's binary file loads by hooking the Archiver.dll exports the
// CArcFile reader (FUN_004027{40,60,80,a0}, vtable 0x66a7dc) is built on:
//   arc_CreateFile(container, filename) -> handle   (open)
//   arc_Read(handle, dst, n)                         (sequential read)
//   arc_ReleaseFile(handle)                          (close)
// For each opened file we emit the filename, the EXE-side open-site backtrace
// (runtime frames mapped back to Ghidra VAs — names the deserializer that
// opened it), and on close the total bytes + Read count. The save/scenario
// world deserializer is whatever opens the big game-world file between the
// SUBSCREEN and INGAME anchors. Read-only; no behavior change. See
// docs/findings/save-load.md.
let g_arc_trace_enabled = false;
let g_arc_handles       = {};    // handle(str) -> {file, frame, bytes, reads, callers}
let g_arc_exe_lo = null, g_arc_exe_hi = null;   // EXE module range (for caller mapping)

// First few EXE-module frames of the current call stack, as Ghidra VA hex
// strings (skips frames inside Archiver.dll / the CRT). Cheap enough to run
// per open (opens are rare); never called from the hot arc_Read path.
function arcCallers(ctx) {
    const out = [];
    if (g_arc_exe_lo === null) return out;
    try {
        const bt = Thread.backtrace(ctx, Backtracer.FUZZY);
        for (let i = 0; i < bt.length && out.length < 8; i++) {
            const p = bt[i];
            if (p.compare(g_arc_exe_lo) >= 0 && p.compare(g_arc_exe_hi) < 0) {
                out.push('0x' + p.sub(g_base).add(IMAGE_BASE).toUInt32().toString(16));
            }
        }
    } catch (_) {}
    return out;
}

function installArcFileTrace() {
    const arc = Process.findModuleByName('Archiver.dll');
    if (!arc) { log('arc_trace: Archiver.dll not loaded — skipped'); return; }
    const exe = Process.findModuleByName(MODULE_NAME);
    if (exe) { g_arc_exe_lo = exe.base; g_arc_exe_hi = exe.base.add(exe.size); }
    const create = arc.findExportByName('arc_CreateFile');
    const read   = arc.findExportByName('arc_Read');
    const rel    = arc.findExportByName('arc_ReleaseFile');
    let n = 0;
    if (create) {
        Interceptor.attach(create, {
            onEnter: function (a) {
                // arc_CreateFile(container, filename) — stack args (ia32).
                this.arc_name = '?';
                try { this.arc_name = a[1].readCString(); } catch (_) {}
                this.arc_callers = arcCallers(this.context);
            },
            onLeave: function (r) {
                const ok = !r.isNull();
                const h  = r.toString();
                if (ok) {
                    g_arc_handles[h] = {file: this.arc_name,
                        frame: g_manual_frame_counter, bytes: 0, reads: 0,
                        callers: this.arc_callers};
                }
                send({kind: 'arc_open', file: this.arc_name,
                      handle: ok ? h : null, ok: ok,
                      frame: g_manual_frame_counter, callers: this.arc_callers});
            },
        });
        n++;
    }
    if (read) {
        Interceptor.attach(read, {
            onEnter: function (a) {
                // arc_Read(handle, dst, n) — aggregate only (hot path).
                const rec = g_arc_handles[a[0].toString()];
                if (rec) { rec.bytes += (a[2].toInt32() >>> 0); rec.reads++; }
            },
        });
        n++;
    }
    if (rel) {
        Interceptor.attach(rel, {
            onEnter: function (a) {
                const h = a[0].toString();
                const rec = g_arc_handles[h];
                if (rec) {
                    send({kind: 'arc_close', file: rec.file, handle: h,
                          bytes: rec.bytes, reads: rec.reads,
                          open_frame: rec.frame,
                          close_frame: g_manual_frame_counter,
                          callers: rec.callers});
                    delete g_arc_handles[h];
                }
            },
        });
        n++;
    }
    log('arc_trace: hooked ' + n + ' Archiver.dll exports' +
        (g_arc_exe_lo ? '' : ' (EXE range unresolved — callers unmapped)'));
}

// ─── sim-object placement write-trace (--sim-write-trace) ─────────────────
// M3: capture HOW the new-game world-build populates the scrollmap object
// grid (+0xc310) + object table (+0x3fc) — the buildings / city wall / dock
// warehouses the `.town` can't carry (findings/ingame-sim-objects.md). The
// placement happens in a burst just before the first INGAME (engine frames
// 336-337). We hook the two placement primitives RE'd statically:
//   FUN_005934e0(scrollmap=ECX, &row, &col, &id, &sub)   __thiscall, ret 0x10
//       — writes c310[grid_w*row + col] = {u16 id @0, u8 sub @2}; per-CELL stamp.
//   FUN_00559810(object, desc)                           __cdecl, bare ret
//       — a creature stamps its whole footprint: walks obj+0x24 (footprint
//         table) and calls FUN_005934e0 once per cell; the scrollmap `this` it
//         passes is the global DAT_006e51ac. Per-OBJECT; its caller is the
//         per-class add-to-map (FUN_0057b110 / 0056e6a0 / …).
// For each call we emit the args + the EXE-side FUZZY backtrace mapped to
// Ghidra VAs — the creation call stack that names the sim world-build
// (FUN_00498760 subtree / per-town FUN_00595ca0) + the +0x3fc registrar. We
// also hook the shared creation funnel — the factory FUN_00557d10(type) and the
// id-table registrar FUN_00568b20(table,obj,id) — capturing each object's class
// (`type`) + its +0x3fc id live (the data-source class distribution + registrar).
// The per-call lines are the full census (object class + every footprint cell);
// the INGAME-time summary de-dups the creator chains by frequency (FUZZY noise
// scatters; the genuine frames recur). Read-only; no behavior change.
let g_sim_write_enabled    = false;
let g_sim_write_active      = true;    // false after first INGAME (build done)
let g_sim_write_summarized  = false;
let g_sim_exe_lo = null, g_sim_exe_hi = null;
let g_sim_calls   = 0;
let g_sim_chains  = {};                 // "hook|va,va,…" -> {hook,callers,count,first_frame,samples}
const SIM_PLACE_VA = 0x005934e0;        // FUN_005934e0 placement primitive
const SIM_STAMP_VA = 0x00559810;        // FUN_00559810 footprint stamp
const SIM_FACTORY_VA  = 0x00557d10;     // FUN_00557d10(type) creature-class factory
const SIM_REGISTER_VA = 0x00568b20;     // FUN_00568b20(table,obj,id) — +0x3fc registrar
const SIM_CALL_CAP = 8000;              // backstop against post-build churn
const SIM_SAMPLES_PER_CHAIN = 12;

// FUZZY backtrace → the EXE-module frames as Ghidra VA hex strings (skips
// frames outside Patrician3.exe). Opens are rare → cheap; mirrors arcCallers.
function simCallers(ctx) {
    const out = [];
    if (g_sim_exe_lo === null) return out;
    try {
        const bt = Thread.backtrace(ctx, Backtracer.FUZZY);
        for (let i = 0; i < bt.length && out.length < 16; i++) {
            const p = bt[i];
            if (p.compare(g_sim_exe_lo) >= 0 && p.compare(g_sim_exe_hi) < 0) {
                out.push('0x' + p.sub(g_base).add(IMAGE_BASE).toUInt32().toString(16));
            }
        }
    } catch (_) {}
    return out;
}

function simWriteRecord(hook, rec, callers, frame) {
    const key = hook + '|' + callers.join(',');
    let ch = g_sim_chains[key];
    if (!ch) {
        ch = g_sim_chains[key] = {hook: hook, callers: callers, count: 0,
                                  first_frame: frame, samples: []};
    }
    ch.count++;
    if (ch.samples.length < SIM_SAMPLES_PER_CHAIN) ch.samples.push(rec);
    send({kind: 'sim_write', hook: hook, frame: frame, callers: callers, rec: rec});
}

// Fired on the first INGAME edge (build complete): emit the de-duped creator
// chains sorted by call count. Idempotent.
function simWriteFinalize(frame) {
    if (!g_sim_write_enabled || g_sim_write_summarized) return;
    g_sim_write_summarized = true;
    g_sim_write_active = false;
    const chains = Object.keys(g_sim_chains)
        .map(function (k) { return g_sim_chains[k]; })
        .sort(function (a, b) { return b.count - a.count; });
    send({kind: 'sim_write_summary', frame: frame, t_ms: nowMs(),
          total_calls: g_sim_calls, distinct_chains: chains.length,
          chains: chains});
    log('SIM_WRITE done: ' + g_sim_calls + ' placement calls @ <=f' + frame +
        ', ' + chains.length + ' distinct creator chains (→ sim_write_trace.jsonl)');
}

function installSimWriteTrace() {
    const exe = Process.findModuleByName(MODULE_NAME);
    if (!exe) { log('sim_write_trace: EXE module not found — skipped'); return; }
    g_sim_exe_lo = exe.base; g_sim_exe_hi = exe.base.add(exe.size);
    let n = 0;
    // FUN_005934e0(scrollmap=ECX, &col, &row, &id, &sub) — per-cell stamp.
    // Arg order (col, row) confirmed vs the live c310 grid census: the
    // multiplied arg ([esp+8]) is the ROW, the added arg ([esp+4]) is the COL;
    // cell = grid_w*row + col (row-major, grid_w == .town width). See
    // findings/ingame-sim-objects.md §write-trace.
    Interceptor.attach(rva(SIM_PLACE_VA), {
        onEnter: function () {
            if (!g_sim_write_active || g_sim_calls >= SIM_CALL_CAP) return;
            g_sim_calls++;
            const frame = g_manual_frame_counter;
            const rec = {};
            try {
                const sp  = this.context.esp;
                const sm  = this.context.ecx;             // scrollmap `this`
                const col = sp.add(0x4 ).readPointer().readS32();
                const row = sp.add(0x8 ).readPointer().readS32();
                const id  = sp.add(0xc ).readPointer().readU16();
                const sub = sp.add(0x10).readPointer().readU8();
                let gw = 0; try { gw = sm.add(0xc314).readS32(); } catch (_) {}
                rec.sm = gva(sm); rec.col = col; rec.row = row;
                rec.id = id; rec.sub = sub;
                rec.gw = gw; rec.cell = (gw > 0) ? (gw * row + col) : -1;
            } catch (e) { rec.err = String(e); }
            simWriteRecord('place', rec, simCallers(this.context), frame);
        },
    });
    n++;
    // FUN_00559810(object, desc) — per-object footprint stamp.
    Interceptor.attach(rva(SIM_STAMP_VA), {
        onEnter: function () {
            if (!g_sim_write_active || g_sim_calls >= SIM_CALL_CAP) return;
            g_sim_calls++;
            const frame = g_manual_frame_counter;
            const rec = {};
            try {
                const sp   = this.context.esp;
                const obj  = sp.add(0x4).readPointer();   // the creature object
                const desc = sp.add(0x8).readPointer();   // placement descriptor
                rec.obj = gva(obj);
                try { rec.vt0 = gva(obj.readPointer()); }        catch (_) {}
                try { rec.vt4 = gva(obj.add(0x4).readPointer()); } catch (_) {}
                try { rec.oid = obj.add(0x16).readU16(); }        catch (_) {}
                try { rec.sz  = obj.add(0x14).readS32(); }        catch (_) {}
                // descriptor: origin (+6/+0xa as words) + footprint indices (+0xc/+0xd)
                try {
                    rec.d6 = desc.add(0x6).readS16();
                    rec.da = desc.add(0xa).readS16();
                    rec.dc = desc.add(0xc).readU8();
                    rec.dd = desc.add(0xd).readU8();
                } catch (_) {}
            } catch (e) { rec.err = String(e); }
            simWriteRecord('stamp', rec, simCallers(this.context), frame);
        },
    });
    n++;
    // ── creation funnel: factory (type) + registrar (+0x3fc[id]=obj) ──────
    // Every placement block funnels through the SAME sequence (byte-verified
    // in both group drivers FUN_00598280 / FUN_00595ca0):
    //   obj = FUN_00557d10(type)            creature-class factory (37-case
    //                                        switch @0x5584b4 → operator new +
    //                                        class ctor); `type` = class selector
    //   id  = FUN_00568a70(table, 1)        first-free slot in the id table
    //   FUN_00568b20(table, obj, id)        writes (*(scrollmap+0x3fc))[id]=obj
    //                                        (table obj @ scrollmap+0x3f8: data@+4,
    //                                        maxid@+0xc, capacity@+0x14) — the
    //                                        +0x3fc id↔render-object registrar
    //   obj->vtable[0x40](pos…)             add-to-map → FUN_00559260 (descriptor)
    //                                        → FUN_0059b5b0 (query) → stamp/place
    // Hooking the factory (type + returned obj + render vtable @obj+4) and the
    // registrar (obj + id) ground-truths the data-source class distribution and
    // the id↔object mapping, correlated by object pointer with the stamp/place
    // records. Read-only; gated to the build burst like place/stamp.
    Interceptor.attach(rva(SIM_FACTORY_VA), {
        onEnter: function () {
            this.sim_on = (g_sim_write_active && g_sim_calls < SIM_CALL_CAP);
            if (!this.sim_on) return;
            this.sim_frame   = g_manual_frame_counter;
            this.sim_callers = simCallers(this.context);
            try { this.sim_type = this.context.esp.add(0x4).readU32(); }   // cdecl arg0 = class id (0..36)
            catch (_) { this.sim_type = -1; }
        },
        onLeave: function (retval) {
            if (!this.sim_on) return;
            const rec = {type: this.sim_type};
            try {
                rec.obj = gva(retval);                                     // new creature object
                try { rec.vt4 = gva(retval.add(0x4).readPointer()); } catch (_) {}  // render vtable (pm58 class)
            } catch (e) { rec.err = String(e); }
            simWriteRecord('factory', rec, this.sim_callers, this.sim_frame);
        },
    });
    n++;
    Interceptor.attach(rva(SIM_REGISTER_VA), {
        onEnter: function () {
            if (!g_sim_write_active || g_sim_calls >= SIM_CALL_CAP) return;
            const frame = g_manual_frame_counter;
            const rec = {};
            try {
                const sp  = this.context.esp;
                rec.tbl = gva(this.context.ecx);           // table object @ scrollmap+0x3f8
                rec.obj = gva(sp.add(0x4).readPointer());  // arg0 = object
                rec.id  = sp.add(0x8).readU32() & 0xffff;  // arg1 = id (slot), masked like the callee
                try { rec.vt4 = gva(sp.add(0x4).readPointer().add(0x4).readPointer()); } catch (_) {}
            } catch (e) { rec.err = String(e); }
            simWriteRecord('register', rec, simCallers(this.context), frame);
        },
    });
    n++;
    log('sim_write_trace: hooked ' + n + ' creation primitives ' +
        '(place=0x5934e0 stamp=0x559810 factory=0x557d10 register=0x568b20)' +
        (g_sim_exe_lo ? '' : ' (EXE range unresolved)'));
}

// Screen-input vtable probe (--screen-input-probe). The mouse-button/move
// MFC handlers (OnLButtonDown FUN_004c0c20, OnMouseMove FUN_004c0d30, …) all
// funnel through the forwarder FUN_004b9320:
//   this = scene ctx (0x6da5f0); if [this+0x10] != 0:
//     screen  = [this+0xc]; subobj = [screen+8]; vtable = [subobj+0];
//     call vtable[0x13c](flags, x, y)        // the per-screen LButtonDown impl
// The per-screen click handler is whatever sits at vtable+0x13c for the
// *currently active* screen — so hooking the forwarder and resolving the slot
// live names the handler for whatever screen is up (menu / subscreen / in-game).
// We log the resolved VAs (rebased to Ghidra image-base) the first few times
// the chain is live, then stay quiet. Read-only; no behavior change.
let g_screen_input_probe   = false;
let g_screen_input_seen    = {};   // "screenVA:slotVA" -> true (de-dup logging)
let g_screen_input_hits    = 0;
const SCREEN_INPUT_FWD_VA  = 0x004b9320;
function gva(p) {              // runtime ptr -> Ghidra VA string
    try { return '0x' + p.sub(g_base).add(IMAGE_BASE).toUInt32().toString(16); }
    catch (_) { return '?'; }
}
const SCREEN_CTX_VA = 0x006da5f0;   // scene/screen context (OnLButtonDown's ecx)
function installScreenInputProbe() {
    if (!g_is_retail_target) {
        log('screen_input_probe: non-retail target — skipped'); return;
    }
    // The vtable chain is RESIDENT whenever a screen is active — it does not
    // need a click to read. Walk it from the global scene ctx each frame so the
    // probe resolves at the resting menu (and re-resolves as screens change),
    // independent of how input is being driven (replay pokes globals and never
    // calls the WndProc handlers). Same chain the forwarder FUN_004b9320 uses.
    Interceptor.attach(rva(ADDR.fn_frame_limiter), {
        onEnter: function () {
            try {
                const self = rva(SCREEN_CTX_VA);
                if (self.add(0x10).readU32() === 0) return;  // [+0x10] gate: no active screen
                const screen = self.add(0xc).readPointer();
                if (screen.isNull()) return;
                const subobj = screen.add(0x8).readPointer();
                if (subobj.isNull()) return;
                const vtable = subobj.readPointer();
                const slot138 = vtable.add(0x138).readPointer();
                const slot13c = vtable.add(0x13c).readPointer();
                const slot140 = vtable.add(0x140).readPointer();
                const key = gva(screen) + ':' + gva(slot13c);
                if (g_screen_input_seen[key]) return;
                g_screen_input_seen[key] = true;
                if (g_screen_input_hits++ > 12) return;
                log('screen_input_probe[f' + g_manual_frame_counter + ']: ' +
                    'screen=' + gva(screen) + ' subobj=' + gva(subobj) +
                    ' vtable=' + gva(vtable) +
                    ' +0x138(move?)=' + gva(slot138) +
                    ' +0x13c(LBtnDn)=' + gva(slot13c) +
                    ' +0x140(up?)=' + gva(slot140));
                // Child-control array walk (the container OnLButtonDown
                // FUN_004b5d60 dispatches to children at subobj+0x94, stride
                // 0x10: {ptr,x,y,?}; count at +0xc0; focused +0xc8; captured
                // +0xd4). Dump each child's vtable + the dispatch slots the
                // container calls so the colormap hit-test (vtable[0x38]) and
                // activate (vtable[0xb0]) methods can be located statically.
                try {
                    const arr   = subobj.add(0x94).readPointer();
                    const count = subobj.add(0xc0).readS32();
                    const foc   = subobj.add(0xc8).readS32();
                    const cap   = subobj.add(0xd4).readS32();
                    log('  children: arr=' + (arr.isNull() ? 'NULL' : gva(arr)) +
                        ' count=' + count + ' focused=' + foc + ' captured=' + cap);
                    if (!arr.isNull() && count > 0 && count < 256) {
                        for (let i = 0; i < count; i++) {
                            const child = arr.add(i * 0x10).readPointer();
                            if (child.isNull()) { log('    [' + i + '] NULL'); continue; }
                            const cx = arr.add(i * 0x10 + 4).readS32();
                            const cy = arr.add(i * 0x10 + 8).readS32();
                            const cvt = child.readPointer();
                            log('    [' + i + '] child=' + gva(child) + ' x=' + cx + ' y=' + cy +
                                ' vt=' + gva(cvt) +
                                ' +0x18=' + gva(cvt.add(0x18).readPointer()) +
                                ' +0x38(hit)=' + gva(cvt.add(0x38).readPointer()) +
                                ' +0xb0(act)=' + gva(cvt.add(0xb0).readPointer()) +
                                ' +0xbc=' + gva(cvt.add(0xbc).readPointer()) +
                                ' +0xc0=' + gva(cvt.add(0xc0).readPointer()) +
                                ' +0x158=' + gva(cvt.add(0x158).readPointer()));
                        }
                    }
                } catch (ce) { log('  children: walk failed ' + ce); }
            } catch (e) { /* chain not ready this frame */ }
        },
    });
    log('screen_input_probe: armed (per-frame walk of scene ctx 0x6da5f0)');
}

// ─── input force replay (PostMessage of recorded WM_* events) ──────────
// Replays a recorded JSONL trace of WM_* events into the engine's main
// window. The trace is loaded via init({input_trace: [...]}) and sorted
// ascending by frame at init time; this hook drains pending entries with
// frame <= frameNo() once per main-loop iteration and PostMessage's each
// one into the game-main HWND's message queue.
//
// Why PostMessage:
//   * Bypasses focus requirements (PostMessage delivers regardless of
//     which window is foregrounded — Patrician 3 normally only sees
//     hardware input when focused, which doesn't survive --hide-window).
//   * Bit-exact replay of the recorder's stream: input_recorder captures
//     {msg, wparam, lparam} from DispatchMessage; we PostMessage the same
//     tuple back, and the engine's own pump consumes them via
//     DispatchMessageA in the next iteration — same surface the OS would
//     have driven them through.
//   * Synthetic alternatives (SendInput / WH_KEYBOARD_LL injection) would
//     additionally feed DirectInput / GetAsyncKeyState pollers. We've
//     verified the engine consumes input solely through DispatchMessage;
//     PostMessage is sufficient and cheaper.
//
// Timing rationale: hook fn_frame_limiter onLeave AFTER the frame counter
// hook (which updates g_manual_frame_counter). At that point frameNo()
// equals the post-frame_limiter counter for the current iteration — the
// same value the recorder captured for any event dispatched in this iter's
// pump cycle. PostMessage'd here lands in the queue before the pump runs
// (pump comes immediately after frame_limiter returns); the engine
// dispatches our message in the same iteration. Frame-exact replay.
// ─── anchor-gated segtrace replay: pure cursor helpers ─────────────────
// These mirror src/input_segtrace.c's state machine (which is host-tested with
// 24 checks). A raw trace is segment 0 alone (base 0) → absolute replay,
// behaviourally identical to the pre-segtrace path; a segtrace adds segments
// that each wait on an anchor before their (rebased) rows fire.
function inputSegTotalRows() {
    let n = 0;
    for (let i = 0; i < g_input_segs.length; i++) n += g_input_segs[i].rows.length;
    return n;
}
// 1 once the LAST segment's rows are all dispatched. A trace still parked
// before an un-fired {wait} is NOT done — it has rows queued behind that anchor.
function inputReplayDone() {
    if (g_seg_i + 1 < g_input_segs.length) return false;
    if (g_seg_i >= g_input_segs.length)    return true;
    return g_row_i >= g_input_segs[g_seg_i].rows.length;
}
// Segment replay is "active" (so anchorTick must run to gate it) only when there
// is a real anchor-waiting segment beyond segment 0 and replay is enabled.
function inputSegActive() {
    return g_input_force_active && g_input_segs.length > 1;
}
// On a screen-state edge, note that anchor `name` fired at `frame` IFF the NEXT
// segment is waiting on it. The drain (which owns the dispatch machinery) acts on
// it: flush the current segment's stragglers, then open the next with base=frame.
// Re-entering an already-passed state is ignored (a segment only waits on its own
// anchor). One pending slot suffices: anchorTick and the drain run 1:1 per
// frame_limiter exit, anchorTick first (its call site is in the frame-counter
// hook's onLeave, installed before this hook — see the timing rationale below).
function inputReplayNoteAnchor(name, frame) {
    if (g_seg_i + 1 >= g_input_segs.length) return;
    if (g_input_segs[g_seg_i + 1].wait !== name) return;
    g_pending_anchor = {name: name, frame: frame >>> 0};
}
// Build the segment list from the driver's ordered segtrace op stream
// (cfg.input_segtrace): {wait} opens a segment; rows append to the current
// segment in FILE ORDER (frames are per-segment-relative — never globally
// sorted); caprange / unknown ops are dropped (retail capture is driven by
// capture_at_anchor specs, not the trace). Mirrors input_segtrace_parse().
function buildSegsFromSegtrace(ops) {
    const segs = [{wait: '', rows: []}];
    for (let i = 0; i < ops.length; i++) {
        const op = ops[i];
        if (op && typeof op.wait === 'string') {
            segs.push({wait: op.wait, rows: []});
        } else if (op && typeof op.msg === 'number' && op.msg > 0) {
            segs[segs.length - 1].rows.push({
                frame:    op.frame   | 0,
                msg:      op.msg     | 0,
                wparam:   (op.wparam | 0) >>> 0,
                lparam:   (op.lparam | 0) >>> 0,
                msg_name: op.msg_name || '',
            });
        }
    }
    return segs;
}

function installInputForceHook() {
    if (inputSegTotalRows() === 0) {
        log('input_force: trace is empty, hook not installed');
        return;
    }
    const u32 = Process.findModuleByName('user32.dll');
    if (!u32) { err('installInputForce', 'user32.dll not loaded'); return; }
    // Resolve both PostMessageA + SendMessageA. The flag g_input_force_sync
    // selects which one fires per replay. SendMessage is synchronous (calls
    // WindowProc directly on our thread, no queue, no OS-side mouse-coord
    // recomputation) and bypasses the lParam-transform that PostMessage'd
    // mouse messages suffer from — but it runs the engine's window proc
    // mid-frame_limiter, which may have subtle re-entrancy implications.
    const pma = u32.findExportByName('PostMessageA');
    if (!pma) { err('installInputForce', 'PostMessageA not exported'); return; }
    const sma = u32.findExportByName('SendMessageA');
    if (!sma) { err('installInputForce', 'SendMessageA not exported'); return; }
    // BOOL PostMessageA(HWND, UINT, WPARAM, LPARAM) → BOOL
    // LRESULT SendMessageA(HWND, UINT, WPARAM, LPARAM) → LRESULT (32-bit on x86)
    g_post_message_a = new NativeFunction(pma, 'int32',
        ['pointer', 'uint32', 'uint32', 'uint32'], 'stdcall');
    const sendMessageA = new NativeFunction(sma, 'int32',
        ['pointer', 'uint32', 'uint32', 'uint32'], 'stdcall');
    // GetLastError for diagnostics when PostMessage fails (rare, but the
    // common modes — 5 ACCESS_DENIED across UIPI boundaries, 1400
    // INVALID_WINDOW_HANDLE, 1816 NOT_ENOUGH_QUOTA — are worth surfacing).
    const k32 = Process.findModuleByName('kernel32.dll');
    let getLastError = null;
    if (k32) {
        const gle = k32.findExportByName('GetLastError');
        if (gle) {
            getLastError = new NativeFunction(gle, 'uint32', [], 'stdcall');
        }
    }
    // IsWindow(HWND) → BOOL: quick way to confirm the HWND is still valid
    // (engine destroying its window before our trace finishes would be a
    // failure mode worth detecting cleanly rather than as 16× ok=0).
    let isWindow = null;
    const isw = u32.findExportByName('IsWindow');
    if (isw) {
        isWindow = new NativeFunction(isw, 'int32', ['pointer'], 'stdcall');
    }

    // Bind the logical mouse-position globals for the global-poke path.
    if (g_input_via_globals && g_is_retail_target) {
        g_mouse_x_ptr = rva(ADDR.var_mouse_x);
        g_mouse_y_ptr = rva(ADDR.var_mouse_y);
    }
    // Decode a WM_MOUSE_* lParam into signed client coords (lo/hi 16-bit).
    // At the harness's 800×600 1:1 windowed mode client == logical, so the
    // decoded coords map straight onto var_mouse_x/y. (Cross-resolution
    // replay would need the engine's client→logical scale; out of scope —
    // the harness always replays at the recording's window size.)
    const decodeXY = function (lparam) {
        let x = lparam & 0xffff, y = (lparam >>> 16) & 0xffff;
        if (x & 0x8000) x -= 0x10000;
        if (y & 0x8000) y -= 0x10000;
        return [x, y];
    };
    const isMouseMsg  = function (m) { return m >= 0x200 && m <= 0x20a; };

    // Dispatch ONE replay row `e` (segment-relative frame) to `target`. The
    // message-injection logic is IDENTICAL to the proven absolute path — only
    // the scheduling (which rows are due) moved out to drainSegment.
    // `requestedAbs` is the absolute frame the row was scheduled for
    // (g_seg_base + e.frame); for a raw trace g_seg_base==0 so it == e.frame.
    const dispatchRow = function (e, requestedAbs, target) {
        let ok = 0;
        let lastErr = 0;
        let api;
        try {
            if (g_input_via_globals && g_mouse_x_ptr !== null &&
                isMouseMsg(e.msg)) {
                // Mouse-safe path: never touch the OS cursor.
                //  (1) Pin the engine's logical cursor by writing var_mouse_x/y
                //      directly — defends the scripted position against a stray
                //      real WM_MOUSEMOVE and is what the per-frame poll +
                //      feather-cursor draw read.
                //  (2) SendMessageA the event so the engine's real handler runs:
                //      OnMouseMove (FUN_004c0d30) dispatches the move to the
                //      active screen (→ FUN_004b93e0) which latches the hovered
                //      menu item / fades the gold overlay; the button handlers
                //      dispatch the click. SendMessage is synchronous, passes
                //      lParam verbatim (no PostMessage coord mangling), and does
                //      NOT move the physical cursor.
                const xy = decodeXY(e.lparam >>> 0);
                g_mouse_hold_x = xy[0];
                g_mouse_hold_y = xy[1];
                g_mouse_x_ptr.writeS32(g_mouse_hold_x);
                g_mouse_y_ptr.writeS32(g_mouse_hold_y);
                if (e.msg === 0x200) {
                    // Move: SendMessage (sync, verbatim lParam) so OnMouseMove's
                    // hit-test dispatch latches the hovered item this frame.
                    ok = sendMessageA(
                        target, e.msg >>> 0, e.wparam >>> 0, e.lparam >>> 0);
                    api = 'globals+SendMessageA';
                } else if (g_suppress_real_input) {
                    // Real-input suppression filters the message queue, so a
                    // PostMessage'd click would be dropped too — deliver clicks
                    // via SendMessage (bypasses the queue). Handler reads globals.
                    ok = sendMessageA(
                        target, e.msg >>> 0, e.wparam >>> 0, e.lparam >>> 0);
                    api = 'globals+SendMessageA(suppress)';
                } else {
                    // Button/wheel: PostMessage (queued) so the engine processes
                    // the click in its OWN pump, not reentrantly from inside this
                    // frame-limiter hook — a reentrant Exit click starts teardown
                    // mid-render and hangs the loop. Handler reads the pinned
                    // globals (not the lParam), so the queue-side coord recompute
                    // is harmless here.
                    ok = g_post_message_a(
                        target, e.msg >>> 0, e.wparam >>> 0, e.lparam >>> 0);
                    api = 'globals+PostMessageA';
                }
                if (ok === 0 && getLastError) lastErr = getLastError();
            } else if (g_input_force_sync) {
                // SendMessageA: synchronous, returns LRESULT from WindowProc.
                // Bypasses the queue + Windows' mouse-coord recomputation that
                // mangles PostMessage'd WM_MOUSE_* lParam values. (Keyboard
                // always lands here even in globals mode — engine reads keys.)
                ok = sendMessageA(
                    target, e.msg >>> 0, e.wparam >>> 0, e.lparam >>> 0);
                api = 'SendMessageA';
                if (ok === 0 && getLastError) lastErr = getLastError();
            } else {
                ok = g_post_message_a(
                    target, e.msg >>> 0, e.wparam >>> 0, e.lparam >>> 0);
                api = 'PostMessageA';
                if (ok === 0 && getLastError) lastErr = getLastError();
            }
        } catch (ex) {
            err('input_force.post', ex.message);
            ok = -1;
            api = 'exception';
        }
        g_input_force_count++;
        send({kind:            'input_forced',
              requested_frame: requestedAbs,
              actual_frame:    frameNo(),
              seg:             g_input_segs[g_seg_i].wait || '(abs)',
              msg:             e.msg,
              msg_name:        e.msg_name || '',
              wparam:          e.wparam,
              lparam:          e.lparam,
              ok:              ok,
              last_error:      lastErr,
              api:             api,
              target_hwnd:     hwndKey(target),
              target_src:      (target === g_dispatch_hwnd ? 'dispatch'
                                                           : 'create_a'),
              seq:             g_input_force_count,
              t_ms:            nowMs()});
    };
    // Dispatch the current segment's rows whose absolute frame (g_seg_base +
    // row.frame) is <= `upto`. Mirrors input_segtrace.c drain(). `upto` =
    // 0xffffffff flushes the whole segment (straggler flush on anchor advance).
    const drainSegment = function (upto, target) {
        if (g_seg_i >= g_input_segs.length) return;
        const seg = g_input_segs[g_seg_i];
        while (g_row_i < seg.rows.length) {
            const e = seg.rows[g_row_i];
            const abs = (g_seg_base + e.frame) >>> 0;
            if (abs > upto) break;
            g_row_i++;
            dispatchRow(e, abs, target);
        }
    };

    Interceptor.attach(rva(ADDR.fn_frame_limiter), {
        onLeave: function () {
            // Hold the scripted cursor position against stray real moves:
            // re-assert it every frame while the replay still has rows to
            // deliver (including while parked before an un-fired {wait}).
            // Costs two writes/frame and makes the physical mouse irrelevant.
            if (g_input_via_globals && g_mouse_x_ptr !== null &&
                g_mouse_hold_x !== null && !inputReplayDone()) {
                g_mouse_x_ptr.writeS32(g_mouse_hold_x);
                g_mouse_y_ptr.writeS32(g_mouse_hold_y);
            }
            // Nothing left to do and no anchor advance pending → idle. (A pending
            // anchor always implies a not-yet-opened segment, so !done here.)
            if (inputReplayDone() && g_pending_anchor === null) return;
            // Pick a valid Send/PostMessage target: dispatch HWND first (the
            // engine's actual input target — updated every DispatchMessage, and
            // class-gated to the game's own window, never the IME/OLE
            // top-levels), CreateWindowExA result as a fallback for the brief
            // window before the engine has dispatched anything. If both are null
            // or stale, skip this iter (retry next frame; a pending anchor waits).
            let target = null;
            if (g_dispatch_hwnd !== null &&
                isWindow && isWindow(g_dispatch_hwnd) !== 0) {
                target = g_dispatch_hwnd;
            } else if (g_create_hwnd_a !== null &&
                       isWindow && isWindow(g_create_hwnd_a) !== 0) {
                target = g_create_hwnd_a;
            }
            if (target === null) return;
            const f = frameNo();
            // Act on a just-fired anchor (noted by anchorTick, which ran earlier
            // this same frame in the frame-counter hook's onLeave): flush the
            // current segment's stragglers — all due by now, since the distiller
            // buckets a row into the segment BEFORE the next anchor — then open
            // the next segment based at the firing frame, so its rows rebase to
            // when the state ACTUALLY arrived (turbo-immunity).
            if (g_pending_anchor !== null) {
                const pend = g_pending_anchor;
                g_pending_anchor = null;
                if (g_seg_i + 1 < g_input_segs.length &&
                    g_input_segs[g_seg_i + 1].wait === pend.name) {
                    drainSegment(0xffffffff, target);   // flush stragglers
                    g_seg_i++;
                    g_row_i = 0;
                    g_seg_base = pend.frame;
                    send({kind: 'input_seg_open', wait: pend.name,
                          base: pend.frame, seg_index: g_seg_i, frame: f,
                          t_ms: nowMs()});
                }
            }
            // Dispatch this segment's rows due by the current frame.
            drainSegment(f, target);
        },
    });
    const mouseMethod = (g_input_via_globals && g_mouse_x_ptr !== null)
        ? 'globals-poke (var_mouse_x/y @ ' + g_mouse_x_ptr + '/' +
          g_mouse_y_ptr + ', no OS cursor)'
        : (g_input_force_sync ? 'SendMessageA' : 'PostMessageA');
    const seg0 = g_input_segs[0].rows;
    const nWaits = g_input_segs.reduce(
        function (a, s) { return a + (s.wait ? 1 : 0); }, 0);
    const shape = (nWaits > 0)
        ? (nWaits + ' anchor-gated segments [' +
           g_input_segs.map(function (s) { return s.wait || 'seg0'; }).join('→') +
           ']')
        : ('absolute, first frame=' + (seg0[0] ? seg0[0].frame : '-') +
           ' last frame=' + (seg0.length ? seg0[seg0.length - 1].frame : '-'));
    log('input_force hook installed @ fn_frame_limiter onLeave: ' +
        inputSegTotalRows() + ' rows, ' + shape + ', ' +
        'mouse=' + mouseMethod + ' ' +
        'keyboard=' + (g_input_force_sync ? 'SendMessageA' : 'PostMessageA'));
}

// ─── message-pump counter ───────────────────────────────────────────────
// Phase A bootstrap: until we've identified the engine's per-frame
// "rendered something" point (DDraw Flip / Blt-to-primary), use the
// message pump as a tick proxy. The engine almost certainly pumps
// messages on every iteration of its main loop, so counting GetMessage
// or PeekMessage calls gives us a "did the loop turn over" signal.
//
// We emit a periodic event every N pumps so the driver knows we're alive
// but doesn't drown in messages. Cheap to remove once a DDraw hook is in.
function installMessagePumpCounter(emitEveryN) {
    const u32 = Process.findModuleByName('user32.dll');
    if (!u32) { err('installMessagePumpCounter', 'user32.dll not loaded'); return; }

    let getMsgCount  = 0;
    let peekMsgCount = 0;

    const attachIf = function (name) {
        const exp = u32.findExportByName(name);
        if (!exp) {
            log('user32!' + name + ' not exported (unusual but not fatal)');
            return;
        }
        Interceptor.attach(exp, {
            onLeave: function (retval) {
                if (name === 'GetMessageA' || name === 'GetMessageW') {
                    getMsgCount++;
                    if (getMsgCount % emitEveryN === 0) {
                        send({kind: 'msg', api: name, count: getMsgCount,
                              t_ms: nowMs(), frame: frameNo()});
                    }
                } else {
                    peekMsgCount++;
                    if (peekMsgCount % emitEveryN === 0) {
                        send({kind: 'msg', api: name, count: peekMsgCount,
                              t_ms: nowMs(), frame: frameNo()});
                    }
                }
                // Bump the manual frame counter on every pump for now.
                // DDraw hook will replace this with per-Flip bumping
                // once we land it.
                g_manual_frame_counter++;
            },
        });
        log(name + ' hook installed');
    };
    attachIf('GetMessageA');
    attachIf('GetMessageW');
    attachIf('PeekMessageA');
    attachIf('PeekMessageW');
}

// ─── real-input suppression (hidden-window test isolation) ─────────────
// Hook the engine's message pump (Peek/GetMessage*) and rewrite any real
// mouse (0x200–0x20a) or keyboard (0x100–0x108) message it pulls from the
// queue to WM_NULL, so the user's physical mouse/keyboard can't perturb a
// replay running in a hidden window. Our injected input is delivered via
// SendMessage (direct to the WindowProc, never through the queue), so it
// never reaches this filter — only real OS-queued input does.
//
// WM_QUIT (0x12) and everything else pass through untouched. Rewriting to
// WM_NULL (not dropping) keeps the engine's PeekMessage-drain loop happy:
// it still sees a returned message, dispatches a harmless no-op, and peeks
// again. The recorder's DispatchMessage hook ignores WM_NULL (not in
// WM_RECORD_CODES), so suppressed input simply vanishes from the engine's
// point of view.
function installInputSuppressionHook() {
    const u32 = Process.findModuleByName('user32.dll');
    if (!u32) { err('installInputSuppression', 'user32.dll not loaded'); return; }

    let suppressed = 0;
    const isReal = function (m) {
        return (m >= 0x200 && m <= 0x20a) ||   // mouse move / buttons / wheel
               (m >= 0x100 && m <= 0x108);     // key down/up / char / sys*
    };
    const attachOne = function (name) {
        const exp = u32.findExportByName(name);
        if (!exp) return false;
        Interceptor.attach(exp, {
            onEnter: function (args) { this.msgPtr = args[0]; },
            onLeave: function (retval) {
                if (!g_suppress_real_input) return;
                // retval 0 ⇒ no message retrieved (PeekMessage) / WM_QUIT
                // path (GetMessage returns 0 on WM_QUIT — leave it alone).
                if (retval.toInt32() === 0) return;
                const p = this.msgPtr;
                if (!p || p.isNull()) return;
                try {
                    const m = p.add(4).readU32();
                    if (isReal(m)) {
                        p.add(4).writeU32(0);   // → WM_NULL
                        suppressed++;
                        if ((suppressed % 200) === 0) {
                            send({kind: 'input_suppressed', count: suppressed,
                                  t_ms: nowMs(), frame: frameNo()});
                        }
                    }
                } catch (_) { /* best-effort */ }
            },
        });
        return true;
    };
    let n = 0;
    ['PeekMessageA', 'PeekMessageW', 'GetMessageA', 'GetMessageW']
        .forEach(function (nm) { if (attachOne(nm)) n++; });
    log('real-input suppression hook installed on ' + n +
        '/4 pump APIs (mouse 0x200-0x20a + keyboard 0x100-0x108 → WM_NULL)');
}

// ─── SGL call trace ────────────────────────────────────────────────────
// Persistent boot-diagnostic.  Hooks fn_sgl_load_dll.onLeave so that as
// soon as the engine has populated every slot in the 180-entry sgl_*
// function-pointer table at ADDR.sgl_table_base, we walk the EXE's
// .text for `ff 25 <slot_va>` (= `jmp [slot]`) thunks, cross-reference
// each match against the slot-VA table, and Interceptor.attach to the
// THUNK address (in Patrician3.exe's stable 6-byte jump stubs) — NOT
// to the DLL function the slot resolves to.
//
// Rationale (2026-05-24 control-run finding): attaching to 171 DLL-
// side fn pointers via Frida's inline trampolines corrupted the SGL
// DLL enough that boot-init failed.  EXE-side thunks are immune to
// that class of breakage because they're (a) 6-byte jump stubs with
// no overlapping prologues, (b) in code we control the lifetime of
// (Patrician3.exe), and (c) only ever invoked AFTER GetProcAddress
// populated the slot they jmp through — so we sidestep both the
// "short prologue" Frida rejections and the silent DLL state
// corruption.  Bonus: this.returnAddress on a thunk hook points at
// the ENGINE caller (not at internal DLL code), which is exactly the
// retaddr you want for correlating against Ghidra decompiles.
//
// Use case (2026-05-24 task #6 dig — see PROGRESS): "retail produces
// visible pixels, our drop-in produces an all-zero grab even though
// we mirror the per-frame draw bracket".  A sgl_call trace from
// retail boot-to-first-frame, diffed against our drop-in's known
// call sequence in src/main.c, makes the missing step visible.
//
// Cost: one Memory.scanSync over the EXE module for the 6-byte
// `ff 25 ?? ?? ?? ??` pattern, then one Interceptor.attach per
// matched thunk (typically ≤180).  onEnter is bounded by
// g_sgl_trace_until_frame (init RPC arg, default 30 ≈ first ~15
// main-loop iterations since the engine double-bumps frame_counter
// per loop) so per-frame draws don't drown the event stream.
//
// Message protocol:
//   {kind:'sgl_trace_ready', installed, thunk_slots, thunkless,
//                            null_slots, until_frame}
//   {kind:'sgl_call', name, slot_va, thunk_va, fn_addr,
//                     args:[hex×4], frame, t_ms, thread, retaddr}
let g_sgl_trace_enabled     = false;
let g_sgl_trace_until_frame = 30;
let g_sgl_trace_installed   = 0;
let g_sgl_trace_call_count  = 0;

// ─── D3D9 device trace ────────────────────────────────────────────────
// Hypothesis #1 from the 2026-05-24 sgl-trace post-init-silence puzzle:
// `<gamedir>/ddraw.dll` is a DDraw → D3D9 wrapper that, after the SGL
// DLL's init+cleanup chain (138 events fire in the first 175 ms then
// goes silent), takes over per-frame rendering directly on its own
// D3D9 device — bypassing the EXE-side sgl_* thunks entirely. BMPs
// still land in <gamedir>/grabs/ via sgl_GrabScreen, but the trace
// shows zero sgl_* calls after t=727ms.
//
// To validate: hook IDirect3DDevice9::Present (vtbl slot 17, byte
// offset 0x44) and IDirect3DDevice9::EndScene (slot 42, offset 0xA8).
// If these fire per-frame in the same window where sgl_* trace is
// silent, the wrapper's bypass is confirmed and we know where the
// real per-frame work happens.
//
// Plumbing mirrors installForceWindowedHooks() Layer 2: hook
// d3d9!Direct3DCreate9, on its onLeave walk vtable[0x40] =
// IDirect3D9::CreateDevice, hook that, and on its onLeave read
// *ppReturnedDeviceInterface (=args[6] deref) to get the device,
// then walk that device's vtable for Present/EndScene. If d3d9.dll
// isn't loaded yet, defer via a one-shot LoadLibrary* hook (same
// pattern as the L2 fallback).
//
// IDirect3DDevice9 vtable layout (d3d9.h order, ×4 for byte offset on x86):
//   slot 16  Reset        offset 0x40
//   slot 17  Present      offset 0x44   ← per-frame buffer flip
//   slot 41  BeginScene   offset 0xA4
//   slot 42  EndScene     offset 0xA8   ← per-frame draw bracket close
//
// Event throttling: bounded by g_d3d9_trace_until_frame the same way
// sgl_trace is. Per-frame Present + EndScene over a typical 100-frame
// boot window = 200 events max — well below pump-counter chatter.
//
// Message protocol:
//   {kind:'d3d9_trace_ready', present_addr, endscene_addr, mode:'patched'|'pending'}
//   {kind:'d3d9_call', method:'Present'|'EndScene', frame, t_ms,
//                      thread, retaddr, args:[hex×4]}
let g_d3d9_trace_enabled     = false;
let g_d3d9_trace_until_frame = 30;
let g_d3d9_trace_call_count  = 0;
let g_d3d9_device_patched    = false;

// ─── SGL init trace (ddraw_Dll.dll's sgl_InitHardware + probe gate) ──
// Diagnostic for the next layer of the all-zero-grab puzzle. Under retail
// sgl_InitHardware fires its DirectDrawEnumerate probe at fcn.05002eb0.
// Under our drop-in sgl_InitHardware returns 1 (success) but the probe
// never runs. The most likely reason is the early-exit gate at
// `if ([sgl_dll_base + 0x80f00] != 0) return 1;` (see r2 analysis of
// fcn.05019d50 in `vendor/original/ddraw_Dll.dll`).
//
// This trace hooks:
//   * `ddraw_Dll.dll!sgl_InitHardware` entry + exit. On entry, reads the
//     [base+0x80f00] gate flag — if non-zero, that's our smoking gun.
//   * `ddraw_Dll.dll!fcn.05002eb0` (RVA 0x2eb0) entry. If this fires the
//     engine reached the probe; if not, sgl_InitHardware early-exited.
//
// Message protocol:
//   {kind:'sgl_init_trace_ready', mode:'attached'|'pending'|'absent',
//                                 path, base}
//   {kind:'sgl_init_call', method:'sgl_InitHardware'|'probe'|'sgl_InitHardware_ret',
//                          flag_value (entry only), retval (ret only),
//                          retaddr, backtrace, t_ms, thread}
let g_sgl_init_trace_enabled = false;
let g_sgl_init_trace_attached = false;
const SGL_DLL_NAME    = 'ddraw_Dll.dll';
const SGL_FLAG_RVA    = 0x80f00;   // [sgl_dll_base + 0x80f00] gate flag
const SGL_PROBE_RVA   = 0x2eb0;    // fcn.05002eb0 — DirectDrawEnumerate probe
// Other identified callers of the probe (from r2 xref analysis of
// ddraw_Dll.dll). All three eventually call fcn.05002eb0; tracing entry
// on all of them tells us which path the engine actually walks.
const SGL_PROBE_CALLER_RVAS = {
    'sgl_InitHardware_vid_RVA': 0x19ca0,  // standalone export, same body as InitHardware
    'probe_wrapper_RVA':        0x19c80,  // internal helper — just calls probe + checks result
};

// ─── DDRAW.dll entry-point trace ──────────────────────────────────────
// Diagnostic for the all-zero-grab puzzle: under retail, the wrapper
// `<gamedir>/ddraw.dll` autonomously drives per-frame render via
// EndScene at DDRAW.dll+0x42963 (see the 2026-05-24 backtrace session).
// Under our drop-in, d3d9.dll is loaded (the cwd-fallback fix) but
// d3d9!Direct3DCreate9 is never called — the wrapper's render-driver
// path never engages.
//
// Hypothesis: the wrapper exposes its DDraw API surface (DirectDrawCreate
// / DirectDrawCreateEx / etc) and waits for the engine to call into it,
// then internally creates its D3D9 device. If our drop-in fails to make
// the right DDraw call, the wrapper sits dormant.
//
// To diagnose: hook every well-known DDRAW.dll export. Run drop-in and
// retail back-to-back, diff which exports fire. If retail calls e.g.
// DirectDrawCreateEx but drop-in doesn't, we know what to mirror.
//
// Exports we attach when present (the standard DDraw API surface):
//   DirectDrawCreate, DirectDrawCreateEx, DirectDrawCreateClipper,
//   DirectDrawEnumerateA/W, DirectDrawEnumerateExA/W,
//   DllGetClassObject, DllCanUnloadNow, DllRegisterServer
//
// We also emit a one-shot `ddraw_trace_ready` event with the full
// export inventory so we can see what's exported even if nothing is
// called (the wrapper might add private exports beyond the standard
// DDraw API).
//
// Message protocol:
//   {kind:'ddraw_trace_ready', mode:'attached'|'pending'|'absent',
//                              path, base, size, exports:[{name,addr}],
//                              attached:[name,...]}
//   {kind:'ddraw_call', method, args:[hex×4], frame, t_ms, thread,
//                       retaddr, backtrace}
let g_ddraw_trace_enabled     = false;
let g_ddraw_trace_until_frame = 30;
let g_ddraw_trace_call_count  = 0;
let g_ddraw_trace_attached    = false;

// Names we eagerly hook if exported. Anything else gets listed in
// the inventory event but not auto-attached (avoids overhead on
// hundreds of unknown exports).
const DDRAW_TRACED_EXPORTS = [
    'DirectDrawCreate',
    'DirectDrawCreateEx',
    'DirectDrawCreateClipper',
    'DirectDrawEnumerateA',
    'DirectDrawEnumerateW',
    'DirectDrawEnumerateExA',
    'DirectDrawEnumerateExW',
    'DllGetClassObject',
    'DllCanUnloadNow',
    'DllRegisterServer',
    'DllUnregisterServer',
    'GetSurfaceFromDC',
];

function installSglCallTrace() {
    Interceptor.attach(rva(ADDR.fn_sgl_load_dll), {
        onLeave: function (retval) {
            if (g_sgl_trace_installed) return;  // one-shot install
            installSglTraceProbes();
            installSglDllExportProbes();
        },
    });
    log('sgl_trace: arming on fn_sgl_load_dll @ ' +
        rva(ADDR.fn_sgl_load_dll) + ' onLeave; will scan EXE for `jmp ' +
        '[slot]` thunks once the engine populates the slot table');
}

// The menu's per-frame render (and the gold hover overlay's fade) calls into
// the SGL DLL via the C2DAnimation path, NOT the engine's `jmp [slot]` import
// thunks — so installSglTraceProbes() (which hooks those thunks) sees only
// init/cleanup. To capture the gold draw's per-frame alpha we hook the DLL
// EXPORTS directly (catches every caller, engine-thunk or DLL-internal).
// sgl_SetConstantColor(argb) carries the fade alpha in the high byte;
// sgl_DrawBitmapRect(sx,sy,dx,dy,w,h) dst identifies which menu item.
// Emitted as kind:'sgl_call' with name 'EXPORT_*' → sgl_trace.jsonl.
function installSglDllExportProbes() {
    const sgl = Process.findModuleByName(SGL_DLL_NAME);
    if (!sgl) { err('sgl_export', SGL_DLL_NAME + ' not loaded at probe time'); return; }
    const want = ['sgl_SetConstantColor', 'sgl_DrawBitmapRect', 'sgl_SetRenderSource'];
    let n = 0;
    want.forEach(function (name) {
        const exp = sgl.findExportByName(name);
        if (!exp) { log('sgl_export: ' + name + ' export NOT found'); return; }
        const capName = name;
        Interceptor.attach(exp, {
            onEnter: function (args) {
                if (g_manual_frame_counter > g_sgl_trace_until_frame) return;
                let a = [];
                for (let i = 0; i < 6; i++) {
                    try { a.push(args[i].toString()); } catch (_) { a.push(''); }
                }
                send({kind: 'sgl_call', name: 'EXPORT_' + capName,
                      slot_va: '', thunk_va: '', fn_addr: exp.toString(),
                      args: a, frame: g_manual_frame_counter,
                      t_ms: nowMs(), thread: Process.getCurrentThreadId(),
                      retaddr: this.returnAddress.toString()});
            },
        });
        n++;
    });
    log('sgl_export: hooked ' + n + '/' + want.length +
        ' DLL exports (until frame ' + g_sgl_trace_until_frame + ')');

    // 565-investigation: log the (path, mode) of every texture load so we can
    // see the mode flag the engine passes (port passes 7 for tiles / 0 for
    // chrome; the &0x10040 bit in FUN_05013350 picks AIM native vs convert).
    ['sgl_LoadMemoryTexture', 'sgl_LoadTexture', 'sgl_LoadTextureFromMem'].forEach(function (name) {
        const exp = sgl.findExportByName(name);
        if (!exp) { log('texload: ' + name + ' NOT found'); return; }
        Interceptor.attach(exp, {
            onEnter: function (args) {
                if (g_manual_frame_counter > g_sgl_trace_until_frame) return;
                let path = '?';
                try { path = args[0].readAnsiString(); } catch (_) {
                    try { path = args[0].toString(); } catch (_) {}
                }
                let m1 = '', m2 = '';
                try { m1 = args[1].toString(); } catch (_) {}
                try { m2 = args[2].toString(); } catch (_) {}
                send({kind: 'log', msg: 'TEXLOAD ' + name + ' path=' + path +
                      ' arg1=' + m1 + ' arg2=' + m2 +
                      ' frame=' + g_manual_frame_counter});
            },
        });
    });
}

function installSglTraceProbes() {
    const tableBase = rva(ADDR.sgl_table_base);

    // Build slotVa(as uint32) → {name, slotPtr} for the 180-entry table.
    // Record layout (see tools/analyze/dump_sgl_table.py):
    //   offset  0..3:  uint32 slot_va — writable .data slot for the
    //                  resolved DLL fn pointer.  Value here is a
    //                  Ghidra-form VA; on this binary (MSVC 6, no
    //                  /DYNAMICBASE) the OS loads at the preferred
    //                  base so file-time VA == runtime address.
    //   offset  4..67: char name[64] — GetProcAddress symbol.
    const slotMap = new Map();
    let nullSlots = 0;
    for (let i = 0; i < 180; i++) {
        const rec     = tableBase.add(i * 68);
        const slotPtr = rec.readPointer();
        const name    = rec.add(4).readAnsiString(64) || ('slot_' + i);
        if (slotPtr.isNull()) { nullSlots++; continue; }
        slotMap.set(slotPtr.toUInt32() >>> 0, {name: name, slotPtr: slotPtr});
    }

    // Single-pass linear scan of the EXE module for `jmp [imm32]`
    // (ff 25 i32).  Each match's i32 target tells us which slot the
    // thunk dispatches to; if that slot is in our SGL table, the thunk
    // is the engine's call gate for that sgl_* and we attach there.
    // ff 15 (call [imm32]) is possible too in principle but unused on
    // this binary — the engine always tail-jumps via the 6-byte ff-25
    // thunks (verified vs the decompile: FUN_004bb240/570/780/... are
    // all 6-byte stubs).
    //
    // Why a hand-rolled scan instead of Memory.scanSync('ff 25 ?? ...'):
    // Frida 17.5.1's pattern parser rejected the wildcarded form with
    // "invalid match pattern" at runtime.  Reading the whole module as
    // a Uint8Array and scanning in JS is ~0.5MB of work per agent boot
    // (one-shot), so the simplicity wins.
    const mod = Process.findModuleByName(MODULE_NAME);
    if (!mod) {
        err('sgl_trace.module', 'MODULE_NAME=' + MODULE_NAME + ' not loaded');
        return;
    }
    let modBytes;
    try {
        modBytes = new Uint8Array(mod.base.readByteArray(mod.size));
    } catch (e) {
        err('sgl_trace.read_module', e.message);
        return;
    }

    let installed = 0;
    const thunkSlots = new Set();
    for (let off = 0; off + 6 <= modBytes.length; off++) {
        if (modBytes[off] !== 0xff || modBytes[off + 1] !== 0x25) continue;
        const target = (modBytes[off + 2]
                     | (modBytes[off + 3] << 8)
                     | (modBytes[off + 4] << 16)
                     | (modBytes[off + 5] << 24)) >>> 0;
        const entry = slotMap.get(target);
        if (!entry) continue;  // jmp [non-SGL-slot], skip
        const thunkAddr = mod.base.add(off);
        try {
            const capturedName    = entry.name;
            const capturedSlotPtr = entry.slotPtr;
            const capturedThunkVa = thunkAddr;
            Interceptor.attach(thunkAddr, {
                onEnter: function (args) {
                    if (g_manual_frame_counter > g_sgl_trace_until_frame) {
                        return;
                    }
                    // 4 args, __cdecl: meaningful only if callee takes
                    // that many; emit raw hex, consumer interprets per
                    // signature.
                    let a0 = '', a1 = '', a2 = '', a3 = '';
                    try { a0 = args[0].toString(); } catch (_) {}
                    try { a1 = args[1].toString(); } catch (_) {}
                    try { a2 = args[2].toString(); } catch (_) {}
                    try { a3 = args[3].toString(); } catch (_) {}
                    // Read the slot's current target lazily — it's
                    // (almost always) a stable DLL fn pointer set once
                    // by fn_sgl_load_dll, but reading per-call lets us
                    // catch any post-init re-resolve.
                    let fnAddr = '';
                    try { fnAddr = capturedSlotPtr.readPointer().toString(); }
                    catch (_) {}
                    g_sgl_trace_call_count++;
                    send({kind:     'sgl_call',
                          name:     capturedName,
                          slot_va:  capturedSlotPtr.toString(),
                          thunk_va: capturedThunkVa.toString(),
                          fn_addr:  fnAddr,
                          args:     [a0, a1, a2, a3],
                          frame:    g_manual_frame_counter,
                          t_ms:     nowMs(),
                          thread:   Process.getCurrentThreadId(),
                          retaddr:  this.returnAddress.toString()});
                },
            });
            installed++;
            thunkSlots.add(target);
            off += 5;  // skip the rest of this 6-byte thunk
        } catch (e) {
            err('sgl_trace.attach',
                entry.name + ' thunk @ ' + thunkAddr + ': ' + e.message);
        }
    }
    g_sgl_trace_installed = installed;
    const thunkless = (180 - nullSlots) - thunkSlots.size;
    send({kind:        'sgl_trace_ready',
          installed:   installed,
          thunk_slots: thunkSlots.size,
          thunkless:   thunkless,
          null_slots:  nullSlots,
          until_frame: g_sgl_trace_until_frame});
    log('sgl_trace: ' + installed + ' thunk(s) attached covering ' +
        thunkSlots.size + '/180 slots (thunkless=' + thunkless +
        ', null=' + nullSlots + '); tracing until ' +
        'manual_frame_counter > ' + g_sgl_trace_until_frame);
}

// ─── AIM decode trace (565 investigation) ────────────────────────────────
// Hook AIM.dll's decoders and dump the AIM_IMAGE / AIM_GFXDEF struct so we can
// see the decoded pixel-format/depth for each texture, in retail vs port. AIM
// is pulled in as a static import of ddraw_Dll.dll, which the engine loads via
// LoadLibrary — so install as soon as AIM.dll appears (LoadLibrary* fallback),
// independent of EXE VAs (works for both retail and the drop-in). The decoder
// fires at boot during the texture preload, before the EXE-VA sgl-trace hooks.
let g_aim_trace_installed = false;
let g_aim_call_count = 0;
function installAimDecodeTrace() {
    if (g_aim_trace_installed) return true;
    const aim = Process.findModuleByName('AIM.dll');
    if (!aim) return false;
    const dump = function (label, p) {
        if (p.isNull()) return label + '=null';
        let ws = [];
        for (let i = 0; i < 12; i++) {
            try { ws.push('0x' + p.add(i * 4).readU32().toString(16)); }
            catch (_) { ws.push('?'); }
        }
        return label + '[' + ws.join(' ') + ']';
    };
    const hook = function (name, isConvertRaw, isGetFmt) {
        const exp = aim.findExportByName(name);
        if (!exp) { log('aim_trace: ' + name + ' NOT found'); return; }
        Interceptor.attach(exp, {
            onEnter: function (args) { this.s = args[0]; },
            onLeave: function (retval) {
                if (g_aim_call_count > 200) return;
                g_aim_call_count++;
                // For CONVERT_RAW the struct is fully decoded on entry; for
                // GETFILEFORMAT it is filled on the way out. Dump on leave
                // either way (struct persists).
                send({kind: 'log', msg: 'AIM ' + name + ' rc=' + retval +
                      ' ' + dump('img', this.s)});
            },
        });
        log('aim_trace: hooked ' + name + ' @ ' + exp);
    };
    hook('?AIM_CONVERT_RAW@@YAHPAUAIM_IMAGE@@@Z', true, false);
    hook('?AIM_GETFILEFORMAT_FROMMEM@@YAHPAUAIM_GFXDEF@@PBDPAEJ@Z', false, true);
    hook('?AIM_CONVERT_MEMFILE@@YAHPAUAIM_IMAGE@@PBDPAEJ@Z', true, false);
    g_aim_trace_installed = true;
    log('aim_trace: installed on AIM.dll @ ' + aim.base);
    return true;
}
function armAimDecodeTrace() {
    if (installAimDecodeTrace()) return;
    const k32 = Process.findModuleByName('kernel32.dll');
    if (!k32) { err('armAimDecodeTrace', 'kernel32 not loaded'); return; }
    const arm = function (nm, wide) {
        const exp = k32.findExportByName(nm);
        if (!exp) return;
        Interceptor.attach(exp, {
            onLeave: function () { installAimDecodeTrace(); },
        });
    };
    arm('LoadLibraryA', false); arm('LoadLibraryW', true);
    arm('LoadLibraryExA', false); arm('LoadLibraryExW', true);
    log('aim_trace: AIM.dll not loaded yet; armed LoadLibrary* watch');
}

function installD3D9PresentTrace() {
    // Attach onEnter of one of the per-frame device methods (Present /
    // EndScene). Both fire once per rendered frame in the wrapper-rendered
    // path. capturedMethod is closed-over so the event has its label.
    function attachDeviceMethod(methodAddr, methodName) {
        try {
            Interceptor.attach(methodAddr, {
                onEnter: function (args) {
                    if (g_manual_frame_counter > g_d3d9_trace_until_frame) {
                        return;
                    }
                    let a0 = '', a1 = '', a2 = '', a3 = '';
                    try { a0 = args[0].toString(); } catch (_) {}
                    try { a1 = args[1].toString(); } catch (_) {}
                    try { a2 = args[2].toString(); } catch (_) {}
                    try { a3 = args[3].toString(); } catch (_) {}
                    // For UpdateSurface(this, srcSurf, srcRect, dstSurf): query
                    // the source (SGL composite) surface's D3D9 format via
                    // IDirect3DSurface9::GetDesc (vtable[12]). Definitive read
                    // of the composite-surface bit depth. (565 investigation)
                    if (methodName === 'UpdateSurface') {
                        // One-shot SGL surface-format dump (works in the port,
                        // whose frame counter never advances for the gated
                        // frame-tick probe).
                        if (!g_sgl_fmt_probed) {
                            g_sgl_fmt_probed = true;
                            try {
                                const dll = Process.findModuleByName('ddraw_Dll.dll');
                                if (dll) {
                                    const surf = function (lbl, p) {
                                        if (p.isNull()) return lbl + '=null';
                                        return lbl + '[w=' + p.add(0x20).readU16() +
                                            ' h=' + p.add(0x22).readU16() +
                                            ' bpp=' + p.add(0x24).readU8() +
                                            ' fmt=' + p.add(0x25).readU8() +
                                            ' str=' + p.add(0x28).readU32() + ']';
                                    };
                                    const screen = dll.base.add(0x80b3c).readPointer();
                                    send({kind: 'log', msg: 'SGLFMT: screen=' + screen +
                                        ' bpp=' + screen.add(0x60).readU32() + ' ' +
                                        screen.add(0x58).readU32() + 'x' + screen.add(0x5c).readU32() +
                                        ' | ' + surf('back_buffer', screen.add(0x6c).readPointer()) +
                                        ' | ' + surf('secondary', dll.base.add(0x80b38).readPointer()) +
                                        ' | ' + surf('active_dest', dll.base.add(0x6e984).readPointer()) +
                                        ' | ' + surf('active_src', dll.base.add(0x6e980).readPointer())});
                                }
                            } catch (e) { err('sglfmt_updsurf', e.message); }
                        }
                        try {
                            const srcSurf = args[1];
                            const dstSurf = args[3];
                            const descFor = function (s) {
                                if (s.isNull()) return 'null';
                                const vt = s.readPointer();
                                const getDesc = new NativeFunction(
                                    vt.add(12 * 4).readPointer(),
                                    'int32', ['pointer', 'pointer']);
                                const d = Memory.alloc(64);
                                getDesc(s, d);
                                return 'fmt=' + d.readU32() +
                                       ' ' + d.add(0x18).readU32() +
                                       'x' + d.add(0x1c).readU32();
                            };
                            // LockRect the source (composite) surface and
                            // sample its pixels for the R&7/G&3/B&7 565
                            // signature — tells us whether retail's composite
                            // holds true 888 or 565 values.
                            let sig = 'n/a';
                            try {
                                if (!srcSurf.isNull()) {
                                    const vt = srcSurf.readPointer();
                                    const lockRect = new NativeFunction(
                                        vt.add(13 * 4).readPointer(), 'int32',
                                        ['pointer', 'pointer', 'pointer', 'uint32']);
                                    const unlockRect = new NativeFunction(
                                        vt.add(14 * 4).readPointer(), 'int32', ['pointer']);
                                    const getDesc2 = new NativeFunction(
                                        vt.add(12 * 4).readPointer(), 'int32',
                                        ['pointer', 'pointer']);
                                    const dd = Memory.alloc(64); getDesc2(srcSurf, dd);
                                    const w = dd.add(0x18).readU32(), h = dd.add(0x1c).readU32();
                                    const lr = Memory.alloc(8);
                                    if (lockRect(srcSurf, lr, NULL, 0x10) === 0) {
                                        const pitch = lr.readS32();
                                        const bits = lr.add(4).readPointer();
                                        let hits = 0, n = 0;
                                        for (let y = 0; y < h; y += 11)
                                            for (let x = 0; x < w; x += 11) {
                                                const p = bits.add(y * pitch + x * 4);
                                                const b = p.readU8(), g = p.add(1).readU8(), r = p.add(2).readU8();
                                                n++;
                                                if ((r & 7) === 0 && (g & 3) === 0 && (b & 7) === 0) hits++;
                                            }
                                        unlockRect(srcSurf);
                                        sig = hits + '/' + n;
                                    }
                                }
                            } catch (e) { sig = 'err:' + e.message; }
                            send({kind: 'log', msg:
                                'UPDSURF: src[' + descFor(srcSurf) + '] -> dst[' +
                                descFor(dstSurf) + '] 565sig=' + sig});
                        } catch (e) { err('updsurf_desc', e.message); }
                    }
                    g_d3d9_trace_call_count++;
                    // Top of stack only first 3 calls per method per frame —
                    // backtrace is expensive and we mostly want the unique
                    // call chains, not every frame's repeat.
                    let bt = null;
                    if (g_d3d9_trace_call_count <= 12) {
                        try {
                            bt = Thread.backtrace(this.context,
                                                  Backtracer.ACCURATE)
                                .slice(0, 8)
                                .map(function (a) { return a.toString(); });
                        } catch (_) { /* not always available */ }
                    }
                    send({kind:    'd3d9_call',
                          method:  methodName,
                          args:    [a0, a1, a2, a3],
                          frame:   g_manual_frame_counter,
                          t_ms:    nowMs(),
                          thread:  Process.getCurrentThreadId(),
                          retaddr: this.returnAddress.toString(),
                          backtrace: bt});
                },
            });
            return true;
        } catch (e) {
            err('d3d9_trace.attach', methodName + ' @ ' +
                methodAddr + ': ' + e.message);
            return false;
        }
    }

    function patchDeviceVtable(devicePtr) {
        if (g_d3d9_device_patched) return;
        if (devicePtr.isNull()) return;
        try {
            const vtable = devicePtr.readPointer();
            // IDirect3DDevice9 vtable slots (offset = slot * 4):
            //   3   TestCooperativeLevel       (0x0c) — lost-device check
            //   16  Reset                      (0x40) — device recover
            //   17  Present                    (0x44) — per-frame flip
            //   41  BeginScene                 (0xa4) — per-frame open
            //   42  EndScene                   (0xa8) — per-frame close
            //   43  Clear                      (0xac) — per-frame clear
            //   81  DrawPrimitive              (0x144) — draw
            //   82  DrawIndexedPrimitive       (0x148) — draw
            const TARGETS = [
                [0x0c,  'TestCooperativeLevel'],
                [0x40,  'Reset'],
                [0x44,  'Present'],
                [0x78,  'UpdateSurface'],
                [0x88,  'StretchRect'],
                [0x8c,  'ColorFill'],
                [0xa4,  'BeginScene'],
                [0xa8,  'EndScene'],
                [0xac,  'Clear'],
                [0x104, 'SetTexture'],
                [0x144, 'DrawPrimitive'],
                [0x148, 'DrawIndexedPrimitive'],
                [0x14c, 'DrawPrimitiveUP'],
                [0x150, 'DrawIndexedPrimitiveUP'],
            ];
            const addrs = {};
            let attached = 0;
            for (const [off, name] of TARGETS) {
                const addr = vtable.add(off).readPointer();
                addrs[name] = addr.toString();
                if (attachDeviceMethod(addr, name)) attached++;
            }
            g_d3d9_device_patched = true;
            send({kind:           'd3d9_trace_ready',
                  present_addr:   addrs['Present'],
                  endscene_addr:  addrs['EndScene'],
                  addrs:          addrs,
                  mode:           'patched',
                  attached:       attached,
                  until_frame:    g_d3d9_trace_until_frame});
            log('d3d9_trace: device vtable patched — ' + attached +
                '/' + TARGETS.length + ' methods (EndScene @ ' +
                addrs['EndScene'] + ', Present @ ' + addrs['Present'] +
                ', until_frame=' + g_d3d9_trace_until_frame + ')');
        } catch (e) {
            err('d3d9_trace.patchDeviceVtable', e.message);
        }
    }

    function attachCreateDeviceAt(createDevice) {
        Interceptor.attach(createDevice, {
            onEnter: function (args) {
                // Stash ppReturnedDeviceInterface for onLeave.
                this.ppDevice = args[6];
            },
            onLeave: function (_ret) {
                if (g_d3d9_device_patched) return;
                if (!this.ppDevice || this.ppDevice.isNull()) return;
                try {
                    const devicePtr = this.ppDevice.readPointer();
                    patchDeviceVtable(devicePtr);
                } catch (e) {
                    err('d3d9_trace.CreateDevice.onLeave', e.message);
                }
            },
        });
        log('d3d9_trace: IDirect3D9::CreateDevice attached @ ' +
            createDevice + ' (waiting for first call)');
    }

    function armCreateDeviceWatch() {
        // The wrapper loads d3d9.dll via a path that bypasses our
        // kernel32 LoadLibrary watch (delay-load helper / COM /
        // LdrLoadDll). Force-load d3d9.dll ourselves so we can resolve
        // Direct3DCreate9 + the IDirect3D9 vtable directly.
        let d3d9 = Process.findModuleByName('d3d9.dll');
        if (!d3d9) {
            try { d3d9 = Module.load('d3d9.dll'); }
            catch (_) { return false; }
        }
        const dc9 = d3d9.findExportByName('Direct3DCreate9');
        if (!dc9) {
            err('d3d9_trace.armCreateDeviceWatch',
                'd3d9!Direct3DCreate9 not exported');
            return true;
        }

        // Self-create an IDirect3D9 to read the (process-global) vtable
        // and patch CreateDevice directly. Wrapper's later IDirect3D9
        // instance shares the same vtable, so its CreateDevice call
        // hits our hook even if we miss the wrapper's Direct3DCreate9
        // (which happens with the wrapper's bypass loader).
        let cdAttached = false;
        try {
            const dc9Fn = new NativeFunction(
                dc9, 'pointer', ['uint32'], 'stdcall');
            const iface = dc9Fn(32); // D3D_SDK_VERSION = 32
            if (!iface.isNull()) {
                const vtable = iface.readPointer();
                const createDevice = vtable.add(0x40).readPointer();
                attachCreateDeviceAt(createDevice);
                cdAttached = true;
                // Release our reference (IUnknown::Release is slot 2,
                // offset 8). stdcall, takes `this`, returns the new
                // refcount.
                try {
                    const releaseAddr = vtable.add(8).readPointer();
                    const release = new NativeFunction(
                        releaseAddr, 'uint32', ['pointer'], 'stdcall');
                    release(iface);
                } catch (_) {}
            } else {
                err('d3d9_trace.armCreateDeviceWatch',
                    'Direct3DCreate9 self-call returned NULL');
            }
        } catch (e) {
            err('d3d9_trace.armCreateDeviceWatch', e.message);
        }

        // Fallback: if the self-call path failed, fall back to watching
        // the wrapper's own Direct3DCreate9 onLeave (the original
        // approach — works on retail where d3d9.dll is statically
        // loaded, fragile against bypass loaders).
        if (!cdAttached) {
            let hookedFallback = false;
            Interceptor.attach(dc9, {
                onLeave: function (retval) {
                    if (hookedFallback) return;
                    if (retval.isNull()) return;
                    try {
                        const vtable = retval.readPointer();
                        const cd = vtable.add(0x40).readPointer();
                        attachCreateDeviceAt(cd);
                        hookedFallback = true;
                    } catch (_) {}
                },
            });
        }
        log('d3d9_trace: Direct3DCreate9 hook armed @ ' + dc9);
        return true;
    }

    if (!armCreateDeviceWatch()) {
        const k32 = Process.findModuleByName('kernel32.dll');
        if (!k32) {
            err('installD3D9PresentTrace',
                'kernel32.dll not loaded — cannot wait for d3d9');
            return;
        }
        let armed = false;
        const arm = function (name, isWide) {
            const exp = k32.findExportByName(name);
            if (!exp) return;
            Interceptor.attach(exp, {
                onEnter: function (args) {
                    this.lib = isWide ? args[0].readUtf16String()
                                      : args[0].readCString();
                },
                onLeave: function () {
                    if (armed) return;
                    if (!this.lib) return;
                    if (!/d3d9\.dll/i.test(this.lib)) return;
                    if (armCreateDeviceWatch()) armed = true;
                },
            });
        };
        arm('LoadLibraryA',   false);
        arm('LoadLibraryW',   true);
        arm('LoadLibraryExA', false);
        arm('LoadLibraryExW', true);
        send({kind:        'd3d9_trace_ready',
              mode:        'pending',
              until_frame: g_d3d9_trace_until_frame});
        log('d3d9_trace: d3d9.dll not loaded yet; armed LoadLibrary* watch');
    }
}

function installDdrawTrace() {
    function attachExport(name, addr) {
        try {
            Interceptor.attach(addr, {
                onEnter: function (args) {
                    if (g_manual_frame_counter > g_ddraw_trace_until_frame) {
                        return;
                    }
                    let a0 = '', a1 = '', a2 = '', a3 = '';
                    try { a0 = args[0].toString(); } catch (_) {}
                    try { a1 = args[1].toString(); } catch (_) {}
                    try { a2 = args[2].toString(); } catch (_) {}
                    try { a3 = args[3].toString(); } catch (_) {}
                    g_ddraw_trace_call_count++;
                    let bt = null;
                    if (g_ddraw_trace_call_count <= 12) {
                        try {
                            bt = Thread.backtrace(this.context,
                                                  Backtracer.ACCURATE)
                                .slice(0, 8)
                                .map(function (a) { return a.toString(); });
                        } catch (_) { /* not always available */ }
                    }
                    send({kind:      'ddraw_call',
                          method:    name,
                          args:      [a0, a1, a2, a3],
                          frame:     g_manual_frame_counter,
                          t_ms:      nowMs(),
                          thread:    Process.getCurrentThreadId(),
                          retaddr:   this.returnAddress.toString(),
                          backtrace: bt});
                },
            });
            return true;
        } catch (e) {
            err('ddraw_trace.attach', name + ' @ ' + addr + ': ' + e.message);
            return false;
        }
    }

    function doAttach() {
        if (g_ddraw_trace_attached) return true;
        const ddraw = Process.findModuleByName('ddraw.dll');
        if (!ddraw) return false;

        // Inventory: every export, for the ready event. Catches private
        // exports we'd never know to look for.
        let expList = [];
        try {
            expList = ddraw.enumerateExports().map(function (e) {
                return {name: e.name, addr: e.address.toString()};
            });
        } catch (e) {
            err('ddraw_trace.enumerateExports', e.message);
        }

        // Eagerly attach to the known DDraw API surface.
        const attached = [];
        for (let i = 0; i < DDRAW_TRACED_EXPORTS.length; i++) {
            const name = DDRAW_TRACED_EXPORTS[i];
            const exp  = ddraw.findExportByName(name);
            if (!exp) continue;
            if (attachExport(name, exp)) attached.push(name);
        }
        g_ddraw_trace_attached = true;
        send({kind:     'ddraw_trace_ready',
              mode:     'attached',
              path:     ddraw.path,
              base:     ddraw.base.toString(),
              size:     ddraw.size,
              exports:  expList,
              attached: attached,
              until_frame: g_ddraw_trace_until_frame});
        log('ddraw_trace: ' + attached.length + ' export(s) hooked on ' +
            ddraw.path + ' (base=' + ddraw.base + ', size=' + ddraw.size +
            ', total_exports=' + expList.length +
            ', until_frame=' + g_ddraw_trace_until_frame + ')');
        return true;
    }

    if (doAttach()) return;

    // Defer: ddraw.dll not loaded yet. Watch LoadLibrary*.
    const k32 = Process.findModuleByName('kernel32.dll');
    if (!k32) {
        err('installDdrawTrace',
            'kernel32.dll not loaded — cannot wait for ddraw');
        return;
    }
    let armed = false;
    // Fire on EVERY LoadLibrary* completion and just re-check the module
    // list. Gating on the lib name is a trap: DDRAW.dll can load as a
    // static dependency of ddraw_Dll.dll (the SGL renderer) and the
    // recursive resolution doesn't surface through LoadLibrary*, so a
    // name-gated watcher never fires. Cheap re-poll is reliable.
    const arm = function (name) {
        const exp = k32.findExportByName(name);
        if (!exp) return;
        Interceptor.attach(exp, {
            onLeave: function () {
                if (armed) return;
                if (doAttach()) armed = true;
            },
        });
    };
    arm('LoadLibraryA');
    arm('LoadLibraryW');
    arm('LoadLibraryExA');
    arm('LoadLibraryExW');
    send({kind:        'ddraw_trace_ready',
          mode:        'pending',
          until_frame: g_ddraw_trace_until_frame});
    log('ddraw_trace: ddraw.dll not loaded yet; armed LoadLibrary* watch');
}

function installSglInitTrace() {
    function backtrace(ctx) {
        try {
            return Thread.backtrace(ctx, Backtracer.ACCURATE)
                .slice(0, 10)
                .map(function (a) { return a.toString(); });
        } catch (_) { return null; }
    }

    function doAttach() {
        if (g_sgl_init_trace_attached) return true;
        const sgl = Process.findModuleByName(SGL_DLL_NAME);
        if (!sgl) return false;

        const flagAddr   = sgl.base.add(SGL_FLAG_RVA);
        const probeAddr  = sgl.base.add(SGL_PROBE_RVA);
        const initHwExp  = sgl.findExportByName('sgl_InitHardware');

        if (!initHwExp) {
            err('sgl_init_trace', 'sgl_InitHardware export not found in ' +
                sgl.path);
            send({kind: 'sgl_init_trace_ready', mode: 'absent',
                  path: sgl.path, base: sgl.base.toString()});
            return true;  // give up; one-shot
        }

        Interceptor.attach(initHwExp, {
            onEnter: function (args) {
                let flagVal = '(unreadable)';
                try { flagVal = '0x' + flagAddr.readU32().toString(16); }
                catch (_) {}
                send({kind:        'sgl_init_call',
                      method:      'sgl_InitHardware',
                      flag_value:  flagVal,
                      retaddr:     this.returnAddress.toString(),
                      backtrace:   backtrace(this.context),
                      t_ms:        nowMs(),
                      thread:      Process.getCurrentThreadId()});
            },
            onLeave: function (retval) {
                let flagVal = '(unreadable)';
                try { flagVal = '0x' + flagAddr.readU32().toString(16); }
                catch (_) {}
                send({kind:        'sgl_init_call',
                      method:      'sgl_InitHardware_ret',
                      flag_value:  flagVal,
                      retval:      retval.toString(),
                      t_ms:        nowMs(),
                      thread:      Process.getCurrentThreadId()});
            },
        });

        // sgl_InitScreen(HWND hwnd, int windowed, uint32_t flags,
        //                int *width_height) — the bridge between SGL
        // hardware init and the wrapper actually creating its D3D9
        // device. Args are what most likely differ between retail and
        // drop-in. On exit we also dump *width_height (4 bytes at args[3])
        // since the engine sometimes writes back computed dimensions.
        const initScreenExp = sgl.findExportByName('sgl_InitScreen');
        log('sgl_init_trace: sgl_InitScreen export = ' +
            (initScreenExp ? initScreenExp.toString() : '(NOT FOUND)'));

        // Diagnostic: also hook the EXE-side thunk at 0x4bb590 (RETAIL
        // ONLY — drop-in's openmare.exe layout doesn't have this thunk).
        // On retail, the DLL-side hook on sgl_InitScreen at +0x19df0
        // mysteriously doesn't fire (Frida quirk?), but this thunk hook
        // does — it's our actual signal source for retail's
        // back_buffer probe.
        if (g_is_retail_target) try {
            const exeBase = rva(0x4bb590);
            Interceptor.attach(exeBase, {
                onEnter: function (args) {
                    send({kind: 'sgl_init_call', method: 'InitScreen_exe_thunk',
                          args: [args[0].toString(), args[1].toString(),
                                 args[2].toString(), args[3].toString()],
                          retaddr: this.returnAddress.toString(),
                          t_ms: nowMs(),
                          thread: Process.getCurrentThreadId()});
                },
                onLeave: function (retval) {
                    // Read back_buffer state AFTER the call returns.
                    const probe = {};
                    try {
                        const sglMod = Process.findModuleByName(SGL_DLL_NAME);
                        if (sglMod) {
                            const screen = sglMod.base.add(0x80b3c).readPointer();
                            probe.screen = screen.toString();
                            probe.dds_primary  = sglMod.base.add(0x889ac).readPointer().toString();
                            probe.dds_backbuf  = sglMod.base.add(0x889b0).readPointer().toString();
                            probe.dds_zbuf     = sglMod.base.add(0x889b4).readPointer().toString();
                            probe.dds_alias    = sglMod.base.add(0x889b8).readPointer().toString();
                            if (!screen.isNull()) {
                                probe.screen_plus_48 = screen.add(0x48).readPointer().toString();
                                probe.screen_flag_4  = '0x' + screen.add(0x04).readU32().toString(16);
                                const bb = screen.add(0x6c).readPointer();
                                probe.back_buffer = bb.toString();
                                if (!bb.isNull()) {
                                    probe.bb_flag_4 = '0x' + bb.add(0x04).readU32().toString(16);
                                    probe.bb_plus_18 = bb.add(0x18).readPointer().toString();
                                    probe.bb_plus_48 = bb.add(0x48).readPointer().toString();
                                }
                            }
                        }
                    } catch (e) { probe.error = e.message; }
                    send({kind: 'sgl_init_call', method: 'InitScreen_exe_thunk_ret',
                          retval: retval.toString(),
                          back_buffer_probe: probe,
                          t_ms: nowMs(),
                          thread: Process.getCurrentThreadId()});
                },
            });
            log('sgl_init_trace: also hooked EXE InitScreen thunk @ ' + exeBase);
        } catch (e) {
            err('sgl_init_trace.exe_thunk', e.message);
        }

        if (initScreenExp) {
            Interceptor.attach(initScreenExp, {
                onEnter: function (args) {
                    this.hwnd      = args[0];
                    this.windowed  = args[1];
                    this.flags     = args[2];
                    this.widthHptr = args[3];
                    // Try to resolve hwnd's class + title for human-
                    // readable diffing across retail/drop-in runs.
                    let cls = '', title = '';
                    try {
                        const u32 = Memory.alloc(4);
                        const buf = Memory.alloc(256);
                        // Frida 17 removed the static
                        // Module.findExportByName(modName, exportName) form;
                        // use the instance method on the resolved module.
                        const u32mod = Process.findModuleByName('user32.dll');
                        const getCls = u32mod
                            ? u32mod.findExportByName('GetClassNameA')
                            : null;
                        const getTtl = u32mod
                            ? u32mod.findExportByName('GetWindowTextA')
                            : null;
                        if (getCls) {
                            new NativeFunction(getCls, 'int',
                                ['pointer','pointer','int'])(
                                this.hwnd, buf, 256);
                            cls = buf.readCString();
                        }
                        if (getTtl) {
                            new NativeFunction(getTtl, 'int',
                                ['pointer','pointer','int'])(
                                this.hwnd, buf, 256);
                            title = buf.readCString();
                        }
                    } catch (_) {}
                    send({kind:      'sgl_init_call',
                          method:    'sgl_InitScreen',
                          args:      [this.hwnd.toString(),
                                      this.windowed.toString(),
                                      this.flags.toString(),
                                      this.widthHptr.toString()],
                          hwnd_cls:  cls,
                          hwnd_title:title,
                          retaddr:   this.returnAddress.toString(),
                          backtrace: backtrace(this.context),
                          t_ms:      nowMs(),
                          thread:    Process.getCurrentThreadId()});
                },
                onLeave: function (retval) {
                    let whVal = '(unreadable)';
                    try {
                        whVal = '0x' + this.widthHptr.readU32().toString(16);
                    } catch (_) {}

                    // Probe the back_buffer +0x48 renderer-interface
                    // slot. Static analysis of ddraw_Dll.dll
                    // (docs/findings/ddraw-dll.md, 2026-05-24 entry)
                    // showed NO SGL-side writer to this field, yet the
                    // software Blt_RC path requires it non-NULL. Goal of
                    // this probe is to confirm whether retail somehow
                    // ends up with it set after sgl_InitScreen — and if
                    // so, identify the call that does so by diffing
                    // against the drop-in.
                    //
                    // Layout (all SGL-DLL relative VAs, base 0x05000000):
                    //   DAT_05080b3c → screen* (set by screen::activate)
                    //   screen+0x6c  → back_buffer*
                    //   back_buffer+0x48 → renderer interface (IDirectDrawSurface7-shape)
                    //   back_buffer+0x04 → flag_4 (1=primary, 3=secondary, 4=screen/back_buffer)
                    //   DAT_050889ac → IDirectDrawSurface7 primary (set by FUN_05025270/340)
                    //   DAT_050889b0 → IDirectDrawSurface7 back buffer (sibling)
                    //   DAT_050889b4 → IDirectDrawSurface7 z-buffer (optional)
                    //   DAT_050889b8 → IDirectDrawSurface7 back-or-primary alias
                    const SGL_SCREEN_PTR_RVA   = 0x80b3c;
                    const SGL_DDS_PRIMARY_RVA  = 0x889ac;
                    const SGL_DDS_BACKBUF_RVA  = 0x889b0;
                    const SGL_DDS_ZBUF_RVA     = 0x889b4;
                    const SGL_DDS_ALIAS_RVA    = 0x889b8;
                    const probe = {};
                    try {
                        const sglMod = Process.findModuleByName(SGL_DLL_NAME);
                        if (sglMod) {
                            probe.sgl_base = sglMod.base.toString();
                            const rd = function (rva) {
                                try { return sglMod.base.add(rva).readPointer().toString(); }
                                catch (_) { return '(unreadable)'; }
                            };
                            const screen = sglMod.base.add(SGL_SCREEN_PTR_RVA).readPointer();
                            probe.dds_primary  = rd(SGL_DDS_PRIMARY_RVA);
                            probe.dds_backbuf  = rd(SGL_DDS_BACKBUF_RVA);
                            probe.dds_zbuf     = rd(SGL_DDS_ZBUF_RVA);
                            probe.dds_alias    = rd(SGL_DDS_ALIAS_RVA);
                            probe.screen       = screen.toString();
                            if (!screen.isNull()) {
                                try {
                                    const bb = screen.add(0x6c).readPointer();
                                    probe.back_buffer = bb.toString();
                                    if (!bb.isNull()) {
                                        try { probe.bb_flag_4 = '0x' + bb.add(0x04).readU32().toString(16); }
                                        catch (_) { probe.bb_flag_4 = '(unreadable)'; }
                                        try { probe.bb_plus_18 = bb.add(0x18).readPointer().toString(); }
                                        catch (_) { probe.bb_plus_18 = '(unreadable)'; }
                                        try { probe.bb_plus_48 = bb.add(0x48).readPointer().toString(); }
                                        catch (_) { probe.bb_plus_48 = '(unreadable)'; }
                                    }
                                } catch (_) {}
                                // Also dump screen's own +0x48 (expected
                                // == dds_primary per screen::activate at
                                // ddraw_Dll.dll+0x24f78 area).
                                try { probe.screen_plus_48 = screen.add(0x48).readPointer().toString(); }
                                catch (_) { probe.screen_plus_48 = '(unreadable)'; }
                                try { probe.screen_flag_4  = '0x' + screen.add(0x04).readU32().toString(16); }
                                catch (_) { probe.screen_flag_4 = '(unreadable)'; }
                            }
                        } else {
                            probe.sgl_base = '(module not found)';
                        }
                    } catch (e) {
                        probe.error = e.message;
                    }

                    send({kind:           'sgl_init_call',
                          method:         'sgl_InitScreen_ret',
                          retval:         retval.toString(),
                          width_height:   whVal,
                          back_buffer_probe: probe,
                          t_ms:           nowMs(),
                          thread:         Process.getCurrentThreadId()});
                },
            });
        }

        // back_buffer::Blt_RC (RVA 0x3c50, slot 19 of vtable
        // PTR_FUN_05050d70) — the actual composite call. On entry,
        // dump this+0x48 (dest's renderer interface) and the active-
        // source surface's +0x48 (DAT_0506e980 → +0x48). Both must
        // be non-NULL for the software/hardware blit to write
        // anything; if either is NULL the call silently no-ops, which
        // matches the all-zero sgl_GrabScreen output we see in the
        // drop-in. Logs once per call so a 1-frame run is enough to
        // capture the post-init values.
        const BB_BLT_RC_RVA   = 0x3c50;
        const SGL_ACTIVE_SRC_RVA = 0x6e980;  // DAT_0506e980
        const BB_BLT_RC_ADDR = sgl.base.add(BB_BLT_RC_RVA);
        const BB_BLT_RC_MAX_LOGS = 5;
        let bb_blt_rc_log_count = 0;
        log('sgl_init_trace: back_buffer::Blt_RC arming @ ' +
            BB_BLT_RC_ADDR + ' (rate-limited to ' + BB_BLT_RC_MAX_LOGS +
            ' hits)');
        try {
            Interceptor.attach(BB_BLT_RC_ADDR, {
                onEnter: function (args) {
                    if (bb_blt_rc_log_count >= BB_BLT_RC_MAX_LOGS) return;
                    bb_blt_rc_log_count += 1;
                    // back_buffer::Blt_RC is __fastcall — `this` arrives
                    // in ECX, which Frida exposes as args[0] for
                    // thiscall-style functions only if declared. For a
                    // raw __fastcall hooked at the function entry, ECX
                    // is in this.context.ecx. (One-arg fastcall: ECX = arg)
                    let thisPtr;
                    try { thisPtr = this.context.ecx; }
                    catch (_) { thisPtr = args[0]; }
                    const dumpSurface = function (name, p, out) {
                        if (p.isNull()) { out[name] = '(null)'; return; }
                        try { out[name + '_flag_4']  = '0x' + p.add(0x04).readU32().toString(16); } catch (_) {}
                        try { out[name + '_buf_18']  = p.add(0x18).readPointer().toString(); } catch (_) {}
                        try { out[name + '_pal_1c']  = p.add(0x1c).readPointer().toString(); } catch (_) {}
                        try { out[name + '_w_20']    = p.add(0x20).readU16(); } catch (_) {}
                        try { out[name + '_h_22']    = p.add(0x22).readU16(); } catch (_) {}
                        try { out[name + '_bpp_24']  = p.add(0x24).readU8(); } catch (_) {}
                        try { out[name + '_stride_28'] = p.add(0x28).readU32(); } catch (_) {}
                        try { out[name + '_flags_34'] = '0x' + p.add(0x34).readU32().toString(16); } catch (_) {}
                        try { out[name + '_iface_48'] = p.add(0x48).readPointer().toString(); } catch (_) {}
                    };
                    const out = { thisPtr: thisPtr.toString() };
                    dumpSurface('this', thisPtr, out);
                    try {
                        const src = sgl.base.add(SGL_ACTIVE_SRC_RVA).readPointer();
                        out.src = src.toString();
                        dumpSurface('src', src, out);
                    } catch (e) { out.src_err = e.message; }
                    // Read the clip rect globals at +0x6e314 / +0x6e318 / +0x6e31c / +0x6e320
                    try {
                        out.clip_l = sgl.base.add(0x6e314).readS32();
                        out.clip_t = sgl.base.add(0x6e318).readS32();
                        out.clip_r = sgl.base.add(0x6e31c).readS32();
                        out.clip_b = sgl.base.add(0x6e320).readS32();
                    } catch (e) { out.clip_err = e.message; }

                    // Sample first few bytes of secondary's buffer to
                    // check if FillSolidRect actually wrote pixels.
                    try {
                        const src = sgl.base.add(SGL_ACTIVE_SRC_RVA).readPointer();
                        if (!src.isNull()) {
                            const buf = src.add(0x18).readPointer();
                            if (!buf.isNull()) {
                                // Sample 8 32-bit pixels: top-left, plus where
                                // our FillSolidRect drew (300, 200, 200, 200)
                                // → offset 200 * stride + 300 * 4
                                const stride = src.add(0x28).readU32();
                                out.src_px_0_0 = '0x' + buf.readU32().toString(16);
                                out.src_px_1_0 = '0x' + buf.add(4).readU32().toString(16);
                                const cyan_off = 200 * stride + 300 * 4;
                                try { out.src_px_cyan = '0x' + buf.add(cyan_off).readU32().toString(16); }
                                catch (_) {}
                                const mid_off = 300 * stride + 400 * 4;  // mid of 800x600
                                try { out.src_px_mid = '0x' + buf.add(mid_off).readU32().toString(16); }
                                catch (_) {}
                            }
                        }
                    } catch (e) { out.src_px_err = e.message; }

                    // Probe the active_clipper (DAT_0506e92c) — see if
                    // it has any rects in its list. Fields:
                    //   +0x0c  current rect count?
                    //   +0x10  total rect count?
                    //   +0x34  current iter rect ptr
                    //   +0x3c  rect list head
                    //   +0x6c, +0x6d  flags
                    try {
                        const ac = sgl.base.add(0x6e92c).readPointer();
                        out.active_clipper = ac.toString();
                        if (!ac.isNull()) {
                            try { out.ac_plus_0c = ac.add(0x0c).readS32(); } catch (_) {}
                            try { out.ac_plus_10 = ac.add(0x10).readS32(); } catch (_) {}
                            try { out.ac_plus_34 = ac.add(0x34).readPointer().toString(); } catch (_) {}
                            try { out.ac_plus_3c = ac.add(0x3c).readPointer().toString(); } catch (_) {}
                            try { out.ac_plus_6c = '0x' + ac.add(0x6c).readU8().toString(16); } catch (_) {}
                            try { out.ac_plus_6d = '0x' + ac.add(0x6d).readU8().toString(16); } catch (_) {}
                            // Try to read first rect from the list head
                            try {
                                const head = ac.add(0x3c).readPointer();
                                if (!head.isNull()) {
                                    out.ac_head_x = head.add(0x18).readS32();
                                    out.ac_head_y = head.add(0x1c).readS32();
                                    out.ac_head_w = head.add(0x20).readS32();
                                    out.ac_head_h = head.add(0x24).readS32();
                                }
                            } catch (_) {}
                        }
                    } catch (e) { out.ac_err = e.message; }
                    send({kind:      'sgl_init_call',
                          method:    'back_buffer_Blt_RC',
                          probe:     out,
                          retaddr:   this.returnAddress.toString(),
                          t_ms:      nowMs(),
                          thread:    Process.getCurrentThreadId()});
                },
            });
        } catch (e) {
            err('sgl_init_trace.bb_blt_rc',
                BB_BLT_RC_ADDR + ': ' + e.message);
        }

        // sgl_GetRectClipper() → returns the "render target" pointer
        // that the engine then feeds to sgl_SetActiveClipper. Useful
        // to confirm both runs get a real pointer (vs NULL on failure).
        const getRectClExp = sgl.findExportByName('sgl_GetRectClipper');
        if (getRectClExp) {
            Interceptor.attach(getRectClExp, {
                onLeave: function (retval) {
                    send({kind:    'sgl_init_call',
                          method:  'sgl_GetRectClipper_ret',
                          retval:  retval.toString(),
                          t_ms:    nowMs(),
                          thread:  Process.getCurrentThreadId()});
                },
            });
        }

        Interceptor.attach(probeAddr, {
            onEnter: function (args) {
                send({kind:      'sgl_init_call',
                      method:    'probe',
                      retaddr:   this.returnAddress.toString(),
                      backtrace: backtrace(this.context),
                      t_ms:      nowMs(),
                      thread:    Process.getCurrentThreadId()});
            },
        });

        // Trace the other identified probe callers — same backtrace
        // schema so we can tell which path the engine actually walks.
        for (const label in SGL_PROBE_CALLER_RVAS) {
            const rva  = SGL_PROBE_CALLER_RVAS[label];
            const addr = sgl.base.add(rva);
            const name = label.replace(/_RVA$/, '');
            try {
                Interceptor.attach(addr, {
                    onEnter: function (args) {
                        send({kind:      'sgl_init_call',
                              method:    name,
                              retaddr:   this.returnAddress.toString(),
                              backtrace: backtrace(this.context),
                              t_ms:      nowMs(),
                              thread:    Process.getCurrentThreadId()});
                    },
                });
            } catch (e) {
                err('sgl_init_trace.' + name, addr + ': ' + e.message);
            }
        }

        g_sgl_init_trace_attached = true;
        send({kind: 'sgl_init_trace_ready', mode: 'attached',
              path: sgl.path, base: sgl.base.toString(),
              flag_addr: flagAddr.toString(),
              probe_addr: probeAddr.toString(),
              init_hw_addr: initHwExp.toString()});
        log('sgl_init_trace: hooked sgl_InitHardware @ ' + initHwExp +
            ' + probe @ ' + probeAddr + ' on ' + sgl.path +
            ' (flag @ ' + flagAddr + ')');
        return true;
    }

    if (doAttach()) return;

    const k32 = Process.findModuleByName('kernel32.dll');
    if (!k32) {
        err('installSglInitTrace',
            'kernel32.dll not loaded — cannot wait for ' + SGL_DLL_NAME);
        return;
    }
    let armed = false;
    // Fire on EVERY LoadLibrary* completion and just re-check the module
    // list. Name-gating is the same trap ddraw_trace hit — under the
    // drop-in, ddraw_Dll.dll is brought in via LoadLibraryA explicitly
    // but the call's argument string read can miss (or arrive after the
    // module is already mapped via static-dep recursion). Cheap re-poll
    // is reliable; same pattern as installDdrawTrace.
    const arm = function (name) {
        const exp = k32.findExportByName(name);
        if (!exp) return;
        Interceptor.attach(exp, {
            onLeave: function () {
                if (armed) return;
                if (doAttach()) armed = true;
            },
        });
    };
    arm('LoadLibraryA');
    arm('LoadLibraryW');
    arm('LoadLibraryExA');
    arm('LoadLibraryExW');
    send({kind: 'sgl_init_trace_ready', mode: 'pending'});
    log('sgl_init_trace: ' + SGL_DLL_NAME + ' not loaded yet; armed ' +
        'LoadLibrary* watch');
}

// ─── attach ─────────────────────────────────────────────────────────────

function attachToModule() {
    const mod = Process.findModuleByName(g_target_module_name);
    if (mod) {
        g_base = mod.base;
        return;
    }
    // Module not found by name. Two recovery branches:
    //   (a) caller specified a name and it's not loaded — almost always a
    //       case-typo or wrong --exe. Enumerate matches and surface.
    //   (b) fall back to the first-enumerated module (= the spawned EXE in
    //       virtually all cases). For drop-in runs this means the agent
    //       still has a valid g_base even if g_target_module_name was
    //       wrong; the RVA hooks remain disabled regardless because
    //       g_is_retail_target is gated on the *configured* name, not the
    //       resolved module.
    const all = Process.enumerateModules()
        .map(function (m) { return m.name; });
    err('attachToModule',
        'target=' + g_target_module_name + ' not loaded; modules: ' +
        JSON.stringify(all.slice(0, 8)) +
        (all.length > 8 ? ' (+' + (all.length - 8) + ' more)' : ''));
    const main = Process.enumerateModules()[0];
    if (!main) throw new Error('no modules loaded?');
    g_base = main.base;
    log('falling back to first-enumerated module: ' + main.name +
        ' @ ' + main.base);
}

// ─── Minimap / panel blit trace (M2 dynamic widgets) ────────────────────
// Find the in-game minimap (and the other dynamic panel widgets) by hooking
// the five EXE-side SGL thunks that compose the right panel:
//   DrawBitmapRect    (FUN_004bb330) — non-stretch blit (src==dst size)
//   StretchBitmapRect (FUN_004bba80) — stretch blit (downscale → minimap?)
//   FillSolidRect     (FUN_004bb430) — solid fill (gray bands / viewport box)
//   SetRenderSource   (FUN_004bb9c0) — binds the source surface/texture
//   SetRenderDest     (FUN_004bb9b0) — switches the active render target
// While in-game (var_game_mode==10), emit a {kind:'blit'} for every blit/fill
// whose dst lands in the right panel (dst_x >= MINIMAP_PANEL_X) OR that is
// issued while the active dest is an offscreen surface (dest idx > 0 — a
// widget being built into its own render target). The blit's returnAddress is
// the EXE function issuing it — i.e. the minimap / button / detail draw
// routine we're hunting. Each event carries the currently-bound source +
// active dest so we can trace the minimap's source surface. SetRenderDest is
// emitted (kind:'rdest') unconditionally while active — it's infrequent and
// reveals any offscreen-build excursion. Bounded by MINIMAP_EVENT_CAP.
let g_minimap_trace_enabled = false;
let g_minimap_in_game       = false;
let g_minimap_cur_src       = 0;     // last SetRenderSource arg (raw int32)
let g_minimap_cur_dest      = -99;   // last SetRenderDest arg (-1/-3/-4=screen, >0=offscreen RT)
let g_minimap_event_count   = 0;
let g_minimap_from_frame    = 0x7fffffff;  // trace-window override (--minimap-trace-from-frame)
let g_minimap_lut_done      = false; // one-shot: dumped the build's this+0xc4 LUT yet?
let g_minimap_disp_done     = false; // one-shot: dumped the built display surface yet?
let g_mm_lockdone           = false; // one-shot: logged the build's working-surface lock yet?
let g_mm_drawdone           = false; // one-shot: logged the draw-time fields yet?
// ── Minimap +0x94 reassignment watch (--minimap-watch) ────────────────
// pm32 proved the build FUN_0059ceb0 only paints a teal placeholder into
// widget+0x94; the real green live-terrain minimap is swapped into +0x94
// after the build. Offset 0x94 is an overloaded base-class field (a mode
// enum across dozens of classes), so static xref is useless — instead we
// arm a HARDWARE WATCHPOINT on the live widget instance's +0x94 and catch
// the exact instruction/function that reassigns it.
let g_minimap_watch_enabled = false;
let g_mm_watch_widget       = NULL;  // captured minimap-widget ptr (build ECX)
let g_mm_disp_surf          = 0;     // minimap display-surface handle (int) from build +0x94
let g_mm_destbt_count       = 0;     // backtraces emitted when disp bound as render-dest
let g_mm_watch_addr         = NULL;  // the exact byte address under watch
let g_mm_watch_armed        = false; // watchpoint currently set?
let g_mm_watch_hits         = 0;     // how many writes caught (cap to avoid storms)
let g_mm_exc_installed      = false; // one-shot exception-handler install
let MINIMAP_PANEL_X         = 980;   // right-panel begins at x=996; pad a little
                                     // (init cfg minimap_panel_x overrides — e.g.
                                     // 0 to log every on-screen blit, for hunting
                                     // widgets outside the right panel)
const MINIMAP_EVENT_CAP     = 40000;

// ── Minimap 3D-render census (--minimap-watch) ────────────────────────
// pm33 proved the steady-state green minimap is a live SGL 3D render bound
// into the widget surface (dest == widget+0x94), NOT a 2D blit. To recover
// *what* is submitted, we hook the high-level SGL draw + camera/clipper
// entries at their resolved DLL fn-pointers and log only while the current
// SetRenderDest target equals the minimap display surface (g_mm_dest_active).
// Low-frequency calls only (a handful/frame) — we deliberately omit the hot
// per-primitive draws (3dPoly/DrawLine/TriangleListVB, 2D DrawBitmapRect) to
// keep turbo fast; add them in a second pass if the high-level census is dumb.
let g_mm_dest_active     = false;  // SetRenderDest target == minimap disp surf
let g_mm_census_installed = false;
let g_mm3d_count         = 0;
const MM3D_EVENT_CAP     = 800;
// pm34: SetRenderDest (2D blit dest) and SetActiveClipper (3D render target)
// are INDEPENDENT. pm33 watched the minimap bound as SetRenderDest — that's
// the 2D overlay (box/markers) path. The green TERRAIN is a 3D render into a
// CLIPPER backed by the minimap surface. So we gate the draw census on the
// active CLIPPER (DAT_0506e92c via sgl_SetActiveClipper) matching the minimap
// clipper, which we identify by scanning each clipper struct for the minimap
// surface pointer (g_mm_disp_surf).
let g_active_clipper     = 0;      // current sgl_SetActiveClipper target
let g_mm_clipper         = 0;      // clipper whose struct references the mm surf
const g_clippers_seen    = {};     // handle -> true (dump-once)
// The minimap "surface" handle (widget+0x94) is itself resolved by SGL into an
// inner D3D/DDraw surface (sgl_SetRenderDest → FUN_0500fd30). A draw/blit that
// targets the INNER surface won't equal the outer handle, so we collect every
// pointer-looking word inside the outer struct at build time and arg-match
// against the whole set.
let g_mm_surfs           = [];     // [outer handle, ...inner ptrs] to match
// [EXE .data slot VA (holds resolved DLL fn ptr), label, #args to dump]
const MM_SGL_CENSUS = [
    [0x006da910, 'DrawScene',                    2],
    [0x006daa0c, 'DrawSingleObject',             3],
    [0x006daa2c, 'DrawBackdrop',                 2],
    [0x006dab0c, 'DrawMesh',                     4],
    [0x006dab1c, 'DrawOdinMesh',                 4],
    [0x006dab04, 'DrawTriangleListVB',           4],
    [0x006dab08, 'DrawIndexedTriangleListVB',    4],
    [0x006daae0, '3dPoly_UV',                    4],
    [0x006daae4, '3dPoly_COLUV',                 4],
    [0x006daad4, '3dPoly_COLUV_indexed_dw',      4],
    [0x006daad0, '3dPoly_UV_indexed_dw',         4],
    [0x006daacc, '2dPoly',                       4],
    [0x006daac0, '2dPoly_UV',                    4],
    [0x006daa14, 'DrawLine',                     4],
    [0x006daaf4, '3dLine',                       4],
    [0x006daaf0, '3dLine_COL',                   4],
    [0x006da8a4, 'SetScreenDimensions',          6],
    [0x006daa38, 'SetActiveWorld',               1],
    [0x006daa74, 'Begin3D',                      0],
    [0x006da9f0, 'Finish3D',                     0],
    // GPU blit / surface-copy family — a render elsewhere copied INTO the
    // minimap surface is a GPU op (no CPU write, matching pm33's watchpoint).
    // These are NOT among the 3 hooked 2D thunks. Gated by arg==mm-surf.
    [0x006daa20, 'Blt',                          5],
    [0x006daa1c, 'Blt_RC',                       5],
    [0x006daa24, 'DrawBitmapRectWithAlphaMask',  6],
    [0x006da958, 'OffscreenToFront',             3],
    [0x006da954, 'OffscreenToFront_RC',          4],
];

function minimapTraceActive() {
    // Active in-game (var_game_mode==10) OR once we pass the explicit
    // from-frame window (catches the town-load minimap-base build, which
    // runs a few frames BEFORE the mode flips to in-game).
    return g_minimap_trace_enabled &&
           (g_minimap_in_game || g_manual_frame_counter >= g_minimap_from_frame) &&
           g_minimap_event_count < MINIMAP_EVENT_CAP;
}

// If a source handle looks like a mapped surface/texture pointer, read its
// dims (w@+0x20, h@+0x22, bpp@+0x24, fmt@+0x25). Identifies the minimap's
// source surface size directly. Returns "WxH bppN fM" or null.
function minimapSrcDims(h) {
    if ((h >>> 0) < 0x10000) return null;
    try {
        const p = ptr(h >>> 0);
        return p.add(0x20).readU16() + 'x' + p.add(0x22).readU16() +
               ' bpp' + p.add(0x24).readU8() + ' f' + p.add(0x25).readU8();
    } catch (_) { return null; }
}

function emitBlit(op, ret, fields) {
    g_minimap_event_count++;
    const ev = {kind: 'blit', op: op, frame: g_manual_frame_counter,
                src: '0x' + (g_minimap_cur_src >>> 0).toString(16),
                src_dims: minimapSrcDims(g_minimap_cur_src),
                dest: g_minimap_cur_dest,
                ret: gva(ret), ret_abs: ret.toString(), t_ms: nowMs()};
    for (const k in fields) ev[k] = fields[k];
    send(ev);
}

function installMinimapBlitTrace() {
    const destIsOffscreen = function () { return g_minimap_cur_dest > 0; };

    // SetRenderSource(handle) — always track the bound source.
    Interceptor.attach(rva(0x004bb9c0), {
        onEnter: function (args) { g_minimap_cur_src = args[0].toInt32(); },
    });
    // SetRenderDest(dest_idx) — always track; emit when active.
    Interceptor.attach(rva(0x004bb9b0), {
        onEnter: function (args) {
            g_minimap_cur_dest = args[0].toInt32();
            // Track whether the minimap display surface is the active render
            // target, so the 3D-render census can gate cheaply (see
            // installMinimap3dCensus). g_mm_disp_surf is set at the build.
            g_mm_dest_active = !!g_mm_disp_surf &&
                               (g_minimap_cur_dest === (g_mm_disp_surf | 0));
            // Lazily install the 3D-render census the first time the minimap
            // surface is the active dest: by now ddraw_Dll.dll is loaded and
            // its sgl_* fn-pointer slots are resolved (they're NULL at agent
            // init, before device.resume). One-shot.
            if (g_mm_dest_active && !g_mm_census_installed) installMinimap3dCensus();
            if (!minimapTraceActive()) return;
            g_minimap_event_count++;
            send({kind: 'rdest', dest: g_minimap_cur_dest,
                  frame: g_manual_frame_counter,
                  ret: gva(this.returnAddress), t_ms: nowMs()});
            // When the minimap DISPLAY surface itself is bound as the render
            // target, the draws that follow ARE the live green minimap render
            // (a primitive outside the 5 hooked thunks). Emit a full backtrace
            // to name the render function chain. (g_mm_disp_surf set at build.)
            if (g_mm_disp_surf && g_minimap_cur_dest === g_mm_disp_surf &&
                g_mm_destbt_count < 16) {
                g_mm_destbt_count++;
                let bt = [];
                try {
                    bt = Thread.backtrace(this.context, Backtracer.ACCURATE)
                               .slice(0, 14).map(gva);
                } catch (_) {}
                send({kind: 'mmdestbt', frame: g_manual_frame_counter,
                      n: g_mm_destbt_count, dest: '0x' + (g_mm_disp_surf >>> 0).toString(16),
                      bt: bt, t_ms: nowMs()});
                log('minimap DEST-bind#' + g_mm_destbt_count + ' frame=' +
                    g_manual_frame_counter + ' bt=' + JSON.stringify(bt));
            }
        },
    });
    // DrawBitmapRect(src_x, src_y, dst_x, dst_y, w, h)
    Interceptor.attach(rva(0x004bb330), {
        onEnter: function (args) {
            if (!minimapTraceActive()) return;
            const dx = args[2].toInt32(), dy = args[3].toInt32();
            if (dx < MINIMAP_PANEL_X && !destIsOffscreen()) return;
            emitBlit('draw', this.returnAddress, {
                sx: args[0].toInt32(), sy: args[1].toInt32(), dx: dx, dy: dy,
                w: args[4].toInt32(), h: args[5].toInt32()});
        },
    });
    // StretchBitmapRect(src_x, src_y, dst_x, dst_y, src_w, src_h, dst_w, dst_h)
    Interceptor.attach(rva(0x004bba80), {
        onEnter: function (args) {
            if (!minimapTraceActive()) return;
            const dx = args[2].toInt32(), dy = args[3].toInt32();
            if (dx < MINIMAP_PANEL_X && !destIsOffscreen()) return;
            emitBlit('stretch', this.returnAddress, {
                sx: args[0].toInt32(), sy: args[1].toInt32(), dx: dx, dy: dy,
                sw: args[4].toInt32(), sh: args[5].toInt32(),
                dw: args[6].toInt32(), dh: args[7].toInt32()});
        },
    });
    // FillSolidRect(x, y, w, h) — current SetConstantColor; rect only.
    Interceptor.attach(rva(0x004bb430), {
        onEnter: function (args) {
            if (!minimapTraceActive()) return;
            const dx = args[0].toInt32(), dy = args[1].toInt32();
            if (dx < MINIMAP_PANEL_X && !destIsOffscreen()) return;
            emitBlit('fill', this.returnAddress, {
                dx: dx, dy: dy, w: args[2].toInt32(), h: args[3].toInt32()});
        },
    });
    // ── Source-bitmap producer probe ──────────────────────────────────
    // The 272x155 source surface grid[+0xc32c] is filled by FUN_0058f1b0,
    // which sprintf's a per-town filename ("<base>\<idx>.<ext>", or the
    // "<base>\<idx>_Winter_<season>.<ext>" seasonal variant) and loads it
    // via the SGL texture loader FUN_004bb5c0 (jmp [0x6da990]). Hook the
    // loader; when it's called from inside FUN_0058f1b0 (the producer),
    // capture arg0 = the filename string + the returned surface handle.
    // This pins asset-vs-rasterizer (asset, confirmed statically) AND the
    // exact path to extract for the port.
    const PROD_LO = 0x0058f1b0, PROD_HI = 0x0058f340;  // FUN_0058f1b0 body
    Interceptor.attach(rva(0x004bb5c0), {
        onEnter: function (args) {
            if (!g_minimap_trace_enabled) return;
            let ret;
            try { ret = this.returnAddress.sub(g_base).add(IMAGE_BASE).toUInt32(); }
            catch (_) { return; }
            if (ret < PROD_LO || ret >= PROD_HI) return;  // only the producer
            let name = null;
            try { name = args[0].readAnsiString(); } catch (_) {}
            if (!name) { try { name = args[0].readPointer().readAnsiString(); } catch (_) {} }
            this.mm_name = name;
            this.mm_flags = '0x' + (args[1].toInt32() >>> 0).toString(16);
        },
        onLeave: function (retval) {
            if (this.mm_name === undefined) return;
            g_minimap_event_count++;
            send({kind: 'mmsrc', frame: g_manual_frame_counter,
                  file: this.mm_name, flags: this.mm_flags,
                  surf: '0x' + (retval.toInt32() >>> 0).toString(16),
                  t_ms: nowMs()});
        },
    });

    // ── Build LockTexture probe ───────────────────────────────────────
    // Log the working-surface lock struct (w,h,pitch + a pixel sample) when
    // sgl_LockTexture (FUN_004bbb00) is called from inside the build
    // FUN_0059ceb0 — resolves whether the 0x5000010 working surface is 8-bit
    // (pitch≈w) or 32-bit (pitch≈w*4), and what the recolor LUT operates on.
    Interceptor.attach(rva(0x004bbb00), {
        onEnter: function (args) {
            let ret;
            try { ret = this.returnAddress.sub(g_base).add(IMAGE_BASE).toUInt32(); }
            catch (_) { return; }
            if (ret < 0x0059ceb0 || ret >= 0x0059d130) return;  // build body only (631 B)
            this.mm_lockout = args[1];   // out struct ptr (2nd arg)
        },
        onLeave: function () {
            if (!this.mm_lockout) return;
            log('minimap BUILD lock fired @frame=' + g_manual_frame_counter);
            // Dump only a late (steady-state) build — the first build is the
            // .aim placeholder; a later one (if any) uses the real source.
            if (g_mm_lockdone || g_manual_frame_counter < 360) return;
            g_mm_lockdone = true;
            try {
                const o = this.mm_lockout;
                const base = o.readPointer();
                const w = o.add(8).readS32(), h = o.add(12).readS32(),
                      pitch = o.add(16).readS32();
                let sample = [];
                for (let i = 0; i < 16; i++) sample.push(base.add(i).readU8());
                // Ship the full pre-LUT work buffer (h*pitch bytes) as a blob so
                // the port can compare retail's work surface + offline LUT.
                const nbytes = h * pitch;
                const blob = base.readByteArray(nbytes);
                send({kind: 'mmwork', frame: g_manual_frame_counter,
                      w: w, h: h, pitch: pitch, sample: sample, t_ms: nowMs()}, blob);
                log('minimap WORK lock: ' + w + 'x' + h + ' pitch=' + pitch +
                    ' (~' + (pitch/(w||1)).toFixed(2) + ' B/px) sample=' + sample.join(',') +
                    ' — dumped ' + nbytes + ' B');
            } catch (e) { log('mmlock fault: ' + e); }
        },
    });

    // ── Draw-time field probe ─────────────────────────────────────────
    // Hook the minimap DRAW (FUN_0059c590, __thiscall, this=ECX) onEnter and
    // log the LIVE composite source (this+0x94), the optional overlay
    // (this+0xc0), and the composite dst/size — to resolve whether the
    // displayed minimap is the build's work+LUT surface (this+0x94) or the
    // overlay (this+0xc0), which the build-time dump reads as 0 (pre-init).
    Interceptor.attach(rva(0x0059c590), {
        onEnter: function () {
            if (g_mm_drawdone || g_manual_frame_counter < 380) return;  // steady in-game
            let ecx; try { ecx = this.context.ecx; } catch (_) { return; }
            if (ecx.isNull()) return;
            g_mm_drawdone = true;
            const i32=(o)=>{try{return ecx.add(o).readS32();}catch(_){return null;}};
            const u32=(o)=>{try{return '0x'+(ecx.add(o).readU32()>>>0).toString(16);}catch(_){return null;}};
            const f={src94:u32(0x94), overlay_c0:u32(0xc0),
                     dst_x:i32(0x98),dst_y:i32(0x9c),cw:i32(0xa4),ch:i32(0xa8),
                     box:[i32(0xac),i32(0xb0),i32(0xb4),i32(0xb8)]};
            log('minimap DRAW fields='+JSON.stringify(f));
            // Dump the LIVE composite source surface (this+0x94) pixels — is it
            // teal (the build placeholder) or green (a refilled live render)?
            try {
                const surf = ecx.add(0x94).readPointer();
                const Lock   = new NativeFunction(rva(0x004bbb00), 'void', ['pointer','pointer','int']);
                const Unlock = new NativeFunction(rva(0x004bbb10), 'void', ['pointer']);
                const out = Memory.alloc(64);
                Lock(surf, out, 3);
                const base = out.readPointer();
                const lw = out.add(8).readS32(), lh = out.add(12).readS32(),
                      lp = out.add(16).readS32();
                let blob = null, nb = lh*lp;
                if (base && !base.isNull() && nb>0 && nb<4000000) blob = base.readByteArray(nb);
                Unlock(surf);
                send({kind:'mmdispsurf',frame:g_manual_frame_counter,
                      w:lw,h:lh,pitch:lp,fields:f,t_ms:nowMs()}, blob);
                log('minimap DISP surface '+lw+'x'+lh+' pitch='+lp+' dumped '+nb+' B');
            } catch(e){ log('mmdispsurf fault: '+e); }
        },
    });

    // ── Recolor-LUT + widget-field dump ───────────────────────────────
    // The minimap build FUN_0059ceb0 (__thiscall, this=ECX = the minimap
    // widget) recolors the stretched source through a 256-byte LUT at
    // this+0xc4 (`*p = lut[*p]`).  That LUT is runtime-built (not in the
    // EXE image), so the port needs the live bytes baked in.  Hook the
    // build onEnter, read ECX, ship the 256 LUT bytes as a binary blob +
    // the load-bearing widget fields (composite dst/size, viewport-box
    // corners, marker secondary gray).  One-shot — fires on the first
    // town-load build the trace window catches.
    Interceptor.attach(rva(0x0059ceb0), {
        onEnter: function () {
            if (g_minimap_lut_done) return;
            let ecx;
            try { ecx = this.context.ecx; } catch (_) { return; }
            if (ecx.isNull()) return;
            let lut;
            try { lut = ecx.add(0xc4).readByteArray(256); } catch (_) { return; }
            g_minimap_lut_done = true;
            const i32 = (off) => { try { return ecx.add(off).readS32(); } catch (_) { return null; } };
            const u8  = (off) => { try { return ecx.add(off).readU8();  } catch (_) { return null; } };
            const fields = {
                obj:        gva(ecx),
                disp_surf:  '0x' + (ecx.add(0x94).readU32() >>> 0).toString(16),
                comp_dst_x: i32(0x98), comp_dst_y: i32(0x9c),
                comp_w:     i32(0xa4), comp_h:     i32(0xa8),
                box_x0:     i32(0xac), box_y0:     i32(0xb0),
                box_x1:     i32(0xb4), box_y1:     i32(0xb8),
                overlay:    '0x' + (ecx.add(0xc0).readU32() >>> 0).toString(16),
                sec_gray:   u8(0x1c8),
                disp_w:     i32(0x2c), disp_h:     i32(0x30),
            };
            send({kind: 'mmlut', frame: g_manual_frame_counter,
                  fields: fields, t_ms: nowMs()}, lut);
            log('minimap LUT dumped @FUN_0059ceb0 fields=' + JSON.stringify(fields));
        },
    });

    log('minimap_blit_trace: hooked DrawBitmapRect/StretchBitmapRect/' +
        'FillSolidRect/SetRenderSource/SetRenderDest (panel x>=' +
        MINIMAP_PANEL_X + ') + source-load probe @FUN_0058f1b0 + LUT dump @FUN_0059ceb0');

    if (g_minimap_watch_enabled) installMinimapWatch();
}

// ── Minimap +0x94 reassignment watch ───────────────────────────────────
// Catch the exact code that swaps the green live-terrain surface into the
// minimap widget's display slot (+0x94) after the placeholder build.
// Strategy: capture the widget ptr on the build (FUN_0059ceb0) onLeave —
// at which point +0x94 already holds the placeholder surface — then arm a
// hardware write-watchpoint on widget+0x94. The build won't touch +0x94
// again until the next town change, so the first post-build hit is the
// reassignment we're hunting. Logs the faulting pc + a backtrace + the new
// pointer value, then keeps logging up to a cap (to also see any re-render
// cadence) before disarming.
// frida 17 reworked the threads API: hardware watchpoints are now methods on
// a *thread instance*, not statics on `Thread`. Resolve whatever shape this
// runtime exposes, once, and return {set(addr,size,cond), unset()} or null.
let g_hwwp = undefined;  // undefined=unprobed, null=unavailable, else {set,unset}
function hwWatchpointApi() {
    if (g_hwwp !== undefined) return g_hwwp;
    const tid = Process.getCurrentThreadId();
    // (a) frida ≤16: static on Thread
    if (typeof Thread.setHardwareWatchpoint === 'function') {
        g_hwwp = {
            kind: 'static',
            set:   (a, s, c) => Thread.setHardwareWatchpoint(0, a, s, c),
            unset: ()        => Thread.unsetHardwareWatchpoint(0),
        };
        return g_hwwp;
    }
    // (b) frida 17: instance method on the current Thread object
    let cur = null;
    try { if (typeof Process.getCurrentThread === 'function') cur = Process.getCurrentThread(); } catch (_) {}
    if (!cur) {
        try { cur = Process.enumerateThreads().find(t => (t.id | 0) === (tid | 0)); } catch (_) {}
    }
    if (cur && typeof cur.setHardwareWatchpoint === 'function') {
        g_hwwp = {
            kind: 'thread-obj',
            set:   (a, s, c) => cur.setHardwareWatchpoint(0, a, s, c),
            unset: ()        => cur.unsetHardwareWatchpoint(0),
        };
        return g_hwwp;
    }
    // Diagnostics: dump what *is* exposed so we can adapt without guessing.
    log('mmwatch: no hw-watchpoint API. Thread static keys=' +
        Object.getOwnPropertyNames(Thread).join(',') +
        ' | thread-obj proto keys=' +
        (cur ? Object.getOwnPropertyNames(Object.getPrototypeOf(cur)).join(',') : 'n/a') +
        ' | Process keys=' + Object.getOwnPropertyNames(Process).join(','));
    g_hwwp = null;
    return g_hwwp;
}

function installMinimapWatch() {
    // One global exception handler decodes the watchpoint trap. On Win32 a
    // hardware data breakpoint surfaces as a single-step exception.
    if (!g_mm_exc_installed) {
        g_mm_exc_installed = true;
        Process.setExceptionHandler(function (details) {
            if (!g_mm_watch_armed) return false;
            if (details.type !== 'single-step' && details.type !== 'breakpoint') return false;
            try {
                const pc = details.context.pc;
                let val = '?';
                try { val = '0x' + (g_mm_watch_addr.readU32() >>> 0).toString(16); } catch (_) {}
                g_mm_watch_hits++;
                let bt = [];
                try {
                    bt = Thread.backtrace(details.context, Backtracer.ACCURATE)
                               .slice(0, 12).map(gva);
                } catch (_) {}
                send({kind: 'mmwatch', frame: g_manual_frame_counter,
                      hit: g_mm_watch_hits, pc: gva(pc), new94: val,
                      bt: bt, t_ms: nowMs()});
                log('minimap WATCH hit#' + g_mm_watch_hits + ' frame=' +
                    g_manual_frame_counter + ' pc=' + gva(pc) +
                    ' new[+0x94]=' + val + ' bt=' + JSON.stringify(bt));
                if (g_mm_watch_hits >= 8) {
                    const api = hwWatchpointApi();
                    if (api) try { api.unset(); } catch (_) {}
                    g_mm_watch_armed = false;
                    log('minimap WATCH disarmed after ' + g_mm_watch_hits + ' hits');
                }
            } catch (e) { log('mmwatch exc err: ' + e); }
            return true;  // resume execution
        });
    }

    // Watch a PIXEL BYTE inside the minimap display surface (widget+0x94).
    // pm-this-session proved +0x94 (the pointer) is never reassigned — the
    // surface is re-rendered teal→green IN PLACE by a path outside the 5 hooked
    // 2D thunks. So we lock the surface to get its pixel base, then arm a
    // hardware write-watchpoint on a center byte. Armed at build onLeave (after
    // the teal write), the next write to that byte is the live green renderer.
    const Lock   = new NativeFunction(rva(0x004bbb00), 'void', ['pointer','pointer','int']);
    const Unlock = new NativeFunction(rva(0x004bbb10), 'void', ['pointer']);
    function armOnSurfacePixels(widget, why) {
        const api = hwWatchpointApi();
        if (!api) { log('mmwatch arm SKIPPED (' + why + '): no API'); return; }
        let surf;
        try { surf = widget.add(0x94).readPointer(); } catch (_) { return; }
        if (!surf || surf.isNull()) { log('mmwatch arm SKIPPED (' + why + '): surf null'); return; }
        let base = NULL, lw = 0, lh = 0, lp = 0;
        try {
            const out = Memory.alloc(64);
            Lock(surf, out, 3);
            base = out.readPointer();
            lw = out.add(8).readS32(); lh = out.add(12).readS32(); lp = out.add(16).readS32();
            Unlock(surf);
        } catch (e) { log('mmwatch lock FAILED (' + why + '): ' + e); return; }
        if (base.isNull() || lp <= 0 || lh <= 0) { log('mmwatch arm SKIPPED: bad lock dims'); return; }
        // center pixel — likely land (written by any full re-render).
        const off = ((lh >> 1) * lp) + ((lw >> 1) * 4);
        const addr = base.add(off);
        let cur = '?';
        try { cur = '0x' + (addr.readU32() >>> 0).toString(16); } catch (_) {}
        try {
            api.set(addr, 4, 'w');
            g_mm_watch_widget = widget;
            g_mm_watch_addr = addr;
            g_mm_watch_armed = true;
            log('minimap PIXWATCH armed (' + why + ', api=' + api.kind + ') surf=' + gva(surf) +
                ' base=' + base + ' ' + lw + 'x' + lh + ' pitch=' + lp +
                ' centerByte=' + addr + ' cur=' + cur + ' frame=' + g_manual_frame_counter);
        } catch (e) { log('mmwatch arm FAILED (' + why + '): ' + e); }
    }

    // FUN_0059ceb0 (the build) fires once at town-load and is the minimap's own
    // display-surface builder (verified: its +0x94 == the on-screen composite
    // source). Arm the pixel watchpoint at onLeave — teal is now in the buffer,
    // so the first subsequent write is the green live-terrain renderer.
    Interceptor.attach(rva(0x0059ceb0), {
        onEnter: function () { try { this.mmw = this.context.ecx; } catch (_) { this.mmw = null; } },
        onLeave: function () {
            if (!this.mmw || this.mmw.isNull()) return;
            const w = this.mmw;
            const rd = (o) => { try { return w.add(o).readS32(); } catch (_) { return null; } };
            try { g_mm_disp_surf = w.add(0x94).readU32() | 0; } catch (_) {}
            // Dump the outer minimap surface struct + collect inner pointers so
            // arg-match catches draws/blits to the resolved D3D/DDraw surface.
            try {
                const surf = ptr(g_mm_disp_surf >>> 0);
                const words = [];
                g_mm_surfs = [g_mm_disp_surf >>> 0];
                for (let i = 0; i < 0x40; i++) {
                    let v = 0; try { v = surf.add(i * 4).readU32() >>> 0; } catch (_) {}
                    words.push('0x' + v.toString(16));
                    if (v >= 0x10000 && v < 0x80000000 &&
                        g_mm_surfs.indexOf(v) < 0) g_mm_surfs.push(v);
                }
                send({kind: 'mmsurf', frame: g_manual_frame_counter,
                      surf: '0x' + (g_mm_disp_surf >>> 0).toString(16),
                      w: (function(){try{return surf.add(0x20).readU16();}catch(_){return -1;}})(),
                      h: (function(){try{return surf.add(0x22).readU16();}catch(_){return -1;}})(),
                      words: words, matchset: g_mm_surfs.map(x => '0x' + x.toString(16)),
                      t_ms: nowMs()});
                log('minimap SURF struct dumped, matchset=' +
                    JSON.stringify(g_mm_surfs.map(x => '0x' + x.toString(16))));
            } catch (e) { log('minimap SURF dump err: ' + e); }
            log('minimap BUILD@FUN_0059ceb0 obj=' + gva(w) + ' +0x98(compX)=' + rd(0x98) +
                ' +0x14(panX)=' + rd(0x14) + ' +0x94=0x' +
                (function(){try{return(w.add(0x94).readU32()>>>0).toString(16);}catch(_){return '?';}})() +
                ' frame=' + g_manual_frame_counter);
            // Install the 3D-render census HERE (not lazily at the first
            // SetRenderDest): the DLL is loaded by town-load so the sgl_* slots
            // are resolved, and this fires right after the placeholder build —
            // BEFORE the one-time green live-terrain render we're trying to
            // catch. (Lazy install at the first dest-bind missed an early
            // render.) g_mm_disp_surf is set just above so arg-match works.
            installMinimap3dCensus();
            // pm47b probe: dump the BUILT display surface bytes (the
            // post-build state: colorize 0 + .aim middle + colorize 1, no
            // box/markers yet) so the .aim displayed-transform question is
            // answerable offline (build output vs draw-time effect).
            if (!g_minimap_disp_done) {
                try {
                    const surf = this.mmw.add(0x94).readPointer();
                    if (surf && !surf.isNull()) {
                        const out = Memory.alloc(64);
                        Lock(surf, out, 1);
                        const base = out.readPointer();
                        const lw = out.add(8).readS32(), lh = out.add(12).readS32(),
                              lp = out.add(16).readS32();
                        let blob = null;
                        if (!base.isNull() && lp > 0 && lh > 0)
                            blob = base.readByteArray(lh * lp);
                        Unlock(surf);
                        if (blob) {
                            g_minimap_disp_done = true;
                            send({kind: 'mmdisp', frame: g_manual_frame_counter,
                                  w: lw, h: lh, pitch: lp, t_ms: nowMs()}, blob);
                            log('minimap DISPLAY surface dumped ' + lw + 'x' + lh +
                                ' pitch=' + lp + ' (' + (lh * lp) + ' B)');
                        }
                    }
                } catch (e) { log('minimap DISPLAY dump err: ' + e); }
            }
            if (g_mm_watch_armed) return;
            armOnSurfacePixels(w, 'build');
        },
    });

    // FUN_004b58c0 = generic container-view render dispatcher: SetRenderDest(arg0)
    // then for each child draw child->vtable[0x9c]. When arg0 == the minimap
    // display surface, those children ARE the live green-terrain renderers.
    // Enumerate them once (child ptr + vtable + vtable[0x9c] draw fn).
    let g_mm_children_done = false;
    Interceptor.attach(rva(0x004b58c0), {
        onEnter: function (args) {
            if (g_mm_children_done || !g_mm_disp_surf) return;
            const D = g_mm_disp_surf | 0;
            let ctx; try { ctx = this.context; } catch (_) { return; }
            const ecxv = ctx.ecx.toInt32() | 0, edxv = ctx.edx.toInt32() | 0;
            let a0 = 0, a1 = 0;
            try { a0 = args[0].toInt32() | 0; a1 = args[1].toInt32() | 0; } catch (_) {}
            // param_1 (the SetRenderDest target) may be in EDX (fastcall) or on
            // the stack — match whichever equals the disp surface. ECX = this
            // (the container view whose children we enumerate).
            if (a0 !== D && a1 !== D && edxv !== D) return;
            log('minimap b58c0 HIT ecx=0x' + (ecxv>>>0).toString(16) + ' edx=0x' +
                (edxv>>>0).toString(16) + ' a0=0x' + (a0>>>0).toString(16) +
                ' a1=0x' + (a1>>>0).toString(16) + ' disp=0x' + (D>>>0).toString(16));
            let ecx = ctx.ecx;
            if (!ecx || ecx.isNull()) return;
            g_mm_children_done = true;
            const rd = (p, o) => { try { return p.add(o).readU32() >>> 0; } catch (_) { return 0; } };
            const count = rd(ecx, 0xc0);          // in_ECX[0x30]
            const sel   = rd(ecx, 0xd4) | 0;       // in_ECX[0x35] (selected/highlight)
            const base  = ecx.add(0x94);           // in_ECX[0x25] child array, stride 0x10
            const kids = [];
            for (let i = 0; i < count && i < 32; i++) {
                const ent = base.add(i * 0x10);
                const child = rd(ent, 0);
                if (!child) continue;
                const cp = ptr(child);
                const vt = rd(cp, 0);
                const draw9c = vt ? rd(ptr(vt), 0x9c) : 0;
                const presdc = vt ? rd(ptr(vt), 0xdc) : 0;
                kids.push({i: i, child: gva(cp), vt: gva(ptr(vt)),
                           draw_9c: gva(ptr(draw9c)), pres_dc: gva(ptr(presdc)),
                           ox: rd(ent, 4) | 0, oy: rd(ent, 8) | 0});
            }
            send({kind: 'mmkids', frame: g_manual_frame_counter,
                  container: gva(ecx), count: count, sel: sel, kids: kids, t_ms: nowMs()});
            log('minimap CHILDREN container=' + gva(ecx) + ' count=' + count +
                ' sel=' + sel + ' kids=' + JSON.stringify(kids));
        },
    });
    // NB: the 3D-render census is installed lazily from the SetRenderDest hook
    // on the first minimap-dest bind — at agent init (here) the ddraw_Dll.dll
    // sgl_* fn-pointer slots are still NULL, so hooking them would no-op.
}

// Hook the high-level SGL draw + camera/clipper entries (resolved DLL fn
// pointers, read from their EXE .data slots) and log each call that fires
// while the minimap display surface is the active render target. This is the
// decisive probe for "how is the steady-state green minimap drawn": it names
// the SGL primitive(s) the EXE submits into the minimap RT and the camera /
// clipper / world it binds first. Gated on g_mm_dest_active (set in the
// SetRenderDest hook) so 99.99% of non-minimap calls early-return cheaply.
function installMinimap3dCensus() {
    if (g_mm_census_installed) return;
    g_mm_census_installed = true;
    // Surface dims if a handle looks like an SGL surface (w@+0x20,h@+0x22).
    const dims = function (v) {
        if ((v >>> 0) < 0x10000) return null;
        try {
            const p = ptr(v >>> 0);
            return p.add(0x20).readU16() + 'x' + p.add(0x22).readU16() +
                   ' bpp' + p.add(0x24).readU8() + ' f' + p.add(0x25).readU8();
        } catch (_) { return null; }
    };

    // ── Active-clipper tracker (the real 3D render target) ────────────────
    // sgl_SetActiveClipper thunk (EXE 0x4bb780, always present). Track the
    // active clipper; on first sight of each distinct clipper, dump its 0x70
    // struct and scan for the minimap surface ptr — that clipper IS the
    // minimap's 3D render target, so subsequent draws under it are the live
    // green terrain we're hunting.
    Interceptor.attach(rva(0x004bb780), {
        onEnter: function (a) {
            let c = 0; try { c = a[0].toInt32() | 0; } catch (_) {}
            g_active_clipper = c;
            if (!c || (c >>> 0) < 0x10000) return;
            if (g_clippers_seen[c >>> 0]) return;
            g_clippers_seen[c >>> 0] = true;
            const cp = ptr(c >>> 0);
            const words = [];
            let backsMM = false;
            for (let i = 0; i < 0x1c; i++) {
                let w = 0; try { w = cp.add(i * 4).readU32() >>> 0; } catch (_) {}
                words.push('0x' + w.toString(16));
                if (g_mm_disp_surf && w === (g_mm_disp_surf >>> 0)) backsMM = true;
            }
            if (backsMM && !g_mm_clipper) {
                g_mm_clipper = c;
                log('minimap CLIPPER identified = 0x' + (c >>> 0).toString(16) +
                    ' (backs surf 0x' + (g_mm_disp_surf >>> 0).toString(16) + ')');
            }
            send({kind: 'mmclip', frame: g_manual_frame_counter,
                  clipper: '0x' + (c >>> 0).toString(16), backsMM: backsMM,
                  words: words, t_ms: nowMs()});
        },
    });

    // ── Green-flip sampler ────────────────────────────────────────────────
    // Pin the exact frame the minimap surface goes teal→green by Locking it at
    // each frame boundary (fn_end_of_frame, post-render) and computing a coarse
    // mean RGB. Logs only on significant change — localises WHEN the render
    // happens so we can correlate it with the SGL calls of that frame.
    try {
        const Lock   = new NativeFunction(rva(0x004bbb00), 'void', ['pointer','pointer','int']);
        const Unlock = new NativeFunction(rva(0x004bbb10), 'void', ['pointer']);
        let lastKey = null;
        Interceptor.attach(rva(0x004b8ff0), {
            onEnter: function () {
                if (!g_mm_disp_surf) return;
                let r = 0, g = 0, b = 0, lw = 0, lh = 0, lp = 0, ok = false;
                try {
                    const surf = ptr(g_mm_disp_surf >>> 0);
                    const out = Memory.alloc(64);
                    Lock(surf, out, 3);
                    const base = out.readPointer();
                    lw = out.add(8).readS32(); lh = out.add(12).readS32();
                    lp = out.add(16).readS32();
                    if (!base.isNull() && lp > 0 && lh > 0 && lw > 0) {
                        let n = 0;
                        // coarse 16x16 grid mean
                        for (let yy = 0; yy < 16; yy++) {
                            const py = ((yy * lh / 16) | 0) * lp;
                            for (let xx = 0; xx < 16; xx++) {
                                const px = base.add(py + ((xx * lw / 16) | 0) * 4);
                                b += px.readU8(); g += px.add(1).readU8();
                                r += px.add(2).readU8(); n++;
                            }
                        }
                        if (n) { r = (r / n) | 0; g = (g / n) | 0; b = (b / n) | 0; ok = true; }
                    }
                    Unlock(surf);
                } catch (_) {}
                if (!ok) return;
                const key = r + ',' + g + ',' + b;
                if (key === lastKey) return;
                lastKey = key;
                send({kind: 'mmcolor', frame: g_manual_frame_counter,
                      rgb: [r, g, b], wh: [lw, lh], t_ms: nowMs()});
                log('minimap MEAN rgb=' + key + ' frame=' + g_manual_frame_counter);
            },
        });
    } catch (e) { log('minimap green-flip sampler install err: ' + e); }

    let hooked = 0;
    for (const rec of MM_SGL_CENSUS) {
        const slot = rec[0], name = rec[1], nargs = rec[2];
        let fn;
        try { fn = rva(slot).readPointer(); } catch (_) { continue; }
        if (!fn || fn.isNull()) { log('mm3d slot ' + name + ' unresolved'); continue; }
        try {
        Interceptor.attach(fn, {
            onEnter: function (a) {
                if (g_mm3d_count >= MM3D_EVENT_CAP) return;
                const n = nargs || 0;
                // Cheap first pass: raw ints + does any arg hit the mm surf set
                // (outer handle or any inner D3D/DDraw surface pointer)?
                const raw = [];
                let argMatch = false;
                for (let i = 0; i < n; i++) {
                    let r = 0; try { r = a[i].toInt32() | 0; } catch (_) {}
                    raw.push(r);
                    if (g_mm_surfs.indexOf(r >>> 0) >= 0) argMatch = true;
                }
                // Fire if: the minimap clipper is the active 3D target, OR an
                // argument is the minimap surface (a GPU blit/copy into it), OR
                // (fallback before the clipper is identified) the dest window.
                const active = argMatch ||
                               (g_mm_clipper && g_active_clipper === g_mm_clipper) ||
                               (!g_mm_clipper && g_mm_dest_active);
                if (!active) return;
                g_mm3d_count++;
                const argv = [], argd = [];
                for (let i = 0; i < n; i++) {
                    argv.push('0x' + (raw[i] >>> 0).toString(16));
                    let f = null; try { f = a[i].readFloat(); } catch (_) {}
                    argd.push((f !== null && isFinite(f)) ? f : null);
                    const d = dims(raw[i]); if (d) argd[i] = d;
                }
                send({kind: 'mm3d', name: name, frame: g_manual_frame_counter,
                      n: g_mm3d_count, clipper: '0x' + (g_active_clipper >>> 0).toString(16),
                      argMatch: argMatch, args: argv, argd: argd,
                      ret: gva(this.returnAddress), t_ms: nowMs()});
                log('mm3d ' + name + ' frame=' + g_manual_frame_counter +
                    ' clip=0x' + (g_active_clipper >>> 0).toString(16) +
                    ' args=' + JSON.stringify(argv) + ' ret=' + gva(this.returnAddress));
            },
        });
        hooked++;
        } catch (e) { log('mm3d hook SKIP ' + name + ' @' + fn + ': ' + e); }
    }
    log('minimap 3D census: hooked ' + hooked + '/' + MM_SGL_CENSUS.length +
        ' SGL draw/camera entries + active-clipper tracker');
}

// ─── Text-draw trace (M2 top-bar / panel text) ──────────────────────────
// Log every EXE-side text draw with its full render state. All engine text
// flows through the sgl_DrawText thunk (FUN_004bb3e0 — 920 static call
// sites), so one hook sees everything. Companion state hooks track the
// current font / constant-color / text-mode / render-dest so each event is
// self-contained. The event's `ret` is the EXE routine issuing the draw —
// i.e. the text-layout function to RE for the port.
//   {kind:'text', frame, x, y, str, font (slot idx or handle), color,
//    mode, dest, ret}
// Font handle → slot index via the 6-slot font table at &DAT_006dcd28
// (stride 0xa8; handle at slot+0x98 — see findings/sgl-renderer.md
// §"Font loader").
let g_text_trace_enabled = false;
let g_text_in_game       = false;
let g_text_from_frame    = 0x7fffffff;  // --text-trace-from-frame override
let g_text_event_count   = 0;
let g_text_cur_font      = 0;     // last sgl_SetFont arg (raw handle)
let g_text_cur_color     = 0;     // last sgl_SetConstantColor ARGB
let g_text_cur_mode      = -1;    // last sgl_SetTextMode arg
let g_text_cur_dest      = -99;   // last sgl_SetRenderDest idx
const TEXT_EVENT_CAP     = 40000;
const FONT_TABLE_VA      = 0x006dcd28;  // &DAT_006dcd28, 6 slots × 0xa8 B
const FONT_SLOT_STRIDE   = 0xa8;
const FONT_SLOT_HANDLE   = 0x98;        // font handle offset inside a slot

function textTraceActive() {
    return g_text_trace_enabled &&
           (g_text_in_game || g_manual_frame_counter >= g_text_from_frame) &&
           g_text_event_count < TEXT_EVENT_CAP;
}

// Resolve a raw sgl font handle to its engine font-slot index (0..5), or
// return the raw handle as hex when it isn't one of the 6 slots.
function textFontLabel(handle) {
    if (!handle) return null;
    try {
        for (let i = 0; i < 6; i++) {
            const h = rva(FONT_TABLE_VA + i * FONT_SLOT_STRIDE +
                          FONT_SLOT_HANDLE).readU32();
            if (h === (handle >>> 0)) return i;
        }
    } catch (_) {}
    return '0x' + (handle >>> 0).toString(16);
}

function installTextTrace() {
    // sgl_SetFont(font_handle) — track current font.
    Interceptor.attach(rva(0x004bb8f0), {
        onEnter: function (a) { g_text_cur_font = a[0].toInt32(); },
    });
    // sgl_SetConstantColor(argb) — track current color (also modulates text).
    Interceptor.attach(rva(0x004bb870), {
        onEnter: function (a) { g_text_cur_color = a[0].toInt32(); },
    });
    // sgl_SetTextMode(mode) — track.
    Interceptor.attach(rva(0x004bba10), {
        onEnter: function (a) { g_text_cur_mode = a[0].toInt32(); },
    });
    // sgl_SetRenderDest(idx) — track (independent of the minimap trace's
    // tracker; double-attach on the same VA is fine if both are enabled).
    Interceptor.attach(rva(0x004bb9b0), {
        onEnter: function (a) { g_text_cur_dest = a[0].toInt32(); },
    });
    // sgl_DrawText(x, y, str) — the event.
    Interceptor.attach(rva(0x004bb3e0), {
        onEnter: function (a) {
            if (!textTraceActive()) return;
            let s = null;
            try { s = a[2].readAnsiString(); } catch (_) {}
            g_text_event_count++;
            send({kind: 'text', frame: g_manual_frame_counter,
                  x: a[0].toInt32(), y: a[1].toInt32(), str: s,
                  font: textFontLabel(g_text_cur_font),
                  color: '0x' + (g_text_cur_color >>> 0).toString(16),
                  mode: g_text_cur_mode, dest: g_text_cur_dest,
                  ret: gva(this.returnAddress), t_ms: nowMs()});
        },
    });
    log('text_trace: hooked DrawText/SetFont/SetConstantColor/SetTextMode/' +
        'SetRenderDest (cap ' + TEXT_EVENT_CAP + ')');
}

// ─── CAnimButton anim-program trace (--animbtn-trace) ────────────────────
// Hooks the two CAnimButton anim-state setters (both __thiscall, Ghidra-
// visible — unlike the gap-fn Draw/stepper they sit next to):
//   0x4af740 PlayAnim(col, total_ms, start_frame, repeat, force)
//       — period(+0xd0) is DERIVED: total_ms / (framecount(col) · repeat);
//         if an anim is live and !force, the program is QUEUED
//         ({+0xb8,+0xc0,+0xc4}) for the stepper's wrap to pick up.
//   0x4af970 SetStaticFrame(frame) — kills any anim, pins one frame.
// One event each, with `this` (the widget instance), the raw args, the
// virtual clock DAT_006dccf8 and the issuing EXE ret — enough to recover
// every widget's anim period + phase (pm45: the coin glint).
let g_animbtn_trace_enabled = false;
const ANIMBTN_VCLOCK_VA = 0x006dccf8;

function installAnimBtnTrace() {
    const vclk = () => { try { return rva(ANIMBTN_VCLOCK_VA).readU32(); }
                         catch (_) { return -1; } };
    Interceptor.attach(rva(0x004af740), {
        onEnter: function () {
            const esp = this.context.esp;
            send({kind: 'animbtn', ev: 'play',
                  obj: '0x' + this.context.ecx.toString(16),
                  col:      esp.add(4).readU32(),
                  total_ms: esp.add(8).readU32(),
                  start:    esp.add(12).readU32(),
                  repeat:   esp.add(16).readU32(),
                  force:    esp.add(20).readU8(),
                  vclock: vclk(), frame: g_manual_frame_counter,
                  ret: gva(this.returnAddress), t_ms: nowMs()});
        },
    });
    Interceptor.attach(rva(0x004af970), {
        onEnter: function () {
            const esp = this.context.esp;
            send({kind: 'animbtn', ev: 'static',
                  obj: '0x' + this.context.ecx.toString(16),
                  frame_idx: esp.add(4).readU32(),
                  vclock: vclk(), frame: g_manual_frame_counter,
                  ret: gva(this.returnAddress), t_ms: nowMs()});
        },
    });
    log('animbtn_trace: hooked PlayAnim(0x4af740) + SetStaticFrame(0x4af970)');
}

// ─── Water-bake trace (M3: pin retail's terrain-bake water tint) ───────
// pm71 localized the coastal-water teal (vs the port's gray) to retail's
// town-load terrain BAKE (a one-time composite into a 32-bit offscreen) —
// see findings/water-desaturation.md. Two opens it leaves: (a) is the
// loaded water asset itself gray (matching the port) with a runtime tint
// applied at bake time, or (b) does retail load an already-teal variant?
// And if (a), what's the exact tint op (so the port fix is exact, not the
// finding's empirical +5R/+33G/+29B approximation)?
//
// Answers both in one capture:
//   1. Texture-load dump: hook the SGL DLL's loader exports onLeave; any
//      loaded filename matching /wasser/i gets its surface struct read back
//      (w,h,bpp,flags + the +0x1c palette pointer's first 64 entries —
//      ddraw-dll.md's documented surface layout) → 'water_tex_load'. A gray
//      dump here proves (a) (matches the port's already-confirmed gray
//      SGL-decoded palette); teal proves (b) (or a load-time recolor).
//      Every OTHER loaded filename is also logged (name-only, capped) as a
//      fallback in case the live filename doesn't contain "wasser".
//   2. Blit-time state: track the bound SetRenderSource / SetConstantColor
//      (the EXE thunks the SIMOBJ tracker already proves safe to
//      double-attach) and, once a water handle is known, dump the first
//      few DrawBitmapRect/StretchBitmapRect calls that bind it — the
//      constant-color at those calls is the candidate tint operand if (a)
//      holds.
let g_water_bake_trace_enabled = false;
let g_water_bake_texhook_done  = false;
const g_water_handles    = {};  // handle (u32) -> filename (matched /wasser/i)
const g_water_pal_dumped = {};  // handle -> true once its palette is dumped
let g_water_cur_src      = 0;   // last sgl_SetRenderSource arg
let g_water_cur_color    = 0xffffffff; // last sgl_SetConstantColor arg
let g_water_blit_count   = 0;
let g_water_name_count   = 0;
let g_water_lock_count   = 0;
let g_water_wide_count   = 0;
let g_water_cur_dest     = -99;  // last sgl_SetRenderDest arg
const WATER_BLIT_CAP = 30;
// pm73: 500 was eaten entirely by the town-load burst's first 2 frames
// (336-337) — never reaching far enough to identify the source handle a
// newly-found periodic stretch (ret 0x58680e, FUN_005866a0, a tiling/
// wraparound background renderer) binds, which the wide trace's src-handle
// cross-reference came up empty for. Raised an order of magnitude.
const WATER_NAME_CAP = 5000;
const WATER_LOCK_CAP = 60;
// pm73: widened past the original 336-340 bake window (a first-display-only
// finalize pass could land at/after the INGAME@339 transition) and filtered
// to dest>0 (offscreen RTs only — screen sentinels are -1/-3/-4) so the cap
// isn't eaten by ordinary per-frame screen draws, which is what happened to
// the original unfiltered [336,340] capture (hit the 3000 cap in just 5
// frames, almost entirely dest<=0 noise). The bake itself turned out to be
// LONGER than the original [336,340] assumption — re-running with LO bumped
// to 340 still hit a 3000 cap by frame 345, all still the known, already-
// exonerated draw_layer (ret=0x586693) tile path, just continuing past 339.
// So the cap is raised an order of magnitude instead of chasing the bake's
// true end frame-by-frame: one run, full [336,420] span, enough budget to
// see the bake through to its actual end AND whatever comes after.
const WATER_WIDE_CAP = 40000;
const WATER_WIDE_FRAME_LO = 336, WATER_WIDE_FRAME_HI = 420;

function installWaterBakeTexHook() {
    if (g_water_bake_texhook_done) return;
    const sgl = Process.findModuleByName(SGL_DLL_NAME);
    if (!sgl) return;   // not loaded yet — retry next frame tick
    g_water_bake_texhook_done = true;
    let nhooked = 0;
    ['sgl_LoadMemoryTexture', 'sgl_LoadTexture', 'sgl_LoadTextureFromMem']
    .forEach(function (name) {
        const exp = sgl.findExportByName(name);
        if (!exp) return;
        nhooked++;
        Interceptor.attach(exp, {
            onEnter: function (a) {
                try { this.wb_name = a[0].readAnsiString(); }
                catch (_) { this.wb_name = null; }
            },
            onLeave: function (ret) {
                if (!g_water_bake_trace_enabled || !this.wb_name) return;
                const h = ret.toUInt32() >>> 0;
                if (h === 0) return;
                if (g_water_name_count < WATER_NAME_CAP) {
                    g_water_name_count++;
                    send({kind: 'water_load_name', fn: name, name: this.wb_name,
                          handle: '0x' + h.toString(16),
                          frame: g_manual_frame_counter, t_ms: nowMs()});
                }
                if (!/wasser/i.test(this.wb_name)) return;
                g_water_handles[h] = this.wb_name;
                try {
                    const surf = ptr('0x' + h.toString(16));
                    const w = surf.add(0x20).readU16(), hh = surf.add(0x22).readU16();
                    const bpp = surf.add(0x24).readU8();
                    const flags = surf.add(0x34).readU32() >>> 0;
                    const palp = surf.add(0x1c).readPointer();
                    const pal = [];
                    if (!palp.isNull()) {
                        for (let i = 0; i < 64; i++) {
                            pal.push(palp.add(i * 4).readU32() >>> 0);
                        }
                    }
                    send({kind: 'water_tex_load', fn: name, name: this.wb_name,
                          handle: '0x' + h.toString(16), w: w, h: hh, bpp: bpp,
                          flags: '0x' + flags.toString(16), palp: palp.toString(),
                          pal: pal, frame: g_manual_frame_counter, t_ms: nowMs()});
                    log('water_bake: LOADED ' + this.wb_name + ' handle=0x' +
                        h.toString(16) + ' ' + w + 'x' + hh + ' bpp=' + bpp +
                        ' pal[0..3]=' + pal.slice(0, 4).map(function (x) {
                            return '0x' + x.toString(16);
                        }).join(','));
                } catch (e) { err('water_bake.texload', e.message); }
            },
        });
    });
    log('water_bake: texture-load hooks installed (' + nhooked + ' loaders)');
}

function installWaterBakeBlitTrace() {
    // sgl_SetRenderSource(handle) thunk — track the bound source (double-
    // attach on an already-hooked VA is safe; SIMOBJ/minimap/text each do
    // their own independent tracking of the same thunks).
    Interceptor.attach(rva(SIMOBJ_SRC_VA), {
        onEnter: function (a) {
            if (g_water_bake_trace_enabled) g_water_cur_src = a[0].toInt32() >>> 0;
        },
    });
    // sgl_SetConstantColor(argb) thunk — track the bound tint.
    Interceptor.attach(rva(SIMOBJ_COLOR_VA), {
        onEnter: function (a) {
            if (g_water_bake_trace_enabled) g_water_cur_color = a[0].toInt32() >>> 0;
        },
    });
    function onDraw(kindName, nargs) {
        return function (a) {
            if (!g_water_bake_trace_enabled) return;
            if (g_water_blit_count >= WATER_BLIT_CAP) return;
            if (!(g_water_cur_src in g_water_handles)) return;
            g_water_blit_count++;
            const raw = [];
            for (let i = 0; i < nargs; i++) raw.push(a[i].toInt32());
            // Global blend-mode byte (blit_source_probe.py's G_BLEND,
            // ddraw_Dll.dll+0x8d085) — the dispatch fn (FUN_05014050)'s
            // very first branch is on this byte (cl==1 is the only path
            // that reaches the flags-bit tests at all; land's confirmed
            // case 12 measured blend=1). Cheap global read, every call —
            // not per-handle like the palette, since it's process state,
            // not a property of the bound surface.
            let blend;
            try {
                const sgl = Process.findModuleByName(SGL_DLL_NAME);
                if (sgl) blend = sgl.base.add(0x8d085).readU8();
            } catch (e) { err('water_bake.blend', e.message); }
            // The load-time palette read (installWaterBakeTexHook) found
            // +0x1c still NULL — the palette isn't wired up on the surface
            // object itself even once bound+drawn (verified). Fall back to
            // the GLOBAL "active palette" pointer render-565-quantization.md
            // and blit_source_probe.py read for the port's terrain kernel
            // (ddraw_Dll.dll-relative RVA 0x8d034) — the kernel's actual
            // source of truth. Once per distinct handle.
            let pal, palSrc, flags, b37, bpp;
            if (!g_water_pal_dumped[g_water_cur_src]) {
                g_water_pal_dumped[g_water_cur_src] = true;
                try {
                    const surf = ptr('0x' + g_water_cur_src.toString(16));
                    // blit_source_probe.py (pm69) read these same three
                    // fields (+0x24 bpp, +0x34 flags, +0x37 selector) at the
                    // dispatch site and found land's confirmed-faithful case
                    // 12 always carries flags=0x1030027/b37=1/bpp=1. Reading
                    // them here — at the EXE-side DrawBitmapRect/Stretch
                    // thunk, already proven safe to hook — gives the same
                    // comparison point for water WITHOUT touching the SGL
                    // DLL's internal dispatch jmp (ddraw_Dll.dll+0x14219):
                    // hooking that address directly crashed retail outright
                    // (process-terminated within ~1 frame of install, both
                    // eagerly at SGL-DLL-load and frame-gated at 330 — see
                    // water-desaturation.md pm73). If water's blit-time
                    // (flags, b37, bpp) matches land's, that's strong
                    // evidence for the same dispatch case without needing
                    // the unsafe live read of eax at the switch itself.
                    bpp = surf.add(0x24).readU8();
                    flags = surf.add(0x34).readU32() >>> 0;
                    b37 = surf.add(0x37).readU8();
                    let palp = surf.add(0x1c).readPointer();
                    palSrc = 'src+0x1c';
                    if (palp.isNull()) {
                        const sgl = Process.findModuleByName(SGL_DLL_NAME);
                        if (sgl) {
                            palp = sgl.base.add(0x8d034).readPointer();
                            palSrc = 'DAT_0506e980-global(0x8d034)';
                        }
                    }
                    if (!palp.isNull()) {
                        pal = [];
                        for (let i = 0; i < 64; i++) {
                            pal.push(palp.add(i * 4).readU32() >>> 0);
                        }
                    }
                } catch (e) { err('water_bake.blitpal', e.message); }
            }
            send({kind: 'water_blit', draw: kindName, n: g_water_blit_count,
                  src: '0x' + g_water_cur_src.toString(16),
                  name: g_water_handles[g_water_cur_src],
                  color: '0x' + (g_water_cur_color >>> 0).toString(16),
                  blend: blend,
                  bpp: bpp, flags: (flags === undefined) ? undefined : ('0x' + flags.toString(16)),
                  b37: b37, pal: pal, palSrc: palSrc, args: raw,
                  frame: g_manual_frame_counter,
                  ret: gva(this.returnAddress), t_ms: nowMs()});
        };
    }
    // sgl_DrawBitmapRect(sx, sy, dx, dy, w, h)
    Interceptor.attach(rva(SIMOBJ_DRAWRECT_VA), {onEnter: onDraw('draw', 6)});
    // sgl_StretchBitmapRect(sx, sy, dx, dy, sw, sh, dw, dh)
    Interceptor.attach(rva(0x004bba80), {onEnter: onDraw('stretch', 8)});
    // sgl_LockTexture(this, out_struct, mode) — CPU lock probe, bake window
    // only. The minimap colorizer (FUN_0059ca00) proves this engine
    // sometimes paints terrain via CPU Lock+poke rather than GPU blits; with
    // the load-time palette confirmed gray and the tile-blit constant-color
    // confirmed white (both checked above), a CPU tint pass on the baked
    // offscreen (~996x982) is the next candidate. Same thunk + out-struct
    // layout as installMinimapBlitTrace's "Build LockTexture probe".
    Interceptor.attach(rva(0x004bbb00), {
        onEnter: function (a) {
            if (!g_water_bake_trace_enabled) return;
            if (g_water_lock_count >= WATER_LOCK_CAP) return;
            const f = g_manual_frame_counter;
            if (f < 300 || f > 400) return;   // bake window only
            this.wl_out = a[1];
            this.wl_surf = a[0];   // the surface sub-object being locked
        },
        onLeave: function () {
            if (!this.wl_out) return;
            g_water_lock_count++;
            try {
                const o = this.wl_out;
                const w = o.add(8).readS32(), h = o.add(12).readS32(),
                      pitch = o.add(16).readS32();
                // Identify WHICH object owns this lock — fcn_005861c0 (the
                // shared "call vtable[0x34] then Lock(this+0x34,...)" clear
                // helper, pm72) is polymorphic: the SAME ret=0x5861db fires on
                // more than one surface size in the pm72 data (996x982 the
                // documented terrain bake, but ALSO 516x558, never identified).
                // pm74 round 1 found `surf` is the IDENTICAL object pointer
                // across the 516x558 (frame 337) and 996x982 (frame 338)
                // locks — a REUSED slot, not a fresh alloc. Round 2: read the
                // surface's own vtable ptr + its documented +0x1c palette
                // pointer (render-565-quantization.md / water-desaturation.md
                // pm70: "NULL until first bind") to check whether a STALE
                // palette from the slot's earlier (516x558) use survives the
                // resize into the terrain reuse. All passive reads off an
                // already-known pointer, no new attach — pm73's pattern.
                let surfVtbl = null, palPtr = null;
                try { surfVtbl = gva(this.wl_surf.readPointer()); } catch (e) {}
                try { palPtr = gva(this.wl_surf.add(0x1c).readPointer()); } catch (e) {}
                send({kind: 'water_lock', n: g_water_lock_count, w: w, h: h,
                      pitch: pitch, frame: g_manual_frame_counter, palPtr: palPtr,
                      surf: '0x' + this.wl_surf.toUInt32().toString(16),
                      surfVtbl: surfVtbl,
                      ret: gva(this.returnAddress), t_ms: nowMs()});
            } catch (e) { err('water_bake.lock', e.message); }
        },
    });
    log('water_bake: blit-state hooks installed (cap ' + WATER_BLIT_CAP +
        ', lock-cap ' + WATER_LOCK_CAP + ')');
}

// fcn_005861c0 (the function owning the 996x982 Lock above) turned out to be
// a plain clear-to-black init (Lock mode 3 → write 0xff000000 to every texel
// → Unlock) — NOT a tint. So neither the loaded palette (gray, confirmed),
// nor the tile-blit constant-color (white, confirmed), nor this Lock explain
// the teal. A FillSolidRect-with-blend pass wouldn't bind a "wasser"-named
// source, so installWaterBakeBlitTrace's source-filtered hook is blind to
// it. This unfiltered, frame-windowed trace catches EVERYTHING drawn in the
// [336,339] bake window — including FillSolidRect and any blit bound to a
// non-water source — to find a tint pass that touches the same region.
function installWaterBakeWideTrace() {
    // sgl_SetRenderSource is already tracked into g_water_cur_src by
    // installWaterBakeBlitTrace (always installed alongside this); only
    // SetRenderDest is new here.
    Interceptor.attach(rva(0x004bb9b0), {        // sgl_SetRenderDest
        onEnter: function (a) {
            if (g_water_bake_trace_enabled) g_water_cur_dest = a[0].toInt32();
        },
    });
    // draw_layer (ret 0x586693) is the known, already-exonerated per-tile
    // path (pm72/pm73: white constant-color, case 12, pure-copy kernel,
    // confirmed identical for land and water). pm73's wide capture found it
    // re-fires across MANY more frames than the original [336,339] bake
    // estimate (seen through frame 395 in a 40000-event sample, still ~all
    // draw_layer) — repeated calls into the same already-cleared mechanism
    // add no new information, and at this volume they alone exhaust any cap
    // before the trace can reach a genuinely different routine. Excluded by
    // return address so the budget is reserved for anything else.
    const DRAW_LAYER_RET_VA = rva(0x586693);
    function inWindow(retAddr) {
        const f = g_manual_frame_counter;
        // dest>0 = an offscreen RT (resid 7, the terrain bake target, is one
        // of these); -1/-3/-4 are screen sentinels — pm73 found the original
        // unfiltered capture was almost entirely ordinary per-frame screen
        // draws, burning the whole cap in 5 frames. The bake (and anything
        // that touches its target post-bake) writes into the offscreen, not
        // the screen, so this filter shouldn't lose the candidate we're
        // looking for while cutting the dominant noise.
        return g_water_bake_trace_enabled && g_water_wide_count < WATER_WIDE_CAP &&
               f >= WATER_WIDE_FRAME_LO && f <= WATER_WIDE_FRAME_HI &&
               g_water_cur_dest > 0 &&
               (retAddr === undefined || !retAddr.equals(DRAW_LAYER_RET_VA));
    }
    function emit(op, nargs, a, retAddr) {
        g_water_wide_count++;
        const raw = [];
        for (let i = 0; i < nargs; i++) raw.push(a[i].toInt32());
        send({kind: 'water_wide', op: op, n: g_water_wide_count,
              src: '0x' + g_water_cur_src.toString(16),
              src_name: g_water_handles[g_water_cur_src] || null,
              dest: g_water_cur_dest,
              color: '0x' + (g_water_cur_color >>> 0).toString(16),
              args: raw, frame: g_manual_frame_counter,
              ret: gva(retAddr), t_ms: nowMs()});
    }
    // sgl_DrawBitmapRect(sx, sy, dx, dy, w, h)
    Interceptor.attach(rva(SIMOBJ_DRAWRECT_VA), {
        onEnter: function (a) { if (inWindow(this.returnAddress)) emit('draw', 6, a, this.returnAddress); },
    });
    // sgl_StretchBitmapRect(sx, sy, dx, dy, sw, sh, dw, dh)
    Interceptor.attach(rva(0x004bba80), {
        onEnter: function (a) { if (inWindow(this.returnAddress)) emit('stretch', 8, a, this.returnAddress); },
    });
    // sgl_FillSolidRect(x, y, w, h) — not source-bound; the candidate this
    // trace exists to catch.
    Interceptor.attach(rva(0x004bb430), {
        onEnter: function (a) { if (inWindow(this.returnAddress)) emit('fill', 4, a, this.returnAddress); },
    });
    log('water_bake: wide window trace installed (frames ' +
        WATER_WIDE_FRAME_LO + '-' + WATER_WIDE_FRAME_HI + ', cap ' + WATER_WIDE_CAP + ')');
}

// ─── RPC surface ────────────────────────────────────────────────────────

// ─── live-probe layer (tools/probe_daemon.py) ─────────────────────────
//
// The persistent-session substrate behind the openmare MCP server: a probe
// daemon spawns retail ONCE, keeps this agent alive, and drives the game
// interactively. Mirrors openrecet's probe layer, adapted to Patrician 3's
// mouse-driven input model: instead of a button mask, the probe enqueues
// input OPS (move/click/key) that the drain executes at the fn_frame_limiter
// onLeave point — the exact same var_mouse_x/y-poke + Send/PostMessage path
// the proven trace replay uses (see dispatchRow), so probe input exercises
// identical engine code to a real player's.
//
// Ownership model: while g_probe_active the real keyboard/mouse is suppressed
// (pump filter → WM_NULL) and the probe re-asserts its pinned logical cursor
// every frame. probe_activate(false) hands the game back to the human.
//
// Engine-thread calls: probe_enqueue_call queues {va,args,argt,ret,abi};
// the drain runs them at the pre-pump point on the ENGINE thread — the only
// safe place to call sim-touching functions (an RPC-thread call would race
// the running sim). Results return as {kind:'call_result'} messages.

let g_probe_mode         = false;  // init flag: probe infra resident
let g_probe_active       = false;  // probe owns input (real input suppressed)
let g_probe_ops          = [];     // FIFO [{op,...,gap}] — see probeDrainTick
let g_probe_wait         = 0;      // frames left before the next op runs
let g_probe_calls        = [];     // queued engine-thread calls
let g_probe_call_id      = 0;
let g_probe_ops_done     = 0;
let g_probe_cursor_x     = null;   // pinned logical cursor (0..799 / 0..599)
let g_probe_cursor_y     = null;
let g_probe_real_last_ms = 0;      // probe realtime clock-advance bookkeeping
let g_probe_send_a       = null;   // NativeFunction(user32!SendMessageA)
let g_probe_post_a       = null;   // NativeFunction(user32!PostMessageA)
let g_probe_is_window    = null;   // NativeFunction(user32!IsWindow)
let g_probe_hook_installed = false;

// GAME_WORLD fixed VA (quirk #57) + the field offsets the curated state and
// cheats read. Sources: src/worldtick.h (tick/clockword/counts),
// src/worldstate.c (parallel array pointers), src/trade_op.h (merchant gold
// at +0x000 of each 0x650 record).
const PROBE_GW           = 0x6de4a0;
const PROBE_GW_CLOCKWORD = PROBE_GW + 0x04;   // u32; low u16 = day-of-year-like
const PROBE_GW_OFFCOUNT  = PROBE_GW + 0x08;   // u16 office count
const PROBE_GW_MERCOUNT  = PROBE_GW + 0x0a;   // u16 merchant count
const PROBE_GW_TOWNCOUNT = PROBE_GW + 0x10;   // u32 town count
const PROBE_GW_TICK      = PROBE_GW + 0x14;   // u32; 256/day, 1792/week
const PROBE_GW_TOWNS     = PROBE_GW + 0x68;   // ptr → town[0x9f8 each]
const PROBE_GW_OFFICES   = PROBE_GW + 0x74;   // ptr → office[0x44c each]
const PROBE_GW_MERCHANTS = PROBE_GW + 0x78;   // ptr → merchant[0x650 each]
const PROBE_GW_MSPT0     = PROBE_GW + 0x8d4;  // u32 ms/tick speed-mode 0 (468)
const PROBE_GW_MSPT1     = PROBE_GW + 0x8d8;  // u32 ms/tick speed-mode 1 (2 in-game)
const PROBE_GW_TICKING   = PROBE_GW + 0x914;  // i32 bool; 1 once in-game
const PROBE_PLAYER_IDX   = 0x6dfc14;          // u8 DAT_006dfc14 — local human player's merchant index (src/ships.h:250). NOT 0: merchant 0 is an AI competitor.

// ─── the synced-Operation queue: the universal "do a thing" transport ───────
// Every gameplay mutation is a fixed 0x14-byte (5-dword) record whose first
// dword is an OPCODE. Submit one via OP_SUBMIT(OP_CONTAINER, op_ptr) and the
// engine executes it on the next world step, routing opcode<0xc1 through the
// action switch OP_DISPATCH. See src/op_queue.h + docs/findings/engine-actions.md.
const OP_SUBMIT_VA    = 0x54aa70;   // FUN_0054aa70(container, op_ptr) __thiscall;
                                    // single-player is a lock-free append.
const OP_CONTAINER_VA = 0x6df2f0;   // STATIC_OPERATIONS (the submit container).
const OP_DISPATCH_VA  = 0x535760;   // FUN_00535760(op_ptr /*ECX*/,...) __fastcall
                                    // — the 0x0..0xc0 action switch (opcode=*ECX).

// Dispatch observer state (lazily armed on the first submit_op / arm call): a
// bounded ring of the ops FUN_00535760 actually executed + a never-evicting
// per-opcode count, so a submitted opcode's arrival is provable single-session.
let g_op_observer_installed = false;
let g_op_trace              = [];    // ring of {seq, frame, opcode, w:[5]}
let g_op_counts             = {};    // opcode(dec) -> times dispatched since arm
let g_op_trace_seq          = 0;
const OP_TRACE_CAP          = 128;
// Scratch records kept alive until their submit call drains (a live JS
// reference stops Memory.alloc() from freeing the buffer the engine copies).

// Mouse-button WM_* codes + the MK_* held-button wparam for the DOWN edge.
const PROBE_BTN = {
    left:   {down: 0x201, up: 0x202, dbl: 0x203, mk: 0x0001},
    right:  {down: 0x204, up: 0x205, dbl: 0x206, mk: 0x0002},
    middle: {down: 0x207, up: 0x208, dbl: 0x209, mk: 0x0010},
};

function probeLparamXY(x, y) {
    return (((y & 0xffff) << 16) | (x & 0xffff)) >>> 0;
}

// Current Send/PostMessage target — same two-source priority as the trace
// replay: the class-gated dispatch HWND first, CreateWindowExA fallback.
function probeTarget() {
    if (g_probe_is_window === null) return null;
    if (g_dispatch_hwnd !== null && g_probe_is_window(g_dispatch_hwnd) !== 0)
        return g_dispatch_hwnd;
    if (g_create_hwnd_a !== null && g_probe_is_window(g_create_hwnd_a) !== 0)
        return g_create_hwnd_a;
    return null;
}

// Pin the engine's logical cursor globals and remember the position (the
// drain re-asserts it every frame while the probe is active).
function probePinCursor(x, y) {
    g_probe_cursor_x = x | 0;
    g_probe_cursor_y = y | 0;
    if (g_mouse_x_ptr !== null) {
        g_mouse_x_ptr.writeS32(g_probe_cursor_x);
        g_mouse_y_ptr.writeS32(g_probe_cursor_y);
    }
}

// Execute ONE input op against `target`. Mirrors dispatchRow's proven rules:
// moves are SendMessage (sync — the hover hit-test latches this frame);
// clicks are PostMessage (queued — a reentrant Exit click would start
// teardown mid-frame) unless real input is suppressed, in which case the
// pump filter would eat a posted click too, so they go via SendMessage;
// keyboard is always SendMessage.
function probeExecOp(o, target) {
    let ok = 0, api = '';
    try {
        switch (o.op) {
            case 'move': {
                probePinCursor(o.x, o.y);
                const lp = probeLparamXY(o.x, o.y);
                ok = g_probe_send_a(target, 0x200, 0, lp);
                api = 'globals+SendMessageA';
                break;
            }
            case 'btn': {
                const x = (o.x !== undefined) ? o.x : g_probe_cursor_x;
                const y = (o.y !== undefined) ? o.y : g_probe_cursor_y;
                if (x !== null) probePinCursor(x, y);
                const lp = probeLparamXY(x || 0, y || 0);
                if (g_suppress_real_input) {
                    ok = g_probe_send_a(target, o.msg >>> 0, o.wparam >>> 0, lp);
                    api = 'globals+SendMessageA(suppress)';
                } else {
                    ok = g_probe_post_a(target, o.msg >>> 0, o.wparam >>> 0, lp);
                    api = 'globals+PostMessageA';
                }
                break;
            }
            case 'wheel': {
                // WM_MOUSEWHEEL: wparam hi = signed delta (multiples of 120),
                // lo = MK held; lparam = SCREEN coords, but the engine reads
                // its logical globals, so the pinned client coords suffice.
                const x = (o.x !== undefined) ? o.x : (g_probe_cursor_x || 0);
                const y = (o.y !== undefined) ? o.y : (g_probe_cursor_y || 0);
                probePinCursor(x, y);
                const wp = (((o.delta & 0xffff) << 16) >>> 0);
                ok = g_probe_send_a(target, 0x20a, wp, probeLparamXY(x, y));
                api = 'SendMessageA';
                break;
            }
            case 'key': {
                ok = g_probe_send_a(target, o.msg >>> 0, o.wparam >>> 0,
                                    o.lparam >>> 0);
                api = 'SendMessageA';
                break;
            }
            default:
                err('probeExecOp', 'unknown op ' + o.op);
                return;
        }
    } catch (e) {
        err('probeExecOp', o.op + ': ' + e.message);
        return;
    }
    g_probe_ops_done++;
    send({kind: 'probe_op', op: o.op, msg: o.msg || 0, ok: ok, api: api,
          x: g_probe_cursor_x, y: g_probe_cursor_y,
          seq: g_probe_ops_done, frame: frameNo(), t_ms: nowMs()});
}

// Run every queued engine call at the pre-pump point (engine thread).
function probeRunQueuedCalls() {
    while (g_probe_calls.length > 0) {
        const c = g_probe_calls.shift();
        let ret = null, error = null;
        try {
            const argt = c.argt || [];
            const fn = new NativeFunction(rva(c.va), c.ret || 'int32',
                                          argt, c.abi || 'mscdecl');
            const argv = (c.args || []).map(function (a, i) {
                return (argt[i] === 'pointer')
                    ? ((typeof a === 'string') ? ptr(a) : rva(a))
                    : a;
            });
            ret = fn.apply(null, argv);
            if (ret instanceof NativePointer) ret = ret.toString();
        } catch (e) {
            error = e.message;
        }
        send({kind: 'call_result', id: c.id, ret: ret, err: error,
              frame: frameNo(), t_ms: nowMs()});
    }
}

// Per-frame probe drain — the probe's whole engine-thread footprint.
function probeDrainTick() {
    // Engine-thread calls always run (they don't need input ownership).
    if (g_probe_calls.length > 0) probeRunQueuedCalls();
    // Re-assert the pinned cursor against stray real moves while we own input.
    if (g_probe_active && g_probe_cursor_x !== null && g_mouse_x_ptr !== null) {
        g_mouse_x_ptr.writeS32(g_probe_cursor_x);
        g_mouse_y_ptr.writeS32(g_probe_cursor_y);
    }
    if (g_probe_wait > 0) { g_probe_wait--; return; }
    if (g_probe_ops.length === 0) return;
    const target = probeTarget();
    if (target === null) return;           // retry next frame
    // Execute ops until one asks for a frame gap (so a move+down pair can
    // share a frame when gap=0, but clicks default to a few frames apart).
    while (g_probe_ops.length > 0 && g_probe_wait === 0) {
        const o = g_probe_ops.shift();
        probeExecOp(o, target);
        g_probe_wait = (o.gap | 0);
    }
}

function installProbeHook() {
    if (g_probe_hook_installed) return;
    const u32 = Process.findModuleByName('user32.dll');
    if (!u32) { err('installProbeHook', 'user32.dll not loaded'); return; }
    const sma = u32.findExportByName('SendMessageA');
    const pma = u32.findExportByName('PostMessageA');
    const isw = u32.findExportByName('IsWindow');
    if (!sma || !pma || !isw) {
        err('installProbeHook', 'user32 exports missing'); return;
    }
    g_probe_send_a = new NativeFunction(sma, 'int32',
        ['pointer', 'uint32', 'uint32', 'uint32'], 'stdcall');
    g_probe_post_a = new NativeFunction(pma, 'int32',
        ['pointer', 'uint32', 'uint32', 'uint32'], 'stdcall');
    g_probe_is_window = new NativeFunction(isw, 'int32', ['pointer'], 'stdcall');
    if (g_is_retail_target) {
        g_mouse_x_ptr = rva(ADDR.var_mouse_x);
        g_mouse_y_ptr = rva(ADDR.var_mouse_y);
    }
    g_probe_real_last_ms = Date.now();
    // Attach AFTER installFrameCounterHook so onLeave handlers run in order:
    // counter (frame no + anchorTick) first, then the probe drain.
    Interceptor.attach(rva(ADDR.fn_frame_limiter), {
        onLeave: function () { probeDrainTick(); },
    });
    g_probe_hook_installed = true;
    log('probe hook installed @ fn_frame_limiter onLeave (active=' +
        g_probe_active + ', turbo=' + g_turbo_enabled + ')');
}

// Arm the dispatch observer: a lightweight Interceptor on the action switch
// FUN_00535760 that records every op the engine actually executes. Lazy (only
// armed once ops start flowing) so a plain replay/probe session is unperturbed.
// FUN_00535760 is __fastcall with the 0x14-byte op record in ECX; opcode is its
// first dword. We snapshot the 5 dwords into a bounded ring + bump a per-opcode
// counter so a submit_op's arrival is provable even under a busy AI op stream.
function installOpObserver() {
    if (g_op_observer_installed) return true;
    if (!g_is_retail_target) {
        // The RVA is only meaningful against retail's .text; a drop-in build
        // relocates it. Skip rather than attach at a wrong address.
        err('installOpObserver', 'not retail target — observer not armed');
        return false;
    }
    Interceptor.attach(rva(OP_DISPATCH_VA), {
        onEnter: function (args) {
            try {
                const op = this.context.ecx;   // fastcall arg0 = op record ptr
                const opcode = op.readU32() >>> 0;
                g_op_counts[opcode] = (g_op_counts[opcode] || 0) + 1;
                g_op_trace.push({
                    seq: ++g_op_trace_seq, frame: frameNo(), opcode: opcode,
                    w: [op.readU32() >>> 0, op.add(4).readU32() >>> 0,
                        op.add(8).readU32() >>> 0, op.add(12).readU32() >>> 0,
                        op.add(16).readU32() >>> 0],
                });
                if (g_op_trace.length > OP_TRACE_CAP) g_op_trace.shift();
            } catch (e) { /* never let observation break the sim */ }
        },
    });
    g_op_observer_installed = true;
    log('op dispatch observer armed @ FUN_00535760');
    return true;
}

// Typed read/write at a Ghidra VA (probe read/reads/state/poke).
function probeReadTyped(va, type) {
    const p = rva(va);
    switch (type) {
        case 'u8':  return p.readU8();
        case 'i8':  return p.readS8();
        case 'u16': return p.readU16();
        case 'i16': return p.readS16();
        case 'u32': return p.readU32();
        case 'f32': return p.readFloat();
        case 'f64': return p.readDouble();
        case 'ptr': return p.readPointer().toString();
        default:    return p.readS32();   // 'i32'/'s32'
    }
}

function probeWriteTyped(va, type, val) {
    const p = rva(va);
    switch (type) {
        case 'u8':  p.writeU8(val & 0xff); break;
        case 'i8':  p.writeS8(val | 0); break;
        case 'u16': p.writeU16(val & 0xffff); break;
        case 'i16': p.writeS16(val | 0); break;
        case 'u32': p.writeU32(val >>> 0); break;
        case 'f32': p.writeFloat(+val); break;
        case 'f64': p.writeDouble(+val); break;
        default:    p.writeS32(val | 0); break;
    }
}

// Pointer to merchant record i (GAME_WORLD.merchants + i*0x650), or null.
function probeMerchantPtr(i) {
    const base = rva(PROBE_GW_MERCHANTS).readPointer();
    if (base.isNull()) return null;
    const n = rva(PROBE_GW_MERCOUNT).readU16();
    if (i < 0 || i >= n) return null;
    return base.add(i * 0x650);
}

// The local human player's merchant index (DAT_006dfc14), or 0 as a fallback.
// Dogfood-confirmed 2026-07-10: player = index 36 of 37 (NOT 0 — merchant 0 is
// an AI competitor with ~964k gold vs the player's 30k HUD cash). merchant+0 IS
// gold (player[36]+0 == 29808 == the HUD odometer); merchant+8 (u16) == 0 marks
// the active player (AI have +8 != 0, src/ships.h:257).
function probePlayerIdx() {
    try {
        const i = rva(PROBE_PLAYER_IDX).readU8();
        const n = rva(PROBE_GW_MERCOUNT).readU16();
        return (i < n) ? i : 0;
    } catch (e) { return 0; }
}

// Curated live state — the MCP's game_state. Everything best-effort: fields
// that fault (world not built yet) come back null rather than throwing.
function probeCuratedState() {
    const st = {frame: frameNo(), turbo: g_turbo_enabled,
                probe_active: g_probe_active};
    try {
        const mode      = rva(ADDR.var_game_mode).readU32();
        const subscreen = rva(ADDR.var_subscreen_ptr).readU32();
        st.game_mode = mode;
        st.subscreen = '0x' + subscreen.toString(16);
        st.screen = (mode === 10) ? 'INGAME'
                  : (subscreen !== 0 ? 'SUBSCREEN' : 'MAIN_MENU');
    } catch (e) { st.screen = null; }
    try {
        st.mouse_x = rva(ADDR.var_mouse_x).readS32();
        st.mouse_y = rva(ADDR.var_mouse_y).readS32();
    } catch (e) { /* early boot */ }
    try {
        if (st.game_mode === 10) {
            // VERIFIED live (2026-07-10 harness dogfood): counts, clockword,
            // player gold, AND tick@+0x14 all read correctly off
            // GAME_WORLD@0x6de4a0. tick was CONFIRMED by watching a date
            // rollover: clockword 195→196 came with a +253≈256 tick delta
            // (TICKS_PER_DAY), and tick/256 = a day-count from a ~year-0 epoch
            // (491117 days ≈ 1345y) that with day_of_year=193 reproduces the
            // HUD's "13.Jul 1345". (The value LOOKS like a pointer only
            // because the world heap lives in the same 0x077e____ range.)
            st.tick       = rva(PROBE_GW_TICK).readU32();
            st.day_abs    = Math.floor(st.tick / 256);   // days since epoch
            st.week_phase = st.tick % 1792;              // 0 = week boundary
            st.day_of_year = rva(PROBE_GW_CLOCKWORD).readU32() & 0xffff;
            st.town_count     = rva(PROBE_GW_TOWNCOUNT).readU32();
            st.office_count   = rva(PROBE_GW_OFFCOUNT).readU16();
            st.merchant_count = rva(PROBE_GW_MERCOUNT).readU16();
            // gold = the HUMAN PLAYER's cash (merchant DAT_006dfc14 + 0), NOT
            // merchant 0 (an AI competitor). Dogfooded 2026-07-10: player idx 36,
            // player[36]+0 == 29808 == the HUD odometer; merchant 0 read ~964k.
            const pidx = probePlayerIdx();
            st.player_idx = pidx;
            const pm = probeMerchantPtr(pidx);
            if (pm !== null) st.gold = pm.readS32();
            // UNVERIFIED: worldtick.h's ms_per_tick@+0x8d8 / ticking@+0x914
            // both read 0 live while the sim is demonstrably running (clockword
            // advancing) — those two offsets don't match the live object.
            // Exposed raw so a future probe can pin them; not trusted.
            st.tick_raw = {
                ms_per_tick_0x8d8: rva(PROBE_GW_MSPT1).readU32(),
                ticking_0x914: rva(PROBE_GW_TICKING).readS32(),
                note: "these two offsets read 0 live; unverified",
            };
        }
    } catch (e) { st.world_err = e.message; }
    return st;
}

// ─── probe rpc surface (used by tools/probe_daemon.py) ──────────────────
const PROBE_RPC = {
    probeStatus: function () {
        return {
            frame: frameNo(),
            probe_active: g_probe_active,
            turbo: g_turbo_enabled,
            ops_queued: g_probe_ops.length,
            ops_done: g_probe_ops_done,
            calls_queued: g_probe_calls.length,
            hwnd: probeTarget() !== null,
            anchor: g_anchor_last_state,
            shutdown: g_shutdown_reported,
            // Bootstrap-trace progress (when the daemon launched with one):
            // done flips when the last segment's rows have all dispatched.
            replay: {
                active: g_input_force_active && inputSegTotalRows() > 0,
                done: inputReplayDone(),
                seg: g_seg_i, row: g_row_i,
                total_rows: inputSegTotalRows(),
                dispatched: g_input_force_count,
            },
        };
    },
    probeState: function () { return probeCuratedState(); },
    // Input ownership: on=true suppresses real mouse/keyboard (probe owns);
    // false hands the game back to the human at the machine.
    probeActivate: function (on) {
        g_probe_active = !!on;
        g_suppress_real_input = g_probe_active;
        return g_probe_active;
    },
    probeSetTurbo: function (on) {
        on = !!on;
        if (on !== g_turbo_enabled) {
            if (!on) g_probe_real_last_ms = Date.now();
            g_turbo_enabled = on;
            log('probe: turbo ' + (on ? 'ON' : 'OFF') +
                ' @ virtual ' + g_virtual_now_ms + 'ms');
        }
        return g_turbo_enabled;
    },
    // Enqueue input ops. gap = frames to wait AFTER the op (default 2 —
    // one engine poll sees the new state before the next op fires).
    probeMove: function (x, y, gap) {
        g_probe_ops.push({op: 'move', x: x | 0, y: y | 0,
                          gap: (gap === undefined) ? 2 : gap | 0});
        return g_probe_ops.length;
    },
    probeClick: function (x, y, btn, dbl, gap) {
        const b = PROBE_BTN[btn || 'left'];
        if (!b) throw new Error('unknown button ' + btn);
        const g = (gap === undefined) ? 2 : gap | 0;
        g_probe_ops.push({op: 'move', x: x | 0, y: y | 0, gap: g});
        if (dbl) {
            // Real double-click stream: down/up, then WM_*DBLCLK/up (what
            // the OS synthesizes when the second press lands in the
            // double-click window — the engine sees exactly this shape).
            g_probe_ops.push({op: 'btn', msg: b.down, wparam: b.mk, gap: g});
            g_probe_ops.push({op: 'btn', msg: b.up, wparam: 0, gap: g});
            g_probe_ops.push({op: 'btn', msg: b.dbl, wparam: b.mk, gap: g});
            g_probe_ops.push({op: 'btn', msg: b.up, wparam: 0, gap: g});
        } else {
            g_probe_ops.push({op: 'btn', msg: b.down, wparam: b.mk, gap: g});
            g_probe_ops.push({op: 'btn', msg: b.up, wparam: 0, gap: g});
        }
        return g_probe_ops.length;
    },
    probeDrag: function (x0, y0, x1, y1, btn, steps, gap) {
        const b = PROBE_BTN[btn || 'left'];
        if (!b) throw new Error('unknown button ' + btn);
        const n = Math.max(2, steps | 0 || 8);
        const g = (gap === undefined) ? 2 : gap | 0;
        g_probe_ops.push({op: 'move', x: x0 | 0, y: y0 | 0, gap: g});
        g_probe_ops.push({op: 'btn', msg: b.down, wparam: b.mk, gap: g});
        for (let i = 1; i <= n; i++) {
            const x = x0 + (x1 - x0) * i / n, y = y0 + (y1 - y0) * i / n;
            g_probe_ops.push({op: 'move', x: Math.round(x), y: Math.round(y),
                              gap: 1});
        }
        g_probe_ops.push({op: 'btn', msg: b.up, wparam: 0, x: x1 | 0,
                          y: y1 | 0, gap: g});
        return g_probe_ops.length;
    },
    probeWheel: function (x, y, clicks, gap) {
        g_probe_ops.push({op: 'wheel', x: x | 0, y: y | 0,
                          delta: ((clicks | 0) * 120) | 0,
                          gap: (gap === undefined) ? 2 : gap | 0});
        return g_probe_ops.length;
    },
    // vk = Windows virtual-key code; ch = optional WM_CHAR code to deliver
    // between down and up (text fields read WM_CHAR, hotkeys read KEYDOWN).
    probeKey: function (vk, ch, gap) {
        const g = (gap === undefined) ? 2 : gap | 0;
        g_probe_ops.push({op: 'key', msg: 0x100, wparam: vk >>> 0,
                          lparam: 1, gap: 0});
        if (ch) g_probe_ops.push({op: 'key', msg: 0x102, wparam: ch >>> 0,
                                  lparam: 1, gap: 0});
        g_probe_ops.push({op: 'key', msg: 0x101, wparam: vk >>> 0,
                          lparam: 0xC0000001, gap: g});
        return g_probe_ops.length;
    },
    probeText: function (s, gap) {
        const g = (gap === undefined) ? 1 : gap | 0;
        for (let i = 0; i < s.length; i++) {
            g_probe_ops.push({op: 'key', msg: 0x102,
                              wparam: s.charCodeAt(i) >>> 0, lparam: 1,
                              gap: g});
        }
        return g_probe_ops.length;
    },
    probeRelease: function () {
        const n = g_probe_ops.length;
        g_probe_ops = [];
        g_probe_wait = 0;
        return n;
    },
    // Memory access (Ghidra VAs).
    probeRead: function (va, type) { return probeReadTyped(va, type); },
    probeReads: function (specs) {
        const out = {};
        for (let i = 0; i < specs.length; i++) {
            const s = specs[i];
            try { out[s.name] = probeReadTyped(s.va, s.type); }
            catch (e) { out[s.name] = null; }
        }
        return out;
    },
    probeReadBytes: function (va, n) {
        return rva(va).readByteArray(n | 0);
    },
    // Chase: read pointer at `va`, then bytes/typed at ptr+off. For heap
    // objects behind globals (GAME_WORLD arrays, save descriptor, …).
    probeReadChain: function (va, offsets, type, n) {
        let p = rva(va);
        for (let i = 0; i < offsets.length; i++) {
            p = p.readPointer();
            if (p.isNull()) return null;
            p = p.add(offsets[i]);
        }
        if (type === 'bytes') return p.readByteArray(n | 0);
        switch (type) {
            case 'u8':  return p.readU8();
            case 'u16': return p.readU16();
            case 'u32': return p.readU32();
            case 'f32': return p.readFloat();
            case 'ptr': return p.readPointer().toString();
            default:    return p.readS32();
        }
    },
    probePoke: function (va, type, val) {
        probeWriteTyped(va, type, val);
        return true;
    },
    probePokeBytes: function (va, bytes) {
        rva(va).writeByteArray(bytes);
        return bytes.length;
    },
    // Engine-thread function call (runs at the next probeDrainTick).
    probeEnqueueCall: function (va, args, argt, ret, abi) {
        const id = ++g_probe_call_id;
        g_probe_calls.push({id: id, va: va, args: args || [],
                            argt: argt || [], ret: ret || 'int32',
                            abi: abi || 'mscdecl'});
        return id;
    },
    // Screenshot: fire the engine's built-in BMP grab at the next
    // end_of_frame (writes Grab_NNNN.bmp to <gamedir>/grabs/; the daemon
    // sweeps it). Rides the existing trigger machinery + labels.
    probeShot: function (label) {
        const f = frameNo();
        g_screenshot_frames_remaining.push(f);
        g_screenshot_frames_remaining.sort(function (a, b) { return a - b; });
        if (label) g_capture_labels[f] = String(label);
        return f;
    },
    // ── cheats ──
    probeSetGold: function (n, merchant) {
        // merchant < 0 / null / undefined ⇒ the human player (DAT_006dfc14).
        // Hardcoding 0 (the old default) pokes an AI competitor, which is why
        // pm113's set_gold "round-trip" never moved the HUD (wrong merchant).
        const idx = (merchant === undefined || merchant === null || merchant < 0)
                    ? probePlayerIdx() : (merchant | 0);
        const m = probeMerchantPtr(idx);
        if (m === null) throw new Error('merchant ' + idx +
                                        ' not available (world built?)');
        m.writeS32(n | 0);
        return m.readS32();
    },
    probeGetMerchant: function (i, off, len) {
        const m = probeMerchantPtr(i | 0);
        if (m === null) return null;
        return m.add(off | 0).readByteArray((len | 0) || 0x650);
    },
    // Sim-speed cheat: scale the in-game ms/tick (mode-1 default 2ms). Turbo
    // already fast-forwards wall time; this changes SIM time per wall ms.
    probeSetMsPerTick: function (ms) {
        rva(PROBE_GW_MSPT1).writeU32(ms >>> 0);
        return rva(PROBE_GW_MSPT1).readU32();
    },
    // ── the synced-Operation queue (docs/findings/engine-actions.md) ──
    // Submit one 0x14-byte op record; the engine dispatches it on the next world
    // step. `words` is up to 5 dwords [opcode, w1, w2, w3, w4] (missing ⇒ 0). We
    // allocate a scratch record, poke it, and enqueue FUN_0054aa70(container,
    // op_ptr) __thiscall on the ENGINE thread (drained at probeDrainTick — never
    // races the ops pump). The scratch buffer is kept alive on the call
    // descriptor until it drains, so the engine's by-value copy (FUN_00543f10)
    // reads a live record. Auto-arms the dispatch observer. Returns the enqueued
    // call id (the daemon waits for its call_result to confirm the submit ran).
    probeSubmitOp: function (words) {
        installOpObserver();
        const w = [0, 0, 0, 0, 0];
        const src = words || [];
        for (let i = 0; i < 5 && i < src.length; i++) w[i] = src[i] >>> 0;
        const buf = Memory.alloc(0x14);
        for (let i = 0; i < 5; i++) buf.add(i * 4).writeU32(w[i]);
        const id = ++g_probe_call_id;
        g_probe_calls.push({
            id: id, va: OP_SUBMIT_VA,
            args: [OP_CONTAINER_VA, buf.toString()],
            argt: ['pointer', 'pointer'], ret: 'int32', abi: 'thiscall',
            opbuf: buf,   // keep the record alive until the call drains
        });
        return {id: id, opcode: w[0], record: w, buf: buf.toString()};
    },
    probeArmOpObserver: function () {
        const ok = installOpObserver();
        return {installed: ok, armed: g_op_observer_installed};
    },
    // Read the dispatch observer. counts = per-opcode dispatch totals since arm
    // (never evicts — dispositive even under a busy AI op stream); recent = the
    // last OP_TRACE_CAP executed ops. clear=true resets both.
    probeOpTrace: function (clear) {
        const out = {installed: g_op_observer_installed,
                     counts: g_op_counts, recent: g_op_trace,
                     seq: g_op_trace_seq};
        if (clear) { g_op_trace = []; g_op_counts = {}; }
        return out;
    },
};

rpc.exports = {
    // The single init RPC — called by the Python driver after script.load()
    // but before device.resume(pid). Every behavior flag flows through here
    // so the agent stays declarative + the driver doesn't have to handle
    // partial setup states.
    init: function (cfg) {
        cfg = cfg || {};
        g_hide_window         = !!cfg.hide_window;
        g_keep_window_style   = !!cfg.keep_window_style;
        g_turbo_enabled       = !!cfg.turbo;
        g_turbo_step_ms       = (cfg.turbo_step_ms | 0) || 17;
        g_silent_audio_enabled = !!cfg.silent_audio;
        g_force_windowed      = !!cfg.force_windowed;
        g_input_record_enabled = !!cfg.record_input;
        g_input_force_active  = !!cfg.force_input;
        g_sgl_trace_enabled    = !!cfg.sgl_trace;
        g_sgl_trace_until_frame = (cfg.sgl_trace_until_frame | 0) || 30;
        g_d3d9_trace_enabled   = !!cfg.d3d9_trace;
        g_d3d9_trace_until_frame = (cfg.d3d9_trace_until_frame | 0) || 30;
        g_ddraw_trace_enabled    = !!cfg.ddraw_trace;
        g_ddraw_trace_until_frame = (cfg.ddraw_trace_until_frame | 0) || 30;
        g_sgl_init_trace_enabled = !!cfg.sgl_init_trace;
        g_minimap_watch_enabled  = !!cfg.minimap_watch;
        // --minimap-watch implies the blit-trace install path (which is where
        // the build hook + watchpoint arming live).
        g_minimap_trace_enabled  = !!cfg.minimap_trace || g_minimap_watch_enabled;
        if (typeof cfg.minimap_from_frame === 'number' && cfg.minimap_from_frame > 0) {
            g_minimap_from_frame = cfg.minimap_from_frame | 0;
        }
        g_text_trace_enabled = !!cfg.text_trace;
        if (typeof cfg.text_from_frame === 'number' && cfg.text_from_frame >= 0) {
            g_text_from_frame = cfg.text_from_frame | 0;
        }
        g_animbtn_trace_enabled = !!cfg.animbtn_trace;
        g_water_bake_trace_enabled = !!cfg.water_bake_trace;
        if (typeof cfg.minimap_panel_x === 'number') {
            MINIMAP_PANEL_X = cfg.minimap_panel_x | 0;
        }
        // Target module override: drop-in binaries (openmare-debug.exe etc)
        // share the wrapper + system DLLs with retail but have a different
        // .text layout. We still attach as the agent's primary module
        // (for window-tracking, message pump etc) but the engine-internal
        // RVA hooks are meaningless and would access-violate.
        if (typeof cfg.module_name === 'string' && cfg.module_name) {
            g_target_module_name = cfg.module_name;
        }
        g_is_retail_target = (g_target_module_name === MODULE_NAME);
        // SendMessageA (sync) is the default — bypasses the queue-side
        // mouse-coord transform that mangles PostMessage'd WM_MOUSE_*
        // lParams. Set force_input_async=true to fall back to PostMessageA
        // (useful for keyboard-only traces where the re-entrancy of sync
        // dispatch is unwelcome and lParam preservation isn't an issue).
        g_input_force_sync    = (cfg.force_input_async === undefined)
                              ? true
                              : !cfg.force_input_async;
        // Default replay path: poke the logical mouse globals (no OS cursor
        // movement). Set input_via_globals=false to fall back to the legacy
        // pure-message path (Send/PostMessage WM_MOUSE_* with lParam coords).
        g_input_via_globals   = (cfg.input_via_globals === undefined)
                              ? true
                              : !!cfg.input_via_globals;
        g_suppress_real_input = !!cfg.suppress_real_input;
        // State watches: [{name, va, type}] read every frame, emitted on change.
        g_watches = (cfg.watches || []).map(function (w) {
            return {name: String(w.name), va: w.va | 0,
                    type: String(w.type || 'u32')};
        });
        g_watch_last = {};
        // Anchor emission (mirrors openrecet anchor_trace).
        g_anchor_enabled = !!cfg.anchor_trace;
        g_anchor_last_state = null;
        // Live-probe mode (tools/probe_daemon.py): resident interactive
        // input/call/shot infra. probe_active decides who owns input from
        // boot (a bootstrap trace usually runs first, then the daemon flips
        // it on). Probe mode always wants the anchor state stream.
        g_probe_mode   = !!cfg.probe_mode;
        g_probe_active = !!cfg.probe_active;
        if (g_probe_mode) {
            g_suppress_real_input = g_suppress_real_input || g_probe_active;
            g_anchor_enabled = true;
        }
        g_probe_ops = []; g_probe_calls = []; g_probe_wait = 0;
        g_probe_cursor_x = null; g_probe_cursor_y = null;
        // Memory-dump oracle specs: [{addr, len, frame}], fired once each.
        g_memdump_specs = (cfg.mem_dumps || []).map(function (m) {
            return {addr: m.addr | 0, len: m.len | 0, frame: m.frame | 0,
                    done: false};
        });
        g_screen_input_probe  = !!cfg.screen_input_probe;
        g_arc_trace_enabled   = !!cfg.arc_file_trace;
        g_sim_write_enabled   = !!cfg.sim_write_trace;
        g_simobj_trace_enabled = !!cfg.sim_obj_trace;
        g_sim_write_active    = true;
        g_sim_write_summarized = false;
        g_sim_calls = 0; g_sim_chains = {};
        g_call_trace_enabled  = !!cfg.call_trace;
        g_call_trace_vas      = (cfg.call_trace_vas || [])
            .map(function (v) { return v | 0; });
        g_call_trace_frames   = (cfg.call_trace_frames && cfg.call_trace_frames.length)
            ? new Set(cfg.call_trace_frames.map(function (f) { return f | 0; }))
            : null;
        // tick-diff determinism dumper: [int] VAs to hook, capture the Nth firing
        g_tick_diff_vas       = (cfg.tick_diff_vas || [])
            .map(function (v) { return v | 0; });
        g_tick_diff_nth       = (cfg.tick_diff_nth | 0) || 1;
        g_tick_diff_week      = !!cfg.tick_diff_week;
        g_tick_diff_hits = {}; g_tick_diff_done = {}; g_tick_diff_hooked = false;
        g_screenshot_frames_remaining =
            (cfg.capture_frames || [])
                .map(function (f) { return (f | 0) >>> 0; })
                .filter(function (f) { return f > 0; })
                .sort(function (a, b) { return a - b; });
        // Anchor-relative capture specs: [{name, offset}] → armed lazily in
        // anchorTick when the named anchor is first entered.
        g_capture_at_anchor = (cfg.capture_at_anchor || []).map(function (s) {
            return {name: String(s.name), offset: (s.offset | 0), done: false};
        });
        // Native trace-studio proxy arm (gated; null for every normal capture).
        g_sgl_arm = (cfg.sgl_arm && cfg.sgl_arm.anchor) ? {
            anchor: String(cfg.sgl_arm.anchor), offset: (cfg.sgl_arm.offset | 0),
            count: (cfg.sgl_arm.count | 0) || 1 } : null;
        g_sgl_arm_done = false; g_sgl_arm_fn = null;
        g_capture_labels = {};
        // Build the replay segment list. A segtrace (cfg.input_segtrace: the
        // ordered op stream incl. {wait} ops) → anchor-gated segments; otherwise
        // the flat cfg.input_trace → a single base-0 segment, i.e. absolute
        // replay (the proven path). input_trace accepts the lossless recorder
        // schema (input.jsonl: {frame, msg, wparam, lparam, msg_name, ...}) or
        // input_summary.py's --json; entries without a numeric msg are dropped
        // (legacy {frame, buttons} masks carry no WM_* payload to replay).
        if (cfg.input_segtrace && cfg.input_segtrace.length) {
            g_input_segs  = buildSegsFromSegtrace(cfg.input_segtrace);
            g_input_trace = [];   // flat raw-path list unused for segtraces
        } else {
            g_input_trace = (cfg.input_trace || [])
                .filter(function (e) { return typeof e.msg === 'number' && e.msg > 0; })
                .map(function (e) {
                    return {
                        frame:    e.frame  | 0,
                        msg:      e.msg    | 0,
                        wparam:   (e.wparam | 0) >>> 0,
                        lparam:   (e.lparam | 0) >>> 0,
                        msg_name: e.msg_name || '',
                    };
                })
                .sort(function (a, b) { return a.frame - b.frame; });
            g_input_segs = [{wait: '', rows: g_input_trace}];
        }
        g_seg_i = 0; g_row_i = 0; g_seg_base = 0; g_pending_anchor = null;
        if (cfg.force_resolution) {
            g_force_resolution_w = cfg.force_resolution[0] | 0;
            g_force_resolution_h = cfg.force_resolution[1] | 0;
        }
        // Fixed CRT-rand seed (--rng-seed). null/undefined = leave alone.
        g_rng_seed = (cfg.rng_seed === undefined || cfg.rng_seed === null)
                   ? null
                   : (cfg.rng_seed | 0) >>> 0;
        g_det_total_ms_fixed = false;
        // Default ON — the harness never wants the engine confining the host
        // cursor. Pass release_cursor_clip:false to opt back into the engine's
        // native ClipCursor behaviour.
        g_release_cursor_clip = (cfg.release_cursor_clip === undefined)
                              ? true
                              : !!cfg.release_cursor_clip;
        // window_rect: [w, h, x, y] (client size + screen position).
        if (cfg.window_rect && cfg.window_rect.length >= 2) {
            g_window_rect = {
                w: cfg.window_rect[0] | 0,
                h: cfg.window_rect[1] | 0,
                x: (cfg.window_rect[2] | 0) || 0,
                y: (cfg.window_rect[3] | 0) || 0,
            };
        }

        attachToModule();
        send({kind: 'ready',
              module: g_target_module_name,
              base:   g_base.toString(),
              is_retail_target: g_is_retail_target,
              fridaVersion: Frida.version,
              hide_window: g_hide_window,
              keep_window_style: g_keep_window_style,
              turbo: g_turbo_enabled,
              silent_audio: g_silent_audio_enabled,
              force_windowed: g_force_windowed,
              record_input: g_input_record_enabled,
              force_input: g_input_force_active,
              input_via_globals: g_input_via_globals,
              suppress_real_input: g_suppress_real_input,
              call_trace: g_call_trace_enabled,
              call_trace_vas: g_call_trace_vas.length,
              trace_entries: inputSegTotalRows(),
              input_segments: g_input_segs.length,
              screenshot_frames: g_screenshot_frames_remaining.length,
              force_resolution: cfg.force_resolution || null,
              rng_seed: g_rng_seed,
              release_cursor_clip: g_release_cursor_clip,
              window_rect: g_window_rect
                  ? [g_window_rect.w, g_window_rect.h, g_window_rect.x, g_window_rect.y]
                  : null});
        if (!g_is_retail_target) {
            log('non-retail target (' + g_target_module_name + '); ' +
                'skipping RVA-based hooks (frame counter, screenshot ' +
                'trigger, input force, sgl_trace)');
        }

        // Always track CreateWindowEx returns — populates g_owned_hwnds
        // so the hide-window hooks can distinguish process HWNDs from
        // system popups even when the flag flips on later. Cheap (one
        // map set per window-create over the process lifetime).
        try { installCreateWindowExHooks(); }
        catch (e) { err('installCreateWindowExHooks', e.message); }

        // Always redirect MessageBoxA / MessageBoxW → IDOK + event.
        // Without this, any popup from the engine, the SGL DLL, MFC,
        // or whatever leaves the harness silently stuck on a modal
        // nobody is watching for. See installMessageBoxRedirectHook
        // for the workflow rationale (mirrors src/dev_hooks.c).
        try { installMessageBoxRedirectHook(); }
        catch (e) { err('installMessageBoxRedirectHook', e.message); }

        // Forward the target's OutputDebugString* writes into the
        // harness log. Drop-in's log_line() goes through OutputDebugStringA
        // (stderr is dropped when spawned via Frida), so without this we
        // can't see what the drop-in itself reports.
        try { installOutputDebugStringCapture(); }
        catch (e) { err('installOutputDebugStringCapture', e.message); }

        // Hide-path interceptors are always installed; each one
        // early-outs on !g_hide_window. Keeping them resident even
        // when the flag is off avoids the order-of-init headache from
        // the prior single-call latch approach (engine creates + shows
        // its main window before the first frame_tick).
        try { installWindowHideHooks(); }
        catch (e) { err('installWindowHideHooks', e.message); }

        // Cursor-clip release is always installed; early-outs on the flag.
        // Like the hide hooks, keeping it resident avoids any order-of-init
        // race against the wrapper's first ClipCursor call.
        try { installCursorClipReleaseHook(); }
        catch (e) { err('installCursorClipReleaseHook', e.message); }

        // Message-pump counter: 60 emits per second at 60 FPS (one tick
        // per 60 pumps). Tunable; default chatty enough to confirm the
        // engine is alive without flooding the log.
        try { installMessagePumpCounter(60); }
        catch (e) { err('installMessagePumpCounter', e.message); }

        // Frame-counter hook is always on (when retail) — it gives us a
        // scene-agnostic per-frame heartbeat for every other event the
        // agent emits. Skipped for non-retail targets where the RVA
        // doesn't point at the engine's frame_limiter.
        if (g_is_retail_target) {
            try { installFrameCounterHook(); }
            catch (e) { err('installFrameCounterHook', e.message); }
        }

        // RNG determinism pin — install before the engine's first srand()
        // (init runs well before InitInstance). RVA-based: retail only.
        if (g_rng_seed !== null && g_is_retail_target) {
            try { installRngSeedHook(); }
            catch (e) { err('installRngSeedHook', e.message); }
        }

        if (g_turbo_enabled || g_probe_mode) {
            // Order matters: install the virtual clock BEFORE the Sleep
            // no-op. The engine may call timeGetTime from other init
            // paths; we want those to see virtual time from the first
            // main-thread call onward. (No-op'd Sleep is order-insensitive.)
            // Probe mode installs both unconditionally so turbo can toggle
            // at runtime (both hooks gate on g_turbo_enabled per call).
            try { installVirtualClockHook(); }
            catch (e) { err('installVirtualClockHook', e.message); }
            try { installTurboSleepHook(); }
            catch (e) { err('installTurboSleepHook', e.message); }
        }
        if (g_silent_audio_enabled) {
            try { installSilentAudioHooks(); }
            catch (e) { err('installSilentAudioHooks', e.message); }
        }
        if (g_force_windowed || g_window_rect) {
            // Install BEFORE the engine has had a chance to dispatch any
            // mode-change call (Frida loads the agent at spawn time, well
            // before InitInstance runs). The engine's gl.cfg parser and
            // the wrapper ddraw.dll's init both run on the main thread
            // some milliseconds after device.resume(pid).
            // window_rect needs the Windowed flip here too (the wrapper
            // otherwise creates an exclusive-fullscreen device).
            try { installForceWindowedHooks(); }
            catch (e) { err('installForceWindowedHooks', e.message); }
        }
        // Install the DispatchMessage hooks if EITHER the recorder is on
        // (writes input.jsonl) OR force_input is on (relies on the same
        // hooks for g_dispatch_hwnd tracking — the engine's actually-used
        // input target, more reliable than CreateWindowExA returns which
        // get destroyed during init).
        if (g_input_record_enabled || g_input_force_active || g_probe_mode) {
            try { installInputRecorderHooks(); }
            catch (e) { err('installInputRecorderHooks', e.message); }
        }
        if ((g_screenshot_frames_remaining.length > 0 ||
             g_capture_at_anchor.length > 0 || g_probe_mode) &&
            g_is_retail_target) {
            // Install when the caller requested absolute frames OR any
            // anchor-relative capture (those arm targets later, in anchorTick).
            // A stray hook adds an onEnter to every iteration of the ~50 FPS
            // main loop, which is cheap but not free. RVA-based: retail only.
            try { installScreenshotTriggerHook(); }
            catch (e) { err('installScreenshotTriggerHook', e.message); }
        }
        if (g_input_force_active && g_is_retail_target) {
            // Install AFTER installFrameCounterHook above so the frame_limiter
            // onLeave handlers fire in order: counter hook first (updates
            // g_manual_frame_counter), then this one (reads frameNo() and
            // drains pending trace entries with frame <= it).
            // RVA-based: retail target only.
            try { installInputForceHook(); }
            catch (e) { err('installInputForceHook', e.message); }
        }
        if (g_probe_mode && g_is_retail_target) {
            // Probe drain — same ordering constraint as the input-force hook
            // above (frame counter first, then the drain; if a bootstrap
            // trace is replaying, its hook runs before the probe's, which is
            // idle until ops are enqueued anyway).
            try { installProbeHook(); }
            catch (e) { err('installProbeHook', e.message); }
        }
        if (g_call_trace_enabled && g_is_retail_target) {
            try { installCallTraceHooks(); }
            catch (e) { err('installCallTraceHooks', e.message); }
        }
        if (g_tick_diff_vas.length && g_is_retail_target) {
            try { installTickDiffHooks(); }
            catch (e) { err('installTickDiffHooks', e.message); }
        }
        if (g_screen_input_probe) {
            try { installScreenInputProbe(); }
            catch (e) { err('installScreenInputProbe', e.message); }
        }
        if (g_arc_trace_enabled) {
            // Archiver.dll is a static import of the EXE, so it's already
            // mapped by the time this init RPC runs (before resume). Hooking
            // its exports here catches every CArcFile open/read for the run.
            try { installArcFileTrace(); }
            catch (e) { err('installArcFileTrace', e.message); }
        }
        if (g_sim_write_enabled) {
            // EXE-internal RVAs — arm before resume so the world-build burst
            // (just before INGAME) is caught from the first placement.
            try { installSimWriteTrace(); }
            catch (e) { err('installSimWriteTrace', e.message); }
        }
        if (g_simobj_trace_enabled && g_is_retail_target) {
            // Leaf-blit trace of the sim-object render pass (M3 first pixels).
            // Texture-load hooks must be resident from world-load, so install
            // eagerly; the leaf/DrawRect hooks gate on the INGAME arm.
            try { installSimObjTrace(); }
            catch (e) { err('installSimObjTrace', e.message); }
        }
        if (g_water_bake_trace_enabled && g_is_retail_target) {
            // EXE-side RVA hooks (SetRenderSource/SetConstantColor/Draw*) —
            // retail only, same reason as installSimObjTrace above. The
            // texture-load half (installWaterBakeTexHook) is SGL-DLL-side
            // and lazily installed from the frame tick instead.
            try { installWaterBakeBlitTrace(); }
            catch (e) { err('installWaterBakeBlitTrace', e.message); }
            try { installWaterBakeWideTrace(); }
            catch (e) { err('installWaterBakeWideTrace', e.message); }
        }
        if (g_suppress_real_input || g_probe_mode) {
            // Pump filter — module-agnostic (hooks user32 exports), so it
            // arms even on the drop-in target, but it only matters while a
            // replay is active. Install regardless of g_is_retail_target.
            // Probe mode installs it resident (runtime-gated on the flag)
            // so probe_activate can lock/unlock human input on the fly.
            try { installInputSuppressionHook(); }
            catch (e) { err('installInputSuppressionHook', e.message); }
        }
        if (g_force_resolution_w > 0) {
            log('force_resolution requested but DDraw mode-set call site ' +
                'not yet resolved — no-op for now');
        }
        if (g_sgl_trace_enabled && g_is_retail_target) {
            // Arm the post-loader hook BEFORE device.resume(pid).  The
            // engine hasn't started yet, so FUN_004bad00 will run only
            // after we resume, by which time our onLeave is in place.
            // RVA-based: retail target only.
            try { installSglCallTrace(); }
            catch (e) { err('installSglCallTrace', e.message); }
            try { armAimDecodeTrace(); }
            catch (e) { err('armAimDecodeTrace', e.message); }
        }
        if (g_d3d9_trace_enabled) {
            // Arm BEFORE resume — d3d9.dll is loaded by the wrapper
            // ddraw.dll's DllMain (so by the time anything runs on the
            // main thread it's already there) but the LoadLibrary*
            // fallback handles the cold case too. CreateDevice fires
            // ~30 ms after engine main-thread entry.
            try { installD3D9PresentTrace(); }
            catch (e) { err('installD3D9PresentTrace', e.message); }
            try { armAimDecodeTrace(); }
            catch (e) { err('armAimDecodeTrace', e.message); }
        }
        if (g_ddraw_trace_enabled) {
            // Arm BEFORE resume. ddraw.dll is normally pulled in by the
            // SGL DLL's static import (or by the engine's own static
            // import, on retail). If it's not loaded at agent-init
            // time, the LoadLibrary* fallback covers the cold case.
            try { installDdrawTrace(); }
            catch (e) { err('installDdrawTrace', e.message); }
        }
        if (g_sgl_init_trace_enabled) {
            // Diagnostic. Hooks ddraw_Dll.dll's sgl_InitHardware entry
            // + exit and fcn.05002eb0 (probe) entry. Tells us whether
            // sgl_InitHardware early-exits via the [base+0x80f00] gate
            // or actually reaches the DirectDrawEnumerate probe.
            try { installSglInitTrace(); }
            catch (e) { err('installSglInitTrace', e.message); }
        }
        if (g_minimap_trace_enabled && g_is_retail_target) {
            // Hook the panel-composing SGL thunks. RVA-based: retail only.
            // Gating on var_game_mode==10 happens in the frame-counter tick.
            try { installMinimapBlitTrace(); }
            catch (e) { err('installMinimapBlitTrace', e.message); }
        }
        if (g_text_trace_enabled && g_is_retail_target) {
            // Hook the DrawText thunk + text render-state setters.
            try { installTextTrace(); }
            catch (e) { err('installTextTrace', e.message); }
        }
        if (g_animbtn_trace_enabled && g_is_retail_target) {
            // Hook the CAnimButton anim-program setters.
            try { installAnimBtnTrace(); }
            catch (e) { err('installAnimBtnTrace', e.message); }
        }

        log('agent init complete');
    },

    // Diagnostics RPCs — useful for poking around interactively. Mirror
    // openrecet's camelCase naming.
    readU32: function (vaHex) {
        const va = parseInt(vaHex, 16);
        return rva(va).readU32();
    },
    writeU32: function (vaHex, val) {
        const va = parseInt(vaHex, 16);
        rva(va).writeU32(val >>> 0);
        return true;
    },
    readMemory: function (vaHex, n) {
        const va = parseInt(vaHex, 16);
        return rva(va).readByteArray(n | 0);
    },

    // Returns the loaded module map: [{name, base, size}].
    enumerateModules: function () {
        return Process.enumerateModules().map(function (m) {
            return {name: m.name, base: m.base.toString(),
                    size: m.size, path: m.path};
        });
    },

    // Read raw bytes at an absolute address (not VA-translated).
    readBytesAt: function (addrHex, n) {
        return ptr(addrHex).readByteArray(n | 0);
    },

    // Diagnostic for the post-init-silence mystery. Returns the live
    // bytes at the thunk (8 bytes around the 6-byte ff 25 form), the
    // slot's current u32 value, the bytes at that slot's target, and
    // the bytes at a known call site (so we can compare static vs live
    // for any patches by Frida or by the engine itself).
    inspectSglPath: function (thunkVa, slotVa, callsiteVa) {
        const thunkPtr   = rva(parseInt(thunkVa, 16));
        const slotPtr    = rva(parseInt(slotVa, 16));
        const callsitePtr= rva(parseInt(callsiteVa, 16));
        const thunkBytes = thunkPtr.readByteArray(8);
        const slotVal    = slotPtr.readU32();
        // The slot target is in the SGL DLL, not in Patrician3.exe — so
        // we read it as an absolute pointer, not via rva().
        const slotTargetPtr = ptr(slotVal >>> 0);
        let slotTargetBytes = null;
        try { slotTargetBytes = slotTargetPtr.readByteArray(16); }
        catch (_) {}
        const callsiteBytes = callsitePtr.readByteArray(8);
        return {
            thunk_addr:        thunkPtr.toString(),
            thunk_bytes_hex:   Array.from(new Uint8Array(thunkBytes))
                                  .map(function(b){return b.toString(16).padStart(2,'0');})
                                  .join(' '),
            slot_addr:         slotPtr.toString(),
            slot_value_hex:    '0x' + slotVal.toString(16),
            slot_target_bytes: slotTargetBytes
                ? Array.from(new Uint8Array(slotTargetBytes))
                       .map(function(b){return b.toString(16).padStart(2,'0');})
                       .join(' ')
                : '(unreadable)',
            callsite_addr:     callsitePtr.toString(),
            callsite_bytes_hex:Array.from(new Uint8Array(callsiteBytes))
                                  .map(function(b){return b.toString(16).padStart(2,'0');})
                                  .join(' '),
        };
    },
};

// Merge the live-probe RPC surface (defined above rpc.exports — see the
// probe layer section) into the export table. camelCase keys: frida's
// Python binding maps exports_sync.probe_status → JS probeStatus.
Object.keys(PROBE_RPC).forEach(function (k) { rpc.exports[k] = PROBE_RPC[k]; });
