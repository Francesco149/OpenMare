#!/usr/bin/env python3
"""
cache_key_a_trace.py — hook FUN_004b3dd0 (the generic find_by_key_a → Entry*
cache lookup, 263 callers, 121 of them targeting the singleton at
0x006da820) and log every (this, key_a, return_address) tuple for N frames
of the title screen.

Goal: identify which non-C2DAnimation paths (if any) query cache keys
beyond {15000, 6}.  The cache holds 7 title-related entries (15000,
15001, 6, 7, 12, 14, 15) but C2DAnimation's per-frame loop only asks
for {15000, 6}.  If other paths query the remaining 5 keys, this script
will surface them with the call-site VA.

Usage:
    nix develop --command python3 tools/analyze/cache_key_a_trace.py \\
        --remote cutestation.soy:27042 --out runs/cache_key_a_trace.json \\
        --frames 300
"""
from __future__ import annotations

import argparse
import json
import subprocess
import sys
import threading
from collections import Counter
from pathlib import Path

import frida

ROOT       = Path(__file__).resolve().parent.parent.parent
RETAIL_EXE = ROOT / "vendor" / "original" / "Patrician3.exe"
ASSET_CWD  = ROOT / "vendor" / "original"

AGENT_JS = r"""
const FIND_RVA           = 0x000b3dd0;     // FUN_004b3dd0
const MAIN_LOOP_RVA      = 0x000b8a40;
const CACHE_SINGLETON    = 0x006da820;

let g_mod = null;
let g_frame = 0;
let g_max_frames = 300;
let g_lookups = [];

rpc.exports = {
    init: function (max_frames) {
        g_max_frames = max_frames || 300;
        g_mod = Process.findModuleByName('Patrician3.exe');
        if (!g_mod) { send({kind:'fatal', reason:'no module'}); return; }
        send({kind:'ready', base: g_mod.base.toString()});

        const findFn = g_mod.base.add(FIND_RVA);
        const mainLoop = g_mod.base.add(MAIN_LOOP_RVA);

        Interceptor.attach(findFn, {
            // __thiscall(key_a) — this in ECX, key_a as [esp+4]
            onEnter: function () {
                const thisU = this.context.ecx.toUInt32();
                if (thisU !== CACHE_SINGLETON) return;  // only the texture cache
                const key_a = this.context.esp.add(4).readU32();
                // Return address = caller VA
                const ret = this.context.esp.readU32();
                g_lookups.push({
                    frame: g_frame,
                    key_a: key_a,
                    caller: ret,
                });
            },
        });

        let g_done = false;
        Interceptor.attach(mainLoop, {
            onEnter: function () {
                g_frame++;
                if (!g_done && g_frame >= g_max_frames) {
                    g_done = true;
                    send({kind:'done', frames: g_frame,
                          lookups_total: g_lookups.length});
                }
            },
        });
    },
    drain: function () {
        const out = g_lookups;
        g_lookups = [];
        return out;
    },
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
    ap.add_argument("--timeout-s", type=float, default=45.0)
    ap.add_argument("--frames", type=int, default=300)
    ap.add_argument("--out", type=Path, default=None)
    args = ap.parse_args(argv)

    dm = frida.get_device_manager()
    try:
        device = dm.add_remote_device(args.remote)
    except frida.InvalidArgumentError:
        device = dm.get_device(args.remote)

    win_exe = wslpath_w(RETAIL_EXE)
    win_cwd = wslpath_w(ASSET_CWD)

    done = threading.Event()
    done_payload = {}

    def on_message(message, _data):
        if message.get("type") != "send":
            if message.get("type") == "error":
                print(f"[frida-error] {message}", file=sys.stderr)
            return
        p = message.get("payload") or {}
        if p.get("kind") == "ready":
            print(f"[ready] base={p.get('base')}", file=sys.stderr)
        elif p.get("kind") == "done":
            done_payload.update(p)
            done.set()
        elif p.get("kind") == "fatal":
            print(f"[fatal] {p.get('reason')}", file=sys.stderr)
            done.set()

    pid = device.spawn([win_exe, "/nointro"], cwd=win_cwd)
    session = device.attach(pid)
    script = session.create_script(AGENT_JS)
    script.on("message", on_message)
    script.load()
    script.exports_sync.init(args.frames)
    device.resume(pid)

    done.wait(timeout=args.timeout_s)

    lookups = []
    try:
        lookups = script.exports_sync.drain()
    except Exception as e:
        print(f"[drain-warn] {e}", file=sys.stderr)

    try:
        script.unload()
        session.detach()
        device.kill(pid)
    except Exception as e:
        print(f"[teardown-warn] {e}", file=sys.stderr)

    # Summary
    by_key = Counter(l["key_a"] for l in lookups)
    by_caller = Counter(l["caller"] for l in lookups)
    by_pair = Counter((l["key_a"], l["caller"]) for l in lookups)
    print(f"\n=== {len(lookups)} lookups over {done_payload.get('frames', '?')} frames ===",
          file=sys.stderr)
    print("\nTop keys queried:", file=sys.stderr)
    for k, n in by_key.most_common(20):
        print(f"  key={k:>6}  {n:>5} hits", file=sys.stderr)
    print("\nTop call sites:", file=sys.stderr)
    for c, n in by_caller.most_common(10):
        print(f"  caller={c:#010x}  {n:>5} hits", file=sys.stderr)
    print("\n(key, caller) pairs:", file=sys.stderr)
    for (k, c), n in by_pair.most_common(15):
        print(f"  key={k:>6}  caller={c:#010x}  {n:>5} hits", file=sys.stderr)

    out = {
        "frames": done_payload.get("frames"),
        "lookups": lookups,
        "by_key":  dict(by_key),
        "by_caller_hex": {f"{c:#x}": n for c, n in by_caller.items()},
    }
    if args.out:
        args.out.parent.mkdir(parents=True, exist_ok=True)
        args.out.write_text(json.dumps(out, indent=2))
        print(f"wrote {args.out}", file=sys.stderr)
    return 0 if lookups else 1


if __name__ == "__main__":
    sys.exit(main())
