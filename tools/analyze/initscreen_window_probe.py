#!/usr/bin/env python3
"""
initscreen_window_probe.py — empirical probe for the WS_POPUP-takeover
hypothesis (docs/findings/ddraw-dll.md §"Where the WS_POPUP / desktop-
size takeover lives").

Reads, immediately after sgl_InitScreen returns:
  - The returned Screen pointer
  - Screen+0x50  (the "fullscreen" flag the activate-time gate reads)
  - Screen+0x4c  (the bound HWND)
  - The HWND's GWL_STYLE and GWL_EXSTYLE
  - The HWND's current rect (GetWindowRect)

If +0x50 == 0 but the style is already WS_POPUP / size = desktop,
the takeover happened EARLIER than activate's gate (= activate isn't
where to hook).  If +0x50 != 0, dump where it gets written via a
back-trace memwatch (Stalker-based).

Targets retail Patrician3.exe by default; pass --drop-in to launch the
OpenMare drop-in (build/openmare-debug.exe) instead.  Both ride the same
SGL DLL (ddraw_Dll.dll), so the same hook fires either way; the
distinction is only in what fullscreen/flags arg the engine passes.

Usage:
    # retail
    nix develop --command python3 tools/analyze/initscreen_window_probe.py \\
        --remote cutestation.soy:27042 --out runs/initscreen_window_probe.json

    # drop-in
    nix develop --command python3 tools/analyze/initscreen_window_probe.py \\
        --drop-in --out runs/initscreen_window_probe-dropin.json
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
RETAIL_EXE = ROOT / "vendor" / "original" / "Patrician3.exe"
DROPIN_EXE = ROOT / "build"  / "openmare-debug.exe"
ASSET_CWD  = ROOT / "vendor" / "original"

AGENT_JS = r"""
const WS_POPUP_FLAG  = 0x80000000;

let g_mod = null;
let g_sgl = null;
let g_t0  = 0;
let g_snapshots = [];
let g_done = false;

function nowMs() { return Date.now() - g_t0; }

function readScreen(s) {
    if (!s || s.isNull()) return null;
    try {
        return {
            field_00_vtable: s.readU32(),
            field_4c_hwnd:   s.add(0x4c).readU32(),
            field_50_full:   s.add(0x50).readU32(),
            field_58_w:      s.add(0x58).readU32(),
            field_5c_h:      s.add(0x5c).readU32(),
            field_60_bpp:    s.add(0x60).readU32(),
        };
    } catch (e) {
        return { error: String(e) };
    }
}

function attachSGL() {
    if (g_sgl) return true;
    const m = Process.findModuleByName('ddraw_Dll.dll')
           || Process.findModuleByName('ddraw_dll.dll');
    if (!m) return false;
    g_sgl = m;
    send({kind: 'log', msg: 'SGL DLL @ ' + m.base.toString()});

    // sgl_InitScreen export — wrap onLeave to snapshot screen state.
    const initScreen = m.findExportByName('sgl_InitScreen');
    if (!initScreen) {
        send({kind: 'log', msg: 'no sgl_InitScreen export'});
        return true;
    }
    send({kind: 'log', msg: 'sgl_InitScreen @ ' + initScreen.toString()});

    const user32 = Process.getModuleByName('user32.dll');
    const GetWindowLongA = new NativeFunction(
        user32.findExportByName('GetWindowLongA'),
        'int32', ['pointer', 'int32'], 'stdcall');
    const GetWindowRect = new NativeFunction(
        user32.findExportByName('GetWindowRect'),
        'int32', ['pointer', 'pointer'], 'stdcall');

    function hookOne(addr, label) {
        Interceptor.attach(addr, {
            onEnter: function (args) {
                this._hwnd = args[0];
                this._fullscreen = args[1].toInt32();
                this._flags = args[2].toInt32();
                this._dims = args[3];
                this._label = label;
                send({kind: 'log',
                      msg: label + ' ENTER hwnd=' + this._hwnd +
                           ' fullscreen=' + this._fullscreen +
                           ' flags=' + this._flags});
            },
            onLeave: onLeaveCapture,
        });
        send({kind: 'log', msg: 'hooked ' + label + ' @ ' + addr.toString()});
    }

    function onLeaveCapture(rv) {
        const screen = rv;
        const snap = readScreen(screen);
        let styles = null;
        try {
            const style = GetWindowLongA(this._hwnd, -16) >>> 0;
            const ex    = GetWindowLongA(this._hwnd, -20) >>> 0;
            const rectBuf = Memory.alloc(16);
            GetWindowRect(this._hwnd, rectBuf);
            styles = {
                GWL_STYLE: style,
                GWL_EXSTYLE: ex,
                is_WS_POPUP:  (style & WS_POPUP_FLAG) !== 0,
                is_WS_CAPTION: (style & 0x00C00000) === 0x00C00000,
                rect: {
                    left:   rectBuf.readS32(),
                    top:    rectBuf.add(4).readS32(),
                    right:  rectBuf.add(8).readS32(),
                    bottom: rectBuf.add(12).readS32(),
                },
            };
        } catch (e) {
            styles = { error: String(e) };
        }
        const entry = {
            kind: 'after_initscreen',
            label: this._label,
            t_ms: nowMs(),
            hwnd_arg: this._hwnd.toInt32(),
            fullscreen_arg: this._fullscreen,
            flags_arg: this._flags,
            screen_ptr: screen.toUInt32(),
            screen: snap,
            window: styles,
        };
        g_snapshots.push(entry);
        // Drop-in exits after `--frames N` and destroys the script before
        // python can call drain().  Stream each snapshot inline so the
        // host sees it even if the process dies seconds later.
        send({kind: 'snapshot', n: g_snapshots.length, entry: entry});
    }

    hookOne(initScreen, 'sgl_InitScreen[DLL_export]');

    // Also hook the engine-side thunk FUN_004bb590 just in case the engine
    // path skips the slot rebinding by some delay-load magic.  Retail-only:
    // the drop-in's code lives at totally different RVAs.
    const engineModule = Process.findModuleByName('Patrician3.exe');
    if (engineModule) {
        const thunk = engineModule.base.add(0x000bb590);
        hookOne(thunk, 'FUN_004bb590[thunk]');
    }

    return true;
}

rpc.exports = {
    init: function () {
        // Main image: either retail Patrician3.exe or the drop-in
        // (openmare-debug.exe / /tmp/openmare-*.exe via the launcher).
        // enumerateModules()[0] is always the main image on Windows.
        g_mod = Process.findModuleByName('Patrician3.exe')
             || Process.findModuleByName('openmare-debug.exe')
             || Process.enumerateModules()[0];
        if (!g_mod) { send({kind:'fatal', reason:'no module'}); return; }
        g_t0 = Date.now();
        send({kind:'ready', base: g_mod.base.toString(), name: g_mod.name});

        if (!attachSGL()) {
            const k32 = Process.getModuleByName('kernel32.dll');
            ['LoadLibraryA','LoadLibraryW',
             'LoadLibraryExA','LoadLibraryExW'].forEach(function (nm) {
                const exp = k32.findExportByName(nm);
                if (!exp) return;
                Interceptor.attach(exp, {
                    onLeave: function () { attachSGL(); }
                });
            });
        }

        // Bail-out
        setTimeout(function () {
            if (!g_done) {
                g_done = true;
                send({kind: 'done', n: g_snapshots.length});
            }
        }, 15000);
    },
    drain: function () { return g_snapshots; },
};
"""


def wslpath_w(p: Path) -> str:
    return subprocess.run(
        ["wslpath", "-w", str(p)],
        capture_output=True, text=True, check=True,
    ).stdout.strip()


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(
        description=__doc__,
        formatter_class=argparse.RawDescriptionHelpFormatter,
    )
    ap.add_argument("--remote", default="cutestation.soy:27042")
    ap.add_argument("--timeout-s", type=float, default=20.0)
    ap.add_argument("--out", type=Path, default=None)
    ap.add_argument(
        "--drop-in", action="store_true",
        help="Launch build/openmare-debug.exe instead of retail Patrician3.exe. "
             "CWD remains vendor/original so the drop-in's init_game_dir() "
             "falls back to the right asset/DLL directory.",
    )
    args = ap.parse_args(argv)

    dm = frida.get_device_manager()
    try:
        device = dm.add_remote_device(args.remote)
    except frida.InvalidArgumentError:
        device = dm.get_device(args.remote)

    if args.drop_in:
        # The drop-in lives in build/, away from the SGL DLL + CPR assets.
        # Under frida device.spawn() the nix-develop env (OPENMARE_GAME_DIR)
        # is NOT propagated, so the drop-in's init_game_dir() can't anchor
        # the DLL search dir and LoadLibraryA("ddraw_dll.dll") misses —
        # window-only mode, sgl_InitScreen never fires (n=0).  Fix: stage a
        # copy of the freshly-built exe INTO the asset dir (= the real game
        # dir; vendor/original is a symlink to it), so its own exe-directory
        # resolves ddraw_Dll.dll via the standard search, exactly like a
        # production drop-in sitting next to retail's DLLs.
        staged = ASSET_CWD / "openmare-probe.exe"
        shutil.copy2(DROPIN_EXE, staged)
        target_exe = staged
        # Drop-in CLI: --hide-window keeps the window state observable (style
        # mutations happen regardless of ShowWindow); --frames 10 keeps the
        # run short; --allow-multi sidesteps the singleton mutex in case
        # another openmare is alive.
        target_args = ["--hide-window", "--frames", "10", "--allow-multi"]
        print(f"[mode] drop-in: {target_exe} (staged from {DROPIN_EXE})",
              file=sys.stderr)
    else:
        target_exe = RETAIL_EXE
        target_args = ["/nointro"]
        print(f"[mode] retail:  {target_exe}", file=sys.stderr)

    win_exe = wslpath_w(target_exe)
    win_cwd = wslpath_w(ASSET_CWD)

    done = threading.Event()
    streamed: list[dict] = []

    def on_message(message, _data):
        if message.get("type") != "send":
            if message.get("type") == "error":
                print(f"[frida-error] {message}", file=sys.stderr)
            return
        p = message.get("payload") or {}
        kind = p.get("kind")
        if kind == "ready":
            print(f"[ready] base={p.get('base')} name={p.get('name')}",
                  file=sys.stderr)
        elif kind == "log":
            print(f"[agent] {p.get('msg')}", file=sys.stderr)
        elif kind == "snapshot":
            streamed.append(p["entry"])
            print(f"[snap] #{p.get('n')}", file=sys.stderr)
        elif kind == "done":
            print(f"[done] n={p.get('n')}", file=sys.stderr)
            done.set()
        elif kind == "fatal":
            print(f"[fatal] {p.get('reason')}", file=sys.stderr)
            done.set()

    pid = device.spawn([win_exe, *target_args], cwd=win_cwd)
    session = device.attach(pid)
    script = session.create_script(AGENT_JS)
    script.on("message", on_message)
    script.load()
    script.exports_sync.init()
    device.resume(pid)

    done.wait(timeout=args.timeout_s)

    # Prefer the streamed snapshots — the drop-in's --frames N exit can
    # kill the script before drain() runs.  Fall back to drain() only if
    # nothing streamed.
    snapshots: list[dict] = list(streamed)
    if not snapshots:
        try:
            snapshots = script.exports_sync.drain()
        except Exception as e:
            print(f"[drain-warn] {e}", file=sys.stderr)

    try:
        script.unload()
        session.detach()
        device.kill(pid)
    except Exception as e:
        print(f"[teardown-warn] {e}", file=sys.stderr)

    for s in snapshots:
        print(f"\n=== sgl_InitScreen snapshot (+{s['t_ms']} ms) ===", file=sys.stderr)
        print(f"  CALL ARGS: hwnd={s['hwnd_arg']:#x}, "
              f"fullscreen={s['fullscreen_arg']}, flags={s['flags_arg']}",
              file=sys.stderr)
        print(f"  RETURN: screen = {s['screen_ptr']:#x}", file=sys.stderr)
        sc = s.get("screen") or {}
        for k, v in sc.items():
            if isinstance(v, int):
                print(f"    screen.{k}: {v:#x} ({v})", file=sys.stderr)
            else:
                print(f"    screen.{k}: {v}", file=sys.stderr)
        wd = s.get("window") or {}
        if "GWL_STYLE" in wd:
            print(f"  HWND.style:    {wd['GWL_STYLE']:#010x}  "
                  f"is_POPUP={wd['is_WS_POPUP']}  "
                  f"is_CAPTION={wd['is_WS_CAPTION']}", file=sys.stderr)
            print(f"  HWND.ex_style: {wd['GWL_EXSTYLE']:#010x}", file=sys.stderr)
            r = wd["rect"]
            w = r["right"] - r["left"]
            h = r["bottom"] - r["top"]
            print(f"  HWND.rect:     ({r['left']},{r['top']}) → "
                  f"({r['right']},{r['bottom']})  ={w}×{h}",
                  file=sys.stderr)

    if args.out:
        args.out.parent.mkdir(parents=True, exist_ok=True)
        args.out.write_text(json.dumps(snapshots, indent=2))
        print(f"\nwrote {args.out}", file=sys.stderr)
    return 0 if snapshots else 1


if __name__ == "__main__":
    sys.exit(main())
