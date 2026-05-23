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

// Address table. Empty for now — populated as Ghidra resolves engine
// internals. Convention: store the Ghidra VA (preferred-base form), the
// rva() helper translates to runtime addresses.
const ADDR = {
    // Examples to keep the table self-documenting once we have addresses:
    //   fn_winmain:       0x00xxxxxx,
    //   fn_dispatch:      0x00xxxxxx,    // main loop body
    //   fn_clock_ms:      0x00xxxxxx,    // wall-clock reader (turbo target)
    //   fn_input_poll:    0x00xxxxxx,
    //   fn_save_load:     0x00xxxxxx,
    //   var_pause_flag:   0x00xxxxxx,
    //   var_input_mask:   0x00xxxxxx,
    //   var_lcg_seed:     0x00xxxxxx,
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

        // Turbo / silent_audio / force_resolution / DDraw frame capture
        // all land here once their engine-side addresses are resolved.
        // Keeping the surface declarative so adding a hook is a one-line
        // ADDR table entry + one installFooHook() call + one flag here.
        if (g_turbo_enabled) {
            log('turbo requested but engine clock/dispatcher addresses not yet ' +
                'resolved — no-op for now (see PLAN.md §5, Phase A milestone)');
        }
        if (g_silent_audio_enabled) {
            log('silent_audio requested but Miles AIL_* hook surface not yet ' +
                'wired — no-op for now');
        }
        if (g_input_force_active) {
            log('force_input requested but input-poll address not yet ' +
                'resolved — no-op for now');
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
