#!/usr/bin/env python3
"""
cache_vtable_trace.py — hook every vtable slot of the texture-cache class
(vtable @ 0x00670b30) and log every call against the singleton at
0x006da820, recording count before/after.

The fill happens between InitInstance return and main_loop's first frame;
the inserter is a vtable method called during early message-pump dispatch.
This script identifies which slot writes count → non-zero.

Usage:
    nix develop --command python3 tools/analyze/cache_vtable_trace.py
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

# Cache vtable @ 0x00670b30.  Slots extracted from r2 dump.
# Slot 1 = 0x4b000000 looks like data/magic; skip it.
CACHE_VTABLE_SLOTS = [
    (0,  0x004b47d0),
    # slot 1 = 0x4b000000 — not a function pointer, skipping
    (2,  0x004b8640),
    (3,  0x004026f0),
    (4,  0x004b5380),
    (5,  0x004b57a0),
    (6,  0x004b1890),
    (7,  0x004b18b0),
    (8,  0x004b6b70),
    (9,  0x004b6b80),
    (10, 0x004b2280),
    (11, 0x004b22b0),
    (12, 0x004023d0),
    (13, 0x004023e0),
    (14, 0x00402450),
    (15, 0x004b17f0),
    (16, 0x00402460),
    (17, 0x00402490),
    (18, 0x00402470),
    (19, 0x004bdac0),
    (20, 0x004bdae0),
    (21, 0x004024b0),
    (22, 0x0045c9f0),
    (23, 0x0045c9d0),
    (24, 0x004024d0),
    (25, 0x00402500),
    (26, 0x00402530),
    (27, 0x00402550),
    (28, 0x004c9270),
    (29, 0x00402570),
    (30, 0x00402590),
    (31, 0x004025b0),
]

CACHE_SINGLETON_VA = 0x006da820

AGENT_JS = r"""
const CACHE_VA = ptr('0x006da820');
const COUNT_OFF = 0x10;
const SLOTS = SLOTS_JSON;

let g_mod = null;

function readCount() {
    try { return CACHE_VA.add(COUNT_OFF).readU32(); }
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

        for (const [slot, va] of SLOTS) {
            const tgt = ptr('0x' + va.toString(16));
            try {
                Interceptor.attach(tgt, {
                    onEnter: function () {
                        this._slot = slot;
                        this._ecx  = this.context.ecx;
                        this._before = readCount();
                    },
                    onLeave: function () {
                        const after = readCount();
                        if (this._before !== after) {
                            send({
                                kind: 'cache_change',
                                slot: this._slot,
                                fn_va: tgt.toString(),
                                ecx:  this._ecx.toString(),
                                before: this._before,
                                after:  after,
                            });
                        }
                    },
                });
            } catch (e) {
                send({ kind: 'hook_failed', slot: slot, va: tgt.toString(), error: e.message });
            }
        }
        send({ kind: 'hooked', count: SLOTS.length });

        // Gate: main_loop body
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
    fails:  list[dict]  = []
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
            print(f"[hooked] {p.get('count')} vtable slots", file=sys.stderr)
            ready.set()
        elif kind == "hook_failed":
            fails.append(p)
            print(f"[hook-failed] slot {p['slot']} @ {p['va']}: {p['error']}",
                  file=sys.stderr)
        elif kind == "cache_change":
            changes.append(p)
            print(f"[change] slot {p['slot']} @ {p['fn_va']} ecx={p['ecx']}: "
                  f"{p['before']} -> {p['after']}", file=sys.stderr)
        elif kind == "main_loop_first":
            print(f"[main-loop] first call; cache.count={p['count']}",
                  file=sys.stderr)
            done.set()
        elif kind == "fatal":
            print(f"[fatal] {p.get('reason')}", file=sys.stderr)
            done.set()

    js = AGENT_JS.replace("SLOTS_JSON", json.dumps(CACHE_VTABLE_SLOTS))

    pid = device.spawn([win_exe, "/nointro"], cwd=win_cwd)
    session = device.attach(pid)
    script = session.create_script(js)
    script.on("message", on_message)
    script.load()
    script.exports_sync.init()
    device.resume(pid)

    ready.wait(timeout=args.timeout_s)
    done.wait(timeout=args.timeout_s)

    try:
        script.unload()
        session.detach()
        device.kill(pid)
    except Exception as e:
        print(f"[teardown-warn] {e}", file=sys.stderr)

    # Group changes by slot for a quick summary
    from collections import Counter
    by_slot = Counter()
    deltas  = Counter()
    for c in changes:
        by_slot[c['slot']] += 1
        deltas[c['slot']]  += (c['after'] - c['before'])
    print("\n=== summary ===", file=sys.stderr)
    for slot, n in by_slot.most_common():
        print(f"  slot {slot:>3}: {n} calls, total delta {deltas[slot]:+}",
              file=sys.stderr)

    return 0 if changes else 1


if __name__ == "__main__":
    sys.exit(main())
