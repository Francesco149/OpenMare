#!/usr/bin/env python3
"""
cache_fill_trace.py — narrow down which InitInstance call populates the
texture cache at 0x006da820.

Hooks several candidate functions from the documented InitInstance call
chain (`docs/findings/winmain-and-bootstrap.md` §"InitInstance call chain").
For each, reads cache.count on enter and on leave.  The one whose return
transitions count from 0 to non-zero is the loader.

Usage:
    nix develop --command python3 tools/analyze/cache_fill_trace.py \\
        --remote cutestation.soy:27042
"""
from __future__ import annotations

import argparse
import json
import subprocess
import sys
import threading
from pathlib import Path

import frida

ROOT       = Path(__file__).resolve().parent.parent.parent
RETAIL_EXE = ROOT / "vendor" / "original" / "Patrician3.exe"
ASSET_CWD  = ROOT / "vendor" / "original"

# Cache singleton at 0x006da820; count at +0x10.
# Hook every plausible InitInstance call.  RVA = VA - 0x400000.
AGENT_JS = r"""
const CACHE_RVA = 0x002da820;

// (name, RVA, role from docs)
const TARGETS = [
    // InitInstance call chain (already-known)
    ['FUN_00463240', 0x00063240, 'InitInstance entry'],
    ['FUN_004bc880', 0x000bc880, 'BUILD sgl2d archive'],
    ['FUN_004b8940', 0x000b8940, 'load standard settings'],
    ['FUN_004bf110', 0x000bf110, 'final init'],

    // Scene-graph init (post-InitInstance, before first frame)
    ['FUN_004b8740', 0x000b8740, 'CScreenList::ctor'],
    ['FUN_004acdd0', 0x000acdd0, 'C2DAnimation::ctor (variant A)'],
    ['FUN_004ace40', 0x000ace40, 'C2DAnimation::ctor (variant B)'],
    ['FUN_004acf90', 0x000acf90, 'C2DAnimation::init (INI parser)'],

    // Main loop entry — should fire AFTER all inserts are done
    ['FUN_004b8a40', 0x000b8a40, 'main_loop_body (gate)'],
];

let g_mod = null;

function readCount() {
    try { return g_mod.base.add(CACHE_RVA + 0x10).readU32(); }
    catch (e) { return -1; }
}

rpc.exports = {
    init: function () {
        g_mod = Process.findModuleByName("Patrician3.exe");
        if (!g_mod) {
            send({ kind: "fatal", reason: "Patrician3.exe module not found" });
            return;
        }
        send({ kind: "ready", base: g_mod.base.toString() });

        for (const [name, rva, role] of TARGETS) {
            const va = g_mod.base.add(rva);
            try {
                Interceptor.attach(va, {
                    onEnter: function () {
                        this._before = readCount();
                        this._name = name;
                        this._role = role;
                        this._va = va;
                    },
                    onLeave: function () {
                        const after = readCount();
                        if (this._before !== after) {
                            send({
                                kind: 'count_change',
                                name: this._name,
                                va:   this._va.toString(),
                                role: this._role,
                                before: this._before,
                                after:  after,
                            });
                        }
                    },
                });
            } catch (e) {
                send({ kind: 'hook_failed', name: name, error: e.message });
            }
        }
        send({ kind: 'hooked', count: TARGETS.length });

        // After main_loop_body fires once, dump the count.
        const mainLoop = g_mod.base.add(0x000b8a40);
        let fired = false;
        Interceptor.attach(mainLoop, {
            onEnter: function () {
                if (fired) return;
                fired = true;
                send({ kind: 'main_loop_first', count: readCount() });
            },
        });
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
    ap.add_argument("--timeout-s", type=float, default=30.0)
    args = ap.parse_args(argv)

    dm = frida.get_device_manager()
    try:
        device = dm.add_remote_device(args.remote)
    except frida.InvalidArgumentError:
        device = dm.get_device(args.remote)

    win_exe = wslpath_w(RETAIL_EXE)
    win_cwd = wslpath_w(ASSET_CWD)

    changes: list[dict] = []
    ready = threading.Event()
    done  = threading.Event()

    def on_message(message, _data):
        if message.get("type") != "send":
            if message.get("type") == "error":
                print(f"[frida-error] {message}", file=sys.stderr)
            return
        p = message.get("payload") or {}
        kind = p.get("kind")
        if kind == "ready":
            print(f"[ready] base={p.get('base')}", file=sys.stderr)
        elif kind == "hooked":
            print(f"[hooked] {p.get('count')} candidates", file=sys.stderr)
            ready.set()
        elif kind == "count_change":
            changes.append(p)
            print(f"[change] {p['name']} ({p['role']}): {p['before']} -> {p['after']}",
                  file=sys.stderr)
        elif kind == "main_loop_first":
            print(f"[main-loop] first call; cache.count={p['count']}",
                  file=sys.stderr)
            done.set()
        elif kind == "hook_failed":
            print(f"[hook-failed] {p['name']}: {p['error']}", file=sys.stderr)
        elif kind == "fatal":
            print(f"[fatal] {p.get('reason')}", file=sys.stderr)
            done.set()

    pid = device.spawn([win_exe, "/nointro"], cwd=win_cwd)
    session = device.attach(pid)
    script = session.create_script(AGENT_JS)
    script.on("message", on_message)
    script.load()
    script.exports_sync.init()
    device.resume(pid)

    ready.wait(timeout=args.timeout_s)
    # Stay open long enough for InitInstance to fire and at least one frame
    done.wait(timeout=args.timeout_s)

    try:
        script.unload()
        session.detach()
        device.kill(pid)
    except Exception as e:
        print(f"[teardown-warn] {e}", file=sys.stderr)

    print(json.dumps(changes, indent=2))
    return 0 if changes else 1


if __name__ == "__main__":
    sys.exit(main())
