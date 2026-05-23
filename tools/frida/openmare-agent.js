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
//   {kind:"sw_show",  cmd}           // first ShowWindow seen (pre-substitution)
//   {kind:"sw_hide",  cmd}           // first ShowWindow rewritten to SW_HIDE
//   {kind:"msg",      kind:"GetMessage"|"PeekMessage", count}  // periodic
//   {kind:"frame",    frame, w, h, pitch, fmt, t_ms}  // + binary BGRA payload
//
// The agent stays defensive: a missing/unhooked subsystem logs `error`
// but never aborts. The Python driver tolerates partial information.

'use strict';

// ─── module identity ────────────────────────────────────────────────────

const MODULE_NAME = 'Patrician3.exe';
const IMAGE_BASE  = ptr('0x00400000');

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

    // Built-in screenshot trigger bytes. Both must be non-zero entering
    // fn_end_of_frame for the engine to dump a BMP to <gamedir>/grabs/
    // and reset both to 0. Per-frame capture = write 0xff to both onEnter.
    var_screenshot_trigger_1: 0x006dcbd1,  // u8 — likely "screenshot key currently held" bit
    var_screenshot_trigger_2: 0x006dcc13,  // u8 — likely "modifier currently held" bit
};

// ─── runtime state ──────────────────────────────────────────────────────

let g_base = null;
let g_start_real_ms = Date.now();

// Window-hide. When true, the first call to user32!ShowWindow against the
// engine's main window gets its nCmdShow rewritten to SW_HIDE (0). Mirrors
// openrecet's agent. When the engine has a pause-flag-via-WM_ACTIVATE
// pattern (almost certain — MFC's CWinApp wires it that way), we'll force
// the flag to 1 in the same hook once we've found its address.
let g_hide_window         = false;
let g_show_window_handled = false;

// Manual frame counter. We bump it once per Present/Flip equivalent on
// the DDraw side, just like openrecet bumps it on every IDirect3DDevice8
// Present. Until the DDraw hook lands, this counts message-pump iterations
// instead — close enough for Phase A bootstrapping.
let g_manual_frame_counter = 0;

// Turbo, silent audio, force-resolution, input injection — all init-RPC-
// gated. Implementation lands as the engine addresses do.
let g_turbo_enabled        = false;
let g_turbo_step_ms        = 17;
let g_virtual_now_ms       = 0;
let g_silent_audio_enabled = false;
let g_force_resolution_w   = 0;
let g_force_resolution_h   = 0;
let g_input_force_active   = false;
let g_input_trace          = [];
let g_input_trace_i        = 0;
let g_input_last_forced    = 0;

// ─── helpers ────────────────────────────────────────────────────────────

function rva(va) { return g_base.add(va - IMAGE_BASE.toUInt32()); }
function nowMs()  { return (Date.now() - g_start_real_ms) | 0; }
function log(msg) { send({kind: 'log',   msg: String(msg)}); }
function err(where, msg) { send({kind: 'error', where: String(where), msg: String(msg)}); }

function vtableSlot(thisPtr, idx) {
    return thisPtr.readPointer().add(idx * Process.pointerSize).readPointer();
}

function frameNo() { return g_manual_frame_counter; }

// ─── ShowWindow → SW_HIDE hook ──────────────────────────────────────────
// SW_HIDE = 0 (WinUser.h). Documented value, fixed across every Windows
// release since 9x.
const SW_HIDE = 0;

function installShowWindowHook() {
    // Frida 17.x dropped Module.findExportByName(name, export); we resolve
    // user32 then look up the export off the Module instance.
    const u32 = Process.findModuleByName('user32.dll');
    if (!u32) { err('installShowWindowHook', 'user32.dll not loaded'); return; }
    const showWindow = u32.findExportByName('ShowWindow');
    if (!showWindow) { err('installShowWindowHook', 'user32!ShowWindow not found'); return; }

    Interceptor.attach(showWindow, {
        onEnter: function (args) {
            // Pin substitution to the first call so any later ShowWindow
            // against dialogs / error boxes / MessageBoxA-spawned popups
            // passes through untouched. The first call should be the
            // engine's main window per the standard MFC / Win32 pattern
            // (`m_pMainWnd->ShowWindow(SW_SHOW)` from CWinApp::InitInstance).
            if (g_show_window_handled) return;
            g_show_window_handled = true;

            const original = args[1].toInt32();
            send({kind: g_hide_window ? 'sw_hide' : 'sw_show',
                  cmd: original});

            if (g_hide_window) {
                args[1] = ptr(SW_HIDE);
                // TODO: once we've resolved the engine's pause-flag global
                // (the MFC CWinApp idle/run flag, or whatever Patrician's
                // dispatcher uses), force it to 1 here. Otherwise the
                // engine may sit in WaitMessage forever (no WM_ACTIVATE
                // ever fires for a never-shown window).
                log('ShowWindow first-call rewritten to SW_HIDE (was ' + original + ')');
            }
        },
    });
    log('ShowWindow hook installed');
}

// ─── frame counter — read engine's own var_frame_counter ──────────────
// Once turbo is on, our `g_manual_frame_counter` (pump-driven) and the
// engine's own counter at var_frame_counter both advance together. We
// emit the engine's counter on every frame_limiter exit so events from
// audio / input / capture hooks share a common notion of "frame N".

function installFrameCounterHook() {
    Interceptor.attach(rva(ADDR.fn_frame_limiter), {
        onLeave: function (retval) {
            // After the engine bumps its counter + Sleeps, we publish
            // the new value as our manual frame counter. This is the
            // scene-agnostic per-frame heartbeat for downstream events.
            try {
                g_manual_frame_counter = rva(ADDR.var_frame_counter).readU32();
                send({kind: 'frame_tick',
                      frame: g_manual_frame_counter,
                      delta_ms: rva(ADDR.var_frame_delta_ms).readU32(),
                      t_ms: nowMs()});
            } catch (e) {
                err('frame_limiter.onLeave', e.message);
            }
        },
    });
    log('frame counter hook installed @ ' + rva(ADDR.fn_frame_limiter));
}

// ─── turbo (Sleep no-op) ────────────────────────────────────────────────
// First-pass turbo: hook kernel32!Sleep and replace it with a no-op
// (well, a 0-ms yield to keep the OS scheduler happy). The engine's
// frame_limiter at FUN_004bd180 is the *only* Sleep call site that
// matters for the game loop (audio threads etc. have their own
// timing); zeroing it out lets the loop spin as fast as the host can.
//
// Trade-off vs. virtual-clock turbo (the openrecet pattern): the
// engine's `timeGetTime()` reads still return wall-clock values, so
// `DAT_006dccf4` (the per-frame delta) shrinks to ~0 ms and any
// subsystem that integrates by that delta will run essentially in
// zero-time — animations might freeze rather than speed up, fades
// might never trigger. v2 (virtualised timeGetTime that ticks 20 ms
// per frame_limiter entry) is the cleaner fix; see
// docs/findings/winmain-and-bootstrap.md §"Action items".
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
    Interceptor.replace(sleepAddr, new NativeCallback(
        function (ms) { /* swallow */ },
        'void',
        ['uint32'],
        'stdcall'));
    log('turbo Sleep no-op installed (v1; v2 = virtualised timeGetTime is deferred)');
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

// ─── attach ─────────────────────────────────────────────────────────────

function attachToModule() {
    const mod = Process.findModuleByName(MODULE_NAME);
    if (!mod) {
        // Maybe the case is different on disk (Patrician3.exe vs patrician3.exe);
        // Frida's module name should be the as-loaded name. Enumerate to be sure.
        const all = Process.enumerateModules()
            .map(function (m) { return m.name; })
            .filter(function (n) { return /patrician/i.test(n); });
        err('attachToModule',
            'MODULE_NAME=' + MODULE_NAME + ' not loaded; candidates: ' +
            JSON.stringify(all));
        // Last-ditch: use the main module (first enumerated, almost always
        // the exe itself).
        const main = Process.enumerateModules()[0];
        if (!main) throw new Error('no modules loaded?');
        g_base = main.base;
        log('falling back to first-enumerated module: ' + main.name +
            ' @ ' + main.base);
        return;
    }
    g_base = mod.base;
}

// ─── RPC surface ────────────────────────────────────────────────────────

rpc.exports = {
    // The single init RPC — called by the Python driver after script.load()
    // but before device.resume(pid). Every behavior flag flows through here
    // so the agent stays declarative + the driver doesn't have to handle
    // partial setup states.
    init: function (cfg) {
        cfg = cfg || {};
        g_hide_window         = !!cfg.hide_window;
        g_turbo_enabled       = !!cfg.turbo;
        g_turbo_step_ms       = (cfg.turbo_step_ms | 0) || 17;
        g_silent_audio_enabled = !!cfg.silent_audio;
        g_input_force_active  = !!cfg.force_input;
        g_input_trace         = (cfg.input_trace || []).map(function (e) {
            return {frame: e.frame | 0, mask: (e.mask | e.buttons | 0) & 0xffff};
        });
        if (cfg.force_resolution) {
            g_force_resolution_w = cfg.force_resolution[0] | 0;
            g_force_resolution_h = cfg.force_resolution[1] | 0;
        }

        attachToModule();
        send({kind: 'ready',
              module: MODULE_NAME,
              base:   g_base.toString(),
              fridaVersion: Frida.version,
              hide_window: g_hide_window,
              turbo: g_turbo_enabled,
              silent_audio: g_silent_audio_enabled,
              force_input: g_input_force_active,
              trace_entries: g_input_trace.length,
              force_resolution: cfg.force_resolution || null});

        try { installShowWindowHook(); }
        catch (e) { err('installShowWindowHook', e.message); }

        // Message-pump counter: 60 emits per second at 60 FPS (one tick
        // per 60 pumps). Tunable; default chatty enough to confirm the
        // engine is alive without flooding the log.
        try { installMessagePumpCounter(60); }
        catch (e) { err('installMessagePumpCounter', e.message); }

        // Frame-counter hook is always on — it gives us a scene-agnostic
        // per-frame heartbeat for every other event the agent emits.
        try { installFrameCounterHook(); }
        catch (e) { err('installFrameCounterHook', e.message); }

        if (g_turbo_enabled) {
            try { installTurboSleepHook(); }
            catch (e) { err('installTurboSleepHook', e.message); }
        }
        if (g_silent_audio_enabled) {
            try { installSilentAudioHooks(); }
            catch (e) { err('installSilentAudioHooks', e.message); }
        }
        if (g_input_force_active) {
            log('force_input requested but input-poll address not yet ' +
                'resolved — no-op for now (see PLAN.md §5)');
        }
        if (g_force_resolution_w > 0) {
            log('force_resolution requested but DDraw mode-set call site ' +
                'not yet resolved — no-op for now');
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
};
