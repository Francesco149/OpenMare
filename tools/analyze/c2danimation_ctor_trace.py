#!/usr/bin/env python3
"""
c2danimation_ctor_trace.py — log every call to the two C2DAnimation
constructor variants (FUN_004ace40, FUN_004acdd0), capturing `this` (ECX)
and the return address.

Goal: find which caller constructs the CMainFrame embedded scenes at
0x006da610 (scene 0 = CMainFrame+0x20) and 0x006da6e8 (scene 1 = +0xf8).
Static analysis didn't surface a `lea ecx,[reg+0x20]; call <ctor>` site,
so the embedded scenes must be built through some indirect path
(possibly a delayed alloc, an outer ctor that uses `add ecx, imm` after
copying esi, or some other variant we missed).

The trace is short-lived — both scenes are constructed exactly once
during static init, so we shut down after the second observed `this`
in the 0x006da5f0..0x006dab00 range (or 5 s, whichever first).
"""
from __future__ import annotations

import argparse
import json
import subprocess
import sys
import threading
import time
from pathlib import Path

import frida

ROOT       = Path(__file__).resolve().parent.parent.parent
RETAIL_EXE = ROOT / "vendor" / "original" / "Patrician3.exe"
ASSET_CWD  = ROOT / "vendor" / "original"

AGENT_JS = r"""
const CTOR_V2_RVA = 0x000ace40;  // FUN_004ace40
const CTOR_V1_RVA = 0x000acdd0;  // FUN_004acdd0
// MSVC array-ctor dispatcher (__ehvec_ctor-like): (begin, stride, count, ctor)
// pushed via stdcall, returns ret 0x14.  Found via single-step from the
// observed ctor return address 0x00639eda (= dispatcher loop body).
const EHVEC_RVA = 0x00239e9c;       // FUN_00639e9c
const CMF_LO = 0x006da5f0;
const CMF_HI = 0x006dab00;

let g_mod = null;
let g_events = [];
let g_ehvec_calls = [];

function installCtorTrace(name, rva) {
    const fn = g_mod.base.add(rva);
    Interceptor.attach(fn, {
        onEnter: function (args) {
            const thisPtr = this.context.ecx;
            const t = thisPtr.toUInt32();
            const ret = this.returnAddress;
            const r = ret.toUInt32();
            g_events.push({
                ctor: name,
                this_va: t,
                ret_va: r,
            });
        },
    });
}

function installEhvecTrace() {
    const fn = g_mod.base.add(EHVEC_RVA);
    Interceptor.attach(fn, {
        onEnter: function (args) {
            // Args pushed via __stdcall, accessed via [esp+4..+18]
            const esp = this.context.esp;
            const begin  = esp.add(0x04).readU32();
            const stride = esp.add(0x08).readU32();
            const count  = esp.add(0x0c).readU32();
            const ctor   = esp.add(0x10).readU32();
            const arg5   = esp.add(0x14).readU32();
            const ret    = this.returnAddress.toUInt32();
            g_ehvec_calls.push({
                begin: begin, stride: stride, count: count,
                ctor: ctor, arg5: arg5, ret_va: ret,
            });
        },
    });
}

rpc.exports = {
    init: function () {
        g_mod = Process.findModuleByName("Patrician3.exe");
        if (!g_mod) { send({ kind: "fatal", reason: "no module" }); return; }
        installCtorTrace("v2", CTOR_V2_RVA);
        installCtorTrace("v1", CTOR_V1_RVA);
        installEhvecTrace();
        send({ kind: "ready", base: g_mod.base.toString() });
    },
    fetch: function () {
        const cmf_hits = g_events.filter(e =>
            e.this_va >= CMF_LO && e.this_va < CMF_HI);
        // Match each ehvec_call: did it construct CMainFrame scenes?
        const ehvec_cmf = g_ehvec_calls.filter(e =>
            e.begin >= CMF_LO && e.begin < CMF_HI);
        return {
            events: g_events,
            cmf_hits: cmf_hits,
            ehvec_calls: g_ehvec_calls,
            ehvec_cmf: ehvec_cmf,
        };
    },
};
"""


def wslpath_w(p: Path) -> str:
    return subprocess.run(
        ["wslpath", "-w", str(p)],
        capture_output=True, text=True, check=True,
    ).stdout.strip()


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__,
        formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--remote", default="cutestation.soy:27042")
    ap.add_argument("--wait-s", type=float, default=5.0,
                    help="how long to let static init run before fetching")
    args = ap.parse_args(argv)

    dm = frida.get_device_manager()
    try:
        device = dm.add_remote_device(args.remote)
    except frida.InvalidArgumentError:
        device = dm.get_device(args.remote)

    win_exe = wslpath_w(RETAIL_EXE)
    win_cwd = wslpath_w(ASSET_CWD)

    ready = threading.Event()

    def on_message(message, _data):
        if message.get("type") != "send":
            if message.get("type") == "error":
                print(f"[frida-error] {message}", file=sys.stderr)
            return
        p = message.get("payload") or {}
        if p.get("kind") == "ready":
            ready.set()
            print(f"[ready] base={p.get('base')}", file=sys.stderr)
        elif p.get("kind") == "fatal":
            print(f"[fatal] {p.get('reason')}", file=sys.stderr)

    pid = device.spawn([win_exe, "/nointro"], cwd=win_cwd)
    session = device.attach(pid)
    script = session.create_script(AGENT_JS)
    script.on("message", on_message)
    script.load()
    script.exports_sync.init()
    device.resume(pid)
    ready.wait(timeout=10)

    time.sleep(args.wait_s)
    result = script.exports_sync.fetch()

    print(f"\ntotal ctor calls observed: {len(result['events'])}")
    print(f"CMainFrame-range ctor calls: {len(result['cmf_hits'])}\n")
    for e in result["cmf_hits"]:
        print(f"  ctor={e['ctor']} this=0x{e['this_va']:08x} "
              f"ret=0x{e['ret_va']:08x}")
    print(f"\ntotal ehvec_ctor calls   : {len(result['ehvec_calls'])}")
    print(f"CMainFrame-range ehvec   : {len(result['ehvec_cmf'])}")
    for e in result["ehvec_cmf"]:
        print(f"  ehvec: begin=0x{e['begin']:08x} stride=0x{e['stride']:x} "
              f"count={e['count']} ctor=0x{e['ctor']:08x} "
              f"ret=0x{e['ret_va']:08x}")
    print("\nfirst 10 ehvec calls (with non-CMainFrame target):")
    other = [e for e in result['ehvec_calls']
             if not (CMF_LO_PY := 0x6da5f0) <= e['begin'] < 0x6dab00]
    for e in other[:10]:
        print(f"  ehvec: begin=0x{e['begin']:08x} stride=0x{e['stride']:x} "
              f"count={e['count']} ctor=0x{e['ctor']:08x} "
              f"ret=0x{e['ret_va']:08x}")

    try:
        script.unload()
        session.detach()
        device.kill(pid)
    except Exception as e:
        print(f"[teardown-warn] {e}", file=sys.stderr)

    return 0


if __name__ == "__main__":
    sys.exit(main())
