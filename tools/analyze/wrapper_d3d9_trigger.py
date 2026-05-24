#!/usr/bin/env python3
"""
wrapper_d3d9_trigger.py — find which IDirectDraw method on the wrapper's
fake-DDraw object triggers Direct3DCreate9.

Background (from docs/PROGRESS.md 2026-05-24 "IAT-patch hypothesis
falsified" session): the wrapper's IDirectDraw methods lazy-init
Direct3D9 from FOUR call sites:

    0x1801b2ef, 0x1801cbbb, 0x1801e232, 0x1801f81f

Each pattern is the same:
    if (g_idirect3d9 == NULL)
        g_idirect3d9 = Direct3DCreate9(D3D_SDK_VERSION);

Each of the four enclosing functions is some IDirectDraw vtable method
the wrapper exposes on its fake-DDraw object.

This script hooks all four sites + the wrapper's `DirectDrawCreate`
substitute (0x180462e0 — wait, no, that's CreateWindowExA's). Actually
DirectDrawCreate's substitute is at 0x18040b60 (`DirectDrawCreate ;-`
export → jmp 0x18040b60). We hook that too so we can correlate.

Then we spawn retail (or drop-in) and watch which sites fire and in
what order. Retail should fire at least one of the four (since
Direct3DCreate9 happens within sgl_InitHardware in retail traces).
Drop-in should fire NONE (since Direct3DCreate9 never fires for our
drop-in).

If retail fires site X, that tells us which IDirectDraw method the
engine calls that drop-in doesn't. Next step is to make the drop-in
do the same.

Usage:
    nix develop -c python3 tools/analyze/wrapper_d3d9_trigger.py --target retail
    nix develop -c python3 tools/analyze/wrapper_d3d9_trigger.py --target dropin
"""
from __future__ import annotations

import argparse
import os
import shutil
import subprocess
import sys
import threading
import time
from pathlib import Path

import frida

ROOT       = Path(__file__).resolve().parent.parent.parent
RETAIL_EXE = ROOT / "vendor" / "original" / "Patrician3.exe"
DROPIN_EXE = ROOT / "build" / "openmare-debug.exe"
ASSET_CWD  = ROOT / "vendor" / "original"

DDRAW_BASE = 0x18000000  # wrapper image base (no ASLR — observed @ 0x5000000 too)

# RVAs of the four Direct3DCreate9 lazy-init sites in the wrapper
LAZY_INIT_SITES = [
    (0x1b2ef, "site_A"),
    (0x1cbbb, "site_B"),
    (0x1e232, "site_C"),
    (0x1f81f, "site_D"),
]

# Wrapper's DirectDrawCreate substitute body (exported jumps here)
WRAPPER_DDCREATE_RVA = 0x40b60

# Wrapper's CreateWindowExA substitute body (IAT slot points here)
WRAPPER_CWA_RVA = 0x462e0

# Wrapper's ShowWindow substitute body — fetched via the live IAT
# slot read since the prologue is 0x18001f00 thunk.
WRAPPER_SW_THUNK_RVA = 0x1f00

# The probe + sgl_InitHardware (in the engine SGL DLL) — for timeline correlation
SGL_DLL_BASE     = 0x05000000
SGL_PROBE_RVA    = 0x2eb0
SGL_INITHW_RVA   = 0x19d50

# Agent JS — inline (we don't need the full openmare-agent.js for this
# tiny diagnostic; just a fresh probe-only script).
AGENT_JS = r"""
const DDRAW_BASE = ptr('0x18000000');
const SGL_DLL_BASE = ptr('0x05000000');

const SITES = {{SITES}};   // injected
const SGL_PROBE_RVA  = {{SGL_PROBE_RVA}};
const SGL_INITHW_RVA = {{SGL_INITHW_RVA}};
const WRAPPER_DDCREATE_RVA = {{WRAPPER_DDCREATE_RVA}};
const WRAPPER_CWA_RVA      = {{WRAPPER_CWA_RVA}};

let t0 = Date.now();
function nowMs() { return Date.now() - t0; }

function attachAt(mod, rva, label) {
    try {
        const addr = mod.add(rva);
        Interceptor.attach(addr, {
            onEnter: function (args) {
                send({kind: 'hit', label: label, t_ms: nowMs(),
                      thread: Process.getCurrentThreadId(),
                      retaddr: this.returnAddress.toString()});
            }
        });
        send({kind: 'log', msg: 'attached ' + label + ' @ ' + addr});
    } catch (e) {
        send({kind: 'log', msg: 'ATTACH FAILED ' + label + ': ' + e.message});
    }
}

function armDDraw() {
    const ddraw = Process.findModuleByName('DDRAW.dll')
                || Process.findModuleByName('ddraw.dll');
    if (!ddraw) {
        send({kind: 'log', msg: 'ddraw.dll not loaded; arming LoadLibrary'});
        return false;
    }
    for (const [rva, label] of SITES) {
        attachAt(ddraw.base, rva, 'ddraw.' + label);
    }
    attachAt(ddraw.base, WRAPPER_DDCREATE_RVA, 'ddraw.DirectDrawCreate_body');
    attachAt(ddraw.base, WRAPPER_CWA_RVA,      'ddraw.CreateWindowExA_body');
    // Direct3DCreate9 itself + chain to CreateDevice
    const d3d9 = Process.findModuleByName('d3d9.dll');
    if (d3d9) {
        const dc9 = d3d9.findExportByName('Direct3DCreate9');
        if (dc9) {
            let cd_hooked = false;
            Interceptor.attach(dc9, {
                onEnter: function (args) {
                    send({kind: 'hit', label: 'd3d9.Direct3DCreate9',
                          t_ms: nowMs(),
                          thread: Process.getCurrentThreadId(),
                          retaddr: this.returnAddress.toString()});
                },
                onLeave: function (retval) {
                    if (cd_hooked) return;
                    if (retval.isNull()) return;
                    try {
                        const vtable = retval.readPointer();
                        // IDirect3D9 vtable: CreateDevice at idx 16 → byte 0x40
                        const cd = vtable.add(0x40).readPointer();
                        Interceptor.attach(cd, {
                            onEnter: function (args) {
                                send({kind: 'hit',
                                      label: 'd3d9.IDirect3D9::CreateDevice',
                                      t_ms: nowMs(),
                                      thread: Process.getCurrentThreadId(),
                                      retaddr: this.returnAddress.toString()});
                            }
                        });
                        cd_hooked = true;
                        send({kind: 'log',
                              msg: 'attached IDirect3D9::CreateDevice @ ' + cd});
                    } catch (e) {
                        send({kind: 'log',
                              msg: 'CreateDevice hook failed: ' + e.message});
                    }
                }
            });
            send({kind: 'log', msg: 'attached d3d9.Direct3DCreate9'});
        }
    } else {
        send({kind: 'log', msg: 'd3d9.dll not loaded yet (it should statically'+
                                ' load with ddraw.dll — odd)'});
    }
    return true;
}

function armSGL() {
    const sgl = Process.findModuleByName('ddraw_Dll.dll')
              || Process.findModuleByName('ddraw_dll.dll');
    if (!sgl) {
        send({kind: 'log', msg: 'SGL DLL not loaded yet'});
        return false;
    }
    attachAt(sgl.base, SGL_INITHW_RVA, 'sgl.InitHardware_enter');
    Interceptor.attach(sgl.base.add(SGL_INITHW_RVA), {
        onLeave: function (retval) {
            send({kind: 'hit', label: 'sgl.InitHardware_LEAVE',
                  t_ms: nowMs(), thread: Process.getCurrentThreadId(),
                  retval: retval.toString()});
        }
    });
    attachAt(sgl.base, SGL_PROBE_RVA,  'sgl.probe_enter');
    Interceptor.attach(sgl.base.add(SGL_PROBE_RVA), {
        onLeave: function (retval) {
            send({kind: 'hit', label: 'sgl.probe_LEAVE',
                  t_ms: nowMs(), thread: Process.getCurrentThreadId(),
                  retval: retval.toString()});
        }
    });
    return true;
}

// Try immediate attach; if either is missing, watch LoadLibrary*
let ddrawArmed = armDDraw();
let sglArmed   = armSGL();
if (!ddrawArmed || !sglArmed) {
    const k32 = Process.getModuleByName('kernel32.dll');
    ['LoadLibraryA', 'LoadLibraryW',
     'LoadLibraryExA', 'LoadLibraryExW'].forEach(function (nm) {
        const exp = k32.findExportByName(nm);
        if (!exp) return;
        Interceptor.attach(exp, {
            onLeave: function (retval) {
                if (!ddrawArmed) ddrawArmed = armDDraw();
                if (!sglArmed)   sglArmed   = armSGL();
            }
        });
    });
}

rpc.exports = {
    ping: () => 1,
};
send({kind: 'ready'});
"""


def wslpath_w(p: Path) -> str:
    return subprocess.run(
        ["wslpath", "-w", str(p)],
        capture_output=True, text=True, check=True,
    ).stdout.strip()


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__,
        formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--remote", default=os.environ.get(
        "OPENMARE_FRIDA_REMOTE", "cutestation.soy:27042"))
    ap.add_argument("--target", choices=["dropin", "retail"], required=True)
    ap.add_argument("--duration-ms", type=int, default=5000)
    args = ap.parse_args()

    if args.target == "dropin":
        stamp = os.getpid()
        tmp_exe = Path(f"/tmp/openmare-trigger-{stamp}.exe")
        shutil.copy2(DROPIN_EXE, tmp_exe)
        try:
            win_exe = wslpath_w(tmp_exe)
            win_cwd = wslpath_w(ASSET_CWD)
            argv = [win_exe, "--frames", "10000"]
            return run(args.remote, argv, win_cwd, args.duration_ms, "dropin")
        finally:
            tmp_exe.unlink(missing_ok=True)
    else:
        win_exe = wslpath_w(RETAIL_EXE)
        win_cwd = wslpath_w(ASSET_CWD)
        argv = [win_exe, "/nointro"]
        return run(args.remote, argv, win_cwd, args.duration_ms, "retail")


def run(remote, argv, win_cwd, duration_ms, label) -> int:
    sites_str = "[" + ", ".join(
        f"[0x{rva:x}, '{name}']" for rva, name in LAZY_INIT_SITES
    ) + "]"
    agent_src = (
        AGENT_JS
        .replace("{{SITES}}", sites_str)
        .replace("{{SGL_PROBE_RVA}}",      f"0x{SGL_PROBE_RVA:x}")
        .replace("{{SGL_INITHW_RVA}}",     f"0x{SGL_INITHW_RVA:x}")
        .replace("{{WRAPPER_DDCREATE_RVA}}", f"0x{WRAPPER_DDCREATE_RVA:x}")
        .replace("{{WRAPPER_CWA_RVA}}",     f"0x{WRAPPER_CWA_RVA:x}")
    )

    dm = frida.get_device_manager()
    try:
        device = dm.add_remote_device(remote)
    except frida.InvalidArgumentError:
        device = dm.get_device(remote)

    ready = threading.Event()
    hits = []

    def on_message(message, _data):
        if message.get("type") == "error":
            print(f"[frida-error] {message}", file=sys.stderr)
            return
        if message.get("type") != "send":
            return
        p = message.get("payload") or {}
        kind = p.get("kind")
        if kind == "ready":
            ready.set()
        elif kind == "log":
            print(f"[{label}/log] {p.get('msg')}")
        elif kind == "hit":
            hits.append(p)
            print(f"[{label}/hit] t={p.get('t_ms'):4d}ms "
                  f"{p.get('label'):40s} "
                  f"retaddr={p.get('retaddr')} "
                  f"thr={p.get('thread')}"
                  + (f" ret={p.get('retval')}" if p.get('retval') else ""))

    print(f"[{label}] spawning {argv[0]} (cwd {win_cwd})")
    pid = device.spawn(argv, cwd=win_cwd)
    session = device.attach(pid)
    script = session.create_script(agent_src)
    script.on("message", on_message)
    script.load()
    device.resume(pid)
    if not ready.wait(timeout=5):
        print(f"[{label}] agent never reached ready", file=sys.stderr)
        device.kill(pid)
        return 1

    time.sleep(duration_ms / 1000.0)

    # Summarize
    print(f"\n[{label}] === SUMMARY ({len(hits)} hits) ===")
    by_label: dict[str, list] = {}
    for h in hits:
        by_label.setdefault(h["label"], []).append(h)
    for k in sorted(by_label):
        v = by_label[k]
        print(f"  {k:40s} fired {len(v):3d}× "
              f"first={v[0]['t_ms']}ms")

    # Which lazy-init sites fired
    print(f"\n[{label}] === LAZY-INIT SITES ===")
    fired = [lbl for lbl in by_label if any(s in lbl for s in ('site_A','site_B','site_C','site_D'))]
    if fired:
        print(f"  fired: {fired}")
    else:
        print(f"  NONE fired — Direct3DCreate9 path never entered")

    script.unload()
    session.detach()
    device.kill(pid)
    return 0


if __name__ == "__main__":
    sys.exit(main())
