#!/usr/bin/env python3
"""
ddraw_vtable_trace.py — trace which methods on the wrapper's fake
IDirectDraw object the engine actually calls.

Background. The wrapper `vendor/original/ddraw.dll` exports
`DirectDrawCreate` (and friends); its body @ RVA 0x40b60 returns a
fake-DDraw object whose layout is 8 contiguous vtable pointers (one
per supported COM interface):

    [obj+0x00] = IDirectDraw   vtable @ 0x1813d760 (23 methods)
    [obj+0x04] = IDirectDraw2  vtable @ 0x1813d6ec (24 methods)
    [obj+0x08] = IDirectDraw4  vtable @ 0x1813d664 (~30 methods)
    [obj+0x0c] = IDirectDraw7  vtable @ 0x1813d5d4 (30 methods)
    [obj+0x10] = IDirect3D     vtable @ 0x1813d5a8 (~10 methods)
    [obj+0x14] = IDirect3D2    vtable @ 0x1813d57c
    [obj+0x18] = IDirect3D3    vtable @ 0x1813d540
    [obj+0x1c] = IDirect3D7    vtable @ 0x1813d518

When the engine calls `QueryInterface` to upgrade IDirectDraw →
IDirectDraw7, the wrapper returns a pointer offset within the SAME
object — and the *vtable pointer* there is one of the addresses
above.  We can therefore identify which interface a hook fired on
purely by the vtable address, and we don't need to chase
QueryInterface — we can hook every slot of every vtable up front.

Per-target output: `runs/ddraw-vtable-trace/<target>-<stamp>/calls.jsonl`
plus a one-line summary printed to stdout.

Usage:
    nix develop -c python3 tools/analyze/ddraw_vtable_trace.py --target retail
    nix develop -c python3 tools/analyze/ddraw_vtable_trace.py --target dropin
    nix develop -c python3 tools/analyze/ddraw_vtable_trace.py --diff \\
        runs/ddraw-vtable-trace/retail-*/calls.jsonl \\
        runs/ddraw-vtable-trace/dropin-*/calls.jsonl
"""
from __future__ import annotations

import argparse
import datetime as dt
import glob
import json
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
DROPIN_EXE = ROOT / "build"   / "openmare-debug.exe"
ASSET_CWD  = ROOT / "vendor"  / "original"
OUT_ROOT   = ROOT / "runs"    / "ddraw-vtable-trace"

# Wrapper vtable bases (from r2 on vendor/original/ddraw.dll — see top docstring)
# {vtable_va: (interface_name, method_count, method_names[])}
IDD_METHODS  = [
    "QueryInterface", "AddRef", "Release",
    "Compact", "CreateClipper", "CreatePalette",
    "CreateSurface", "DuplicateSurface", "EnumDisplayModes",
    "EnumSurfaces", "FlipToGDISurface", "GetCaps",
    "GetDisplayMode", "GetFourCCCodes", "GetGDISurface",
    "GetMonitorFrequency", "GetScanLine", "GetVerticalBlankStatus",
    "Initialize", "RestoreDisplayMode", "SetCooperativeLevel",
    "SetDisplayMode", "WaitForVerticalBlank",
]
IDD2_METHODS = IDD_METHODS + ["GetAvailableVidMem"]
IDD4_METHODS = IDD2_METHODS + [
    "GetSurfaceFromDC", "RestoreAllSurfaces", "TestCooperativeLevel",
    "GetDeviceIdentifier",
]
IDD7_METHODS = IDD4_METHODS + ["StartModeTest", "EvaluateMode"]
# IDirect3D (v1..v3) — keeps QI/AddRef/Release first
ID3D1_METHODS = ["QueryInterface", "AddRef", "Release",
    "Initialize", "EnumDevices", "CreateLight", "CreateMaterial",
    "CreateViewport", "FindDevice"]
ID3D2_METHODS = ID3D1_METHODS + ["CreateDevice"]
ID3D3_METHODS = ID3D2_METHODS + ["CreateVertexBuffer", "EnumZBufferFormats", "EvictManagedTextures"]
# IDirect3D7 dropped legacy methods — vtable is different shape
ID3D7_METHODS = ["QueryInterface", "AddRef", "Release",
    "EnumDevices", "CreateDevice", "CreateVertexBuffer",
    "EnumZBufferFormats", "EvictManagedTextures"]

VTABLES = {
    0x1813d760: ("IDirectDraw",   IDD_METHODS),
    0x1813d6ec: ("IDirectDraw2",  IDD2_METHODS),
    0x1813d664: ("IDirectDraw4",  IDD4_METHODS),
    0x1813d5d4: ("IDirectDraw7",  IDD7_METHODS),
    0x1813d5a8: ("IDirect3D",     ID3D1_METHODS),
    0x1813d57c: ("IDirect3D2",    ID3D2_METHODS),
    0x1813d540: ("IDirect3D3",    ID3D3_METHODS),
    0x1813d518: ("IDirect3D7",    ID3D7_METHODS),
}

# Inline agent — we hook the bodies of each vtable slot by RVA, dynamically.
#
# Per-method arg-capture spec — how many extra args to grab past `this`,
# and whether to dereference IID pointers (for QI).
#
# QueryInterface — 2 args: REFIID, void** out
# SetCooperativeLevel — 2 args: HWND, DWORD flags
# SetDisplayMode (IDD)  — 3 args: width, height, bpp
# SetDisplayMode (IDD2/4/7) — 5 args: width, height, bpp, refresh, flags
# CreateSurface — 3 args: DDSURFACEDESC*, LPDDSURFACE*, IUnknown*
# EnumDisplayModes — 4 args: flags, DDSURFACEDESC*, ctx, callback
# CreateClipper — 3 args: flags, LPDDCLIPPER*, IUnknown*
# RestoreDisplayMode — 0 extra args
AGENT_JS = r"""
const VTABLES = {{VTABLES}};   // {rva: [iface, [m0, m1, ...]]}

// Per-method capture spec:
//   args:  N        => grab N extra args after `this` as hex ptrs/ints
//   iid:   true     => first extra arg is REFIID — dump 16 bytes
//   desc:  N|null   => N extra args are DDSURFACEDESC* — dump first 8 dwords
const CAPTURE_SPEC = {
    'QueryInterface':      { args: 2, iid: true },
    'SetCooperativeLevel': { args: 2 },
    'SetDisplayMode':      { args: 5 },   // IDD only uses 3; IDD2+ uses 5. Reading 5 is safe.
    'CreateSurface':       { args: 3, desc: 1 },
    'EnumDisplayModes':    { args: 4, desc: 2 },  // 2nd arg is DDSURFACEDESC*
    'CreateClipper':       { args: 3 },
    'RestoreDisplayMode':  { args: 0 },
    'AddRef':              { args: 0 },
    'Release':             { args: 0 },
    'WaitForVerticalBlank':{ args: 0 },
};

let t0 = Date.now();
function nowMs() { return Date.now() - t0; }

let armed = false;
const installed = new Set();

function readArgs(args, method) {
    const spec = CAPTURE_SPEC[method];
    if (!spec) return null;
    const out = { extra: [] };
    for (let k = 0; k < spec.args; k++) {
        out.extra.push(args[1 + k].toString());
    }
    if (spec.iid) {
        try {
            const guidPtr = args[1];
            out.iid_bytes = [];
            for (let b = 0; b < 16; b++) {
                out.iid_bytes.push(guidPtr.add(b).readU8());
            }
        } catch (e) { out.iid_err = e.message; }
    }
    if (spec.desc !== undefined) {
        // args[spec.desc] holds the DDSURFACEDESC* (1-indexed from `this`)
        try {
            const descPtr = args[spec.desc];
            out.desc = [];
            for (let w = 0; w < 8; w++) {
                out.desc.push(descPtr.add(w * 4).readU32());
            }
        } catch (e) { out.desc_err = e.message; }
    }
    return out;
}

function armAll() {
    const mod = Process.findModuleByName('DDRAW.dll')
             || Process.findModuleByName('ddraw.dll');
    if (!mod) return false;
    const base = mod.base;
    for (const rvaStr of Object.keys(VTABLES)) {
        const rva = parseInt(rvaStr);
        const [iface, names] = VTABLES[rvaStr];
        const vtable = base.add(rva);
        for (let i = 0; i < names.length; i++) {
            const slotAddr = vtable.add(i * 4);
            let fnAddr;
            try { fnAddr = slotAddr.readPointer(); }
            catch (e) { continue; }
            if (fnAddr.isNull()) continue;
            const lo = base;
            const hi = base.add(mod.size);
            if (fnAddr.compare(lo) < 0 || fnAddr.compare(hi) >= 0) continue;
            const key = iface + '.' + i;
            if (installed.has(key)) continue;
            installed.add(key);
            const method = names[i];
            try {
                Interceptor.attach(fnAddr, {
                    onEnter: function (args) {
                        const captured = readArgs(args, method);
                        send({kind: 'call', iface: iface, slot: i,
                              method: method, t_ms: nowMs(),
                              retaddr: this.returnAddress.toString(),
                              this_arg: args[0].toString(),
                              thread: Process.getCurrentThreadId(),
                              captured: captured});
                    }
                });
            } catch (e) {
                send({kind: 'log', msg: 'attach failed ' + key +
                      ' @ ' + fnAddr + ': ' + e.message});
            }
        }
    }
    send({kind: 'log', msg: 'armed ' + installed.size + ' vtable slots'});
    return true;
}

armed = armAll();
if (!armed) {
    send({kind: 'log', msg: 'ddraw.dll not loaded; arming LoadLibrary watch'});
    const k32 = Process.getModuleByName('kernel32.dll');
    ['LoadLibraryA', 'LoadLibraryW', 'LoadLibraryExA', 'LoadLibraryExW'].forEach(nm => {
        const exp = k32.findExportByName(nm);
        if (!exp) return;
        Interceptor.attach(exp, {
            onLeave: function (retval) {
                if (!armed) armed = armAll();
            }
        });
    });
}

// Independent d3d9 chain — Direct3DCreate9 onLeave → vtable[0x40] CreateDevice
let d3d9Armed = false;
function armD3D9() {
    if (d3d9Armed) return;
    const d3d9 = Process.findModuleByName('d3d9.dll');
    if (!d3d9) return;
    const dc9 = d3d9.findExportByName('Direct3DCreate9');
    if (!dc9) return;
    let cdHooked = false;
    Interceptor.attach(dc9, {
        onLeave: function (retval) {
            send({kind: 'call', iface: 'd3d9', slot: -1,
                  method: 'Direct3DCreate9', t_ms: nowMs(),
                  retaddr: this.returnAddress.toString(),
                  this_arg: '0x0', thread: Process.getCurrentThreadId(),
                  captured: {retval: retval.toString()}});
            if (cdHooked || retval.isNull()) return;
            try {
                const cd = retval.readPointer().add(0x40).readPointer();
                Interceptor.attach(cd, {
                    onEnter: function (args) {
                        // IDirect3D9::CreateDevice(adapter, devType, hFocus, behavior, ppParams, ppDevice)
                        const hFocus = args[3];
                        const ppp = args[5];
                        let windowed = '?';
                        try { windowed = ppp.add(0x20).readU32().toString(); }
                        catch (e) {}
                        send({kind: 'call', iface: 'd3d9', slot: 16,
                              method: 'CreateDevice', t_ms: nowMs(),
                              retaddr: this.returnAddress.toString(),
                              this_arg: args[0].toString(),
                              thread: Process.getCurrentThreadId(),
                              captured: {extra: [hFocus.toString(),
                                                 windowed]}});
                    }
                });
                cdHooked = true;
                send({kind: 'log', msg: 'd3d9 CreateDevice hook armed'});
            } catch (e) {
                send({kind: 'log', msg: 'CreateDevice hook fail: ' + e.message});
            }
        }
    });
    d3d9Armed = true;
    send({kind: 'log', msg: 'd3d9 Direct3DCreate9 hook armed'});
}
armD3D9();
if (!d3d9Armed) {
    const k32 = Process.getModuleByName('kernel32.dll');
    ['LoadLibraryA', 'LoadLibraryW', 'LoadLibraryExA', 'LoadLibraryExW'].forEach(nm => {
        const exp = k32.findExportByName(nm);
        if (!exp) return;
        Interceptor.attach(exp, { onLeave: function (rv) { armD3D9(); } });
    });
}

rpc.exports = { ping: () => 1 };
send({kind: 'ready'});
"""


def wslpath_w(p: Path) -> str:
    return subprocess.run(
        ["wslpath", "-w", str(p)],
        capture_output=True, text=True, check=True,
    ).stdout.strip()


def render_agent_js() -> str:
    """Serialise the python VTABLES dict into a JS-friendly object."""
    payload = {}
    for va, (iface, methods) in VTABLES.items():
        rva = va - 0x18000000
        payload[str(rva)] = [iface, methods]
    return AGENT_JS.replace("{{VTABLES}}", json.dumps(payload))


def collect_run(remote: str, target: str, duration_ms: int,
                extra_args: list[str], tag: str | None) -> Path:
    stamp = dt.datetime.now().strftime("%Y%m%d-%H%M%S")
    suffix = f"-{tag}" if tag else ""
    out_dir = OUT_ROOT / f"{target}{suffix}-{stamp}"
    out_dir.mkdir(parents=True, exist_ok=True)
    calls_path = out_dir / "calls.jsonl"

    if target == "dropin":
        tmp_exe = Path(f"/tmp/openmare-vtrace-{os.getpid()}.exe")
        shutil.copy2(DROPIN_EXE, tmp_exe)
        try:
            argv = [wslpath_w(tmp_exe), "--frames", "10000"]
            argv.extend(extra_args)
            return _run(remote, argv, wslpath_w(ASSET_CWD), duration_ms,
                        target, calls_path)
        finally:
            tmp_exe.unlink(missing_ok=True)
    else:
        argv = [wslpath_w(RETAIL_EXE), "/nointro"]
        argv.extend(extra_args)
        return _run(remote, argv, wslpath_w(ASSET_CWD), duration_ms,
                    target, calls_path)


def _run(remote, argv, cwd, duration_ms, label, calls_path: Path) -> Path:
    agent_src = render_agent_js()

    dm = frida.get_device_manager()
    try:
        device = dm.add_remote_device(remote)
    except Exception:
        device = next(d for d in dm.enumerate_devices() if remote in d.name)

    ready = threading.Event()
    calls = []
    log_lines = []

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
            log_lines.append(p["msg"])
            print(f"[{label}/log] {p['msg']}")
        elif kind == "call":
            calls.append(p)

    print(f"[{label}] spawning {argv[0]} (cwd {cwd}) → {calls_path}")
    pid = device.spawn(argv, cwd=cwd)
    session = device.attach(pid)
    script = session.create_script(agent_src)
    script.on("message", on_message)
    script.load()
    device.resume(pid)
    if not ready.wait(timeout=5):
        print(f"[{label}] agent never reached ready", file=sys.stderr)
        device.kill(pid)
        sys.exit(1)

    time.sleep(duration_ms / 1000.0)

    with calls_path.open("w") as fh:
        for c in calls:
            fh.write(json.dumps(c) + "\n")

    # Summary
    by_iface: dict[str, dict[str, int]] = {}
    for c in calls:
        d = by_iface.setdefault(c["iface"], {})
        d[c["method"]] = d.get(c["method"], 0) + 1
    print(f"\n[{label}] === SUMMARY ({len(calls)} calls) ===")
    for iface in sorted(by_iface):
        rows = by_iface[iface]
        total = sum(rows.values())
        print(f"  {iface:16s} {total:5d} calls "
              f"across {len(rows)} method(s)")
        for m in sorted(rows, key=lambda k: -rows[k]):
            print(f"    {m:30s} {rows[m]:5d}×")

    script.unload()
    session.detach()
    device.kill(pid)
    return calls_path


def cmd_diff(retail_path: Path, dropin_path: Path) -> int:
    def load(p: Path) -> dict[tuple[str, str], int]:
        counts: dict[tuple[str, str], int] = {}
        with p.open() as fh:
            for line in fh:
                c = json.loads(line)
                key = (c["iface"], c["method"])
                counts[key] = counts.get(key, 0) + 1
        return counts

    r = load(retail_path)
    d = load(dropin_path)
    all_keys = sorted(set(r) | set(d))

    print(f"{'iface':16s} {'method':30s} {'retail':>8s} {'dropin':>8s} {'verdict':>14s}")
    print("-" * 80)
    retail_only = []
    dropin_only = []
    for k in all_keys:
        rc = r.get(k, 0)
        dc = d.get(k, 0)
        if rc and not dc:
            verdict = "RETAIL ONLY"
            retail_only.append(k)
        elif dc and not rc:
            verdict = "dropin only"
            dropin_only.append(k)
        elif rc == dc:
            verdict = "ok"
        else:
            verdict = "count diff"
        if verdict != "ok":
            print(f"{k[0]:16s} {k[1]:30s} {rc:8d} {dc:8d} {verdict:>14s}")
    print()
    print(f"=== RETAIL-ONLY methods ({len(retail_only)}) — these are the gate suspects ===")
    for iface, method in retail_only:
        print(f"  {iface}::{method}")
    print()
    print(f"=== DROPIN-ONLY methods ({len(dropin_only)}) ===")
    for iface, method in dropin_only:
        print(f"  {iface}::{method}")
    return 0


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__,
        formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--remote", default=os.environ.get(
        "OPENMARE_FRIDA_REMOTE", "cutestation.soy:27042"))
    ap.add_argument("--duration-ms", type=int, default=4000)

    sub = ap.add_mutually_exclusive_group(required=True)
    sub.add_argument("--target", choices=["dropin", "retail"])
    sub.add_argument("--diff", nargs=2, metavar=("RETAIL_JSONL", "DROPIN_JSONL"),
                     help="diff two prior runs' calls.jsonl")
    ap.add_argument("--tag", default=None,
                    help="suffix the run dir for grouping comparisons")
    ap.add_argument("--exe-args", nargs=argparse.REMAINDER, default=[],
                    help="trailing args appended to the spawned EXE's cmdline")

    args = ap.parse_args()

    if args.diff:
        # Resolve globs
        rpaths = sorted(glob.glob(args.diff[0]))
        dpaths = sorted(glob.glob(args.diff[1]))
        if not rpaths or not dpaths:
            print(f"diff: glob produced nothing — {args.diff}", file=sys.stderr)
            return 1
        return cmd_diff(Path(rpaths[-1]), Path(dpaths[-1]))

    collect_run(args.remote, args.target, args.duration_ms,
                args.exe_args, args.tag)
    return 0


if __name__ == "__main__":
    sys.exit(main())
