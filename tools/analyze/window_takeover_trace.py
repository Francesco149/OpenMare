#!/usr/bin/env python3
"""
window_takeover_trace.py — find WHO turns the drop-in's 800x600 caption
window into a borderless desktop-sized WS_POPUP during sgl_InitScreen.

Static analysis (docs/findings/ddraw-dll.md + the SGL decompile) says the
windowed path should NOT resize the window: sgl_screen::activate
(FUN_05024cb0) gates its style-strip + MoveWindow(0,0,SM_CXSCREEN,
SM_CYSCREEN) on screen+0x50 != 0, and our windowed run reads +0x50 == 0;
the DirectDraw coop level in that path is DDSCL_NORMAL (FUN_05025030,
flag 8), not EXCLUSIVE|FULLSCREEN.  Yet the M0b in-engine probe shows the
window comes back WS_POPUP at 1920x1080 (= desktop), and a subsequent
SetWindowPos to 800x600 returns success but has no effect.

This tracer hooks the user32 window-mutation APIs at init time (user32 is
always loaded, so no module-load race) and records, for each call that
moves toward a desktop-sized / popup window, a BACKTRACE resolved to
module+offset — naming the exact culprit (SGL DLL vs wrapper ddraw.dll vs
our own exe).  It also brackets sgl_InitScreen via a LoadLibrary-deferred
hook so we can tag calls as "during InitScreen".

Usage:
    nix develop --command python3 tools/analyze/window_takeover_trace.py \\
        --out runs/window_takeover_trace.json
"""
from __future__ import annotations

import argparse
import json
import shutil
import subprocess
import sys
import threading
from pathlib import Path

import frida

ROOT       = Path(__file__).resolve().parent.parent.parent
DROPIN_EXE = ROOT / "build"  / "openmare-debug.exe"
ASSET_CWD  = ROOT / "vendor" / "original"   # symlink → real game dir (C:\...)

AGENT_JS = r"""
const WS_POPUP = 0x80000000;
let g_t0 = 0;
let g_in_init = false;          // true while sgl_InitScreen is on the stack
let g_sgl_hooked = false;

function nowMs() { return Date.now() - g_t0; }

// Resolve a return address to "module+0xoffset" (and a symbol if any).
function frame(addr) {
    const m = Process.findModuleByAddress(addr);
    if (m) {
        const off = addr.sub(m.base);
        return m.name + '+0x' + off.toString(16);
    }
    return addr.toString();
}

function backtrace(ctx) {
    return Thread.backtrace(ctx, Backtracer.ACCURATE)
                 .slice(0, 8).map(frame);
}

function emit(api, detail, ctx) {
    send({kind: 'call', t_ms: nowMs(), in_init: g_in_init,
          api: api, detail: detail, bt: backtrace(ctx)});
}

function hookUser32() {
    const u = Process.getModuleByName('user32.dll');

    const SetWindowPos = u.findExportByName('SetWindowPos');
    Interceptor.attach(SetWindowPos, { onEnter(args) {
        emit('SetWindowPos',
             {hwnd: args[0].toString(), after: args[1].toInt32(),
              x: args[2].toInt32(), y: args[3].toInt32(),
              cx: args[4].toInt32(), cy: args[5].toInt32(),
              flags: '0x' + (args[6].toUInt32()).toString(16)}, this.context);
    }});

    const MoveWindow = u.findExportByName('MoveWindow');
    Interceptor.attach(MoveWindow, { onEnter(args) {
        emit('MoveWindow',
             {hwnd: args[0].toString(), x: args[1].toInt32(),
              y: args[2].toInt32(), w: args[3].toInt32(),
              h: args[4].toInt32(), repaint: args[5].toInt32()}, this.context);
    }});

    ['SetWindowLongA', 'SetWindowLongW'].forEach(function (nm) {
        const e = u.findExportByName(nm);
        if (!e) return;
        Interceptor.attach(e, { onEnter(args) {
            const idx = args[1].toInt32();
            // -16 = GWL_STYLE, -20 = GWL_EXSTYLE — the interesting ones.
            if (idx === -16 || idx === -20) {
                emit(nm,
                     {hwnd: args[0].toString(), index: idx,
                      val: '0x' + (args[2].toUInt32()).toString(16),
                      is_popup: ((args[2].toUInt32() & WS_POPUP) !== 0)},
                     this.context);
            }
        }});
    });

    const SetWindowPlacement = u.findExportByName('SetWindowPlacement');
    if (SetWindowPlacement) {
        Interceptor.attach(SetWindowPlacement, { onEnter(args) {
            emit('SetWindowPlacement', {hwnd: args[0].toString()}, this.context);
        }});
    }

    const ShowWindow = u.findExportByName('ShowWindow');
    Interceptor.attach(ShowWindow, { onEnter(args) {
        emit('ShowWindow',
             {hwnd: args[0].toString(), cmd: args[1].toInt32()}, this.context);
    }});

    const AdjustWindowRect = u.findExportByName('AdjustWindowRectEx')
                          || u.findExportByName('AdjustWindowRect');
    send({kind: 'log', msg: 'user32 window-mutation hooks installed'});
}

// Bracket sgl_InitScreen so calls can be tagged in_init=true.
function hookInitScreen() {
    if (g_sgl_hooked) return true;
    const m = Process.findModuleByName('ddraw_Dll.dll')
           || Process.findModuleByName('ddraw_dll.dll');
    if (!m) return false;
    g_sgl_hooked = true;
    const e = m.findExportByName('sgl_InitScreen');
    if (e) {
        Interceptor.attach(e, {
            onEnter() { g_in_init = true;
                        send({kind:'log', msg:'>> sgl_InitScreen enter'}); },
            onLeave() { g_in_init = false;
                        send({kind:'log', msg:'<< sgl_InitScreen leave'}); },
        });
        send({kind:'log', msg:'bracketed sgl_InitScreen @ ' + e});
    }
    return true;
}

rpc.exports = {
    init() {
        g_t0 = Date.now();
        send({kind:'ready'});
        hookUser32();
        if (!hookInitScreen()) {
            const k32 = Process.getModuleByName('kernel32.dll');
            ['LoadLibraryA','LoadLibraryW','LoadLibraryExA','LoadLibraryExW']
              .forEach(function (nm) {
                const exp = k32.findExportByName(nm);
                if (exp) Interceptor.attach(exp, { onLeave() { hookInitScreen(); } });
              });
        }
    },
};
"""


def wslpath_w(p: Path) -> str:
    return subprocess.run(["wslpath", "-w", str(p)],
                          capture_output=True, text=True, check=True).stdout.strip()


def main(argv=None) -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--remote", default="cutestation.soy:27042")
    ap.add_argument("--timeout-s", type=float, default=20.0)
    ap.add_argument("--frames", type=int, default=10)
    ap.add_argument("--out", type=Path, default=None)
    args = ap.parse_args(argv)

    dm = frida.get_device_manager()
    try:
        device = dm.add_remote_device(args.remote)
    except frida.InvalidArgumentError:
        device = dm.get_device(args.remote)

    # Stage the freshly-built drop-in next to the SGL DLL + assets so its
    # own exe-directory resolves ddraw_Dll.dll under frida's env-less spawn.
    staged = ASSET_CWD / "openmare-probe.exe"
    shutil.copy2(DROPIN_EXE, staged)
    win_exe = wslpath_w(staged)
    win_cwd = wslpath_w(ASSET_CWD)
    target_args = ["--hide-window", "--frames", str(args.frames), "--allow-multi"]

    calls: list[dict] = []
    done = threading.Event()

    # The -debug drop-in is a console-subsystem exe; under frida's suspended
    # spawn it BLOCKS on its first stderr write unless we give it real stdio
    # pipes.  Without stdio='pipe' the process never progresses past CRT
    # init, sgl_InitScreen never runs, and the agent sees zero calls.
    def on_output(_pid, fd, data):
        try:
            for ln in data.decode("utf-8", "replace").splitlines():
                if ln.strip():
                    print(f"[child fd{fd}] {ln}", file=sys.stderr)
        except Exception:
            pass
    device.on("output", on_output)

    def on_message(message, _data):
        if message.get("type") == "error":
            print(f"[frida-error] {message}", file=sys.stderr); return
        if message.get("type") != "send":
            return
        p = message.get("payload") or {}
        k = p.get("kind")
        if k == "log":
            print(f"[agent] {p.get('msg')}", file=sys.stderr)
        elif k == "ready":
            print("[ready]", file=sys.stderr)
        elif k == "call":
            calls.append(p)
            tag = "INIT" if p["in_init"] else "    "
            print(f"[{tag}] +{p['t_ms']}ms {p['api']} {json.dumps(p['detail'])}",
                  file=sys.stderr)
            for f in p["bt"]:
                print(f"          {f}", file=sys.stderr)

    pid = device.spawn([win_exe, *target_args], cwd=win_cwd, stdio="pipe")
    session = device.attach(pid)
    script = session.create_script(AGENT_JS)
    script.on("message", on_message)
    script.load()
    script.exports_sync.init()
    device.resume(pid)
    done.wait(timeout=args.timeout_s)

    try:
        script.unload(); session.detach(); device.kill(pid)
    except Exception as e:
        print(f"[teardown-warn] {e}", file=sys.stderr)

    if args.out:
        args.out.parent.mkdir(parents=True, exist_ok=True)
        args.out.write_text(json.dumps(calls, indent=2))
        print(f"\nwrote {args.out} ({len(calls)} calls)", file=sys.stderr)
    return 0 if calls else 1


if __name__ == "__main__":
    sys.exit(main())
