#!/usr/bin/env python3
"""
cache_memwatch.py — guard-page watch on the cache singleton at
0x006da820 to catch every read/write regardless of dispatch path.
Logs the first ~50 accesses with operation, offset, instruction address.

Why: static analysis says no method on the cache class inserts into
the primary buffer (+0x04/+0x08/+0x0c/+0x10), but cache.count clearly
fills from 2 to 162 during early message-pump dispatch.  This catches
the write site directly.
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

AGENT_JS = r"""
const CACHE_VA = ptr('0x006da820');
const PAGE_BASE = ptr('0x006da000');  // page-align (4KB pages)
const PAGE_SIZE = 0x1000;
const MAX_LOG = 200;

let g_mod = null;
let g_count = 0;
let g_t0 = 0;

rpc.exports = {
    init: function () {
        g_mod = Process.findModuleByName("Patrician3.exe");
        if (!g_mod) {
            send({ kind: "fatal", reason: "no module" });
            return;
        }
        g_t0 = Date.now();

        // Watch the whole 4KB page containing the cache.
        // Use Frida's MemoryAccessMonitor.
        MemoryAccessMonitor.enable(
            { base: PAGE_BASE, size: PAGE_SIZE },
            {
                onAccess: function (details) {
                    if (g_count >= MAX_LOG) return;
                    g_count++;
                    const off = details.address.sub(CACHE_VA).toInt32();
                    send({
                        kind: 'access',
                        seq: g_count,
                        dt_ms: Date.now() - g_t0,
                        op: details.operation,
                        addr: details.address.toString(),
                        offset_from_cache: off,
                        from: details.from ? details.from.toString() : null,
                    });
                    if (g_count === MAX_LOG) {
                        send({ kind: 'done' });
                    }
                },
            }
        );

        send({ kind: "ready" });

        // Gate so we shut down after first frame
        const mainLoop = g_mod.base.add(0x000b8a40);
        let fired = false;
        Interceptor.attach(mainLoop, {
            onEnter: function () {
                if (fired) return;
                fired = true;
                send({ kind: 'main_loop_first', dt_ms: Date.now() - g_t0 });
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

    accesses: list[dict] = []
    done = threading.Event()

    def on_message(message, _data):
        if message.get("type") != "send":
            if message.get("type") == "error":
                print(f"[frida-error] {message}", file=sys.stderr)
            return
        p = message.get("payload") or {}
        kind = p.get("kind")
        if kind == "ready":
            print("[ready] watching 0x006da000+0x1000", file=sys.stderr)
        elif kind == "access":
            accesses.append(p)
        elif kind == "main_loop_first":
            print(f"[main-loop] first call @ +{p['dt_ms']}ms (after {len(accesses)} accesses logged)",
                  file=sys.stderr)
            done.set()
        elif kind == "done":
            print(f"[done] hit MAX_LOG cap", file=sys.stderr)
            done.set()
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

    done.wait(timeout=args.timeout_s)

    try:
        script.unload()
        session.detach()
        device.kill(pid)
    except Exception as e:
        print(f"[teardown-warn] {e}", file=sys.stderr)

    # Group writes by source instruction address
    from collections import Counter
    writes_by_from = Counter()
    for a in accesses:
        if a['op'] == 'write':
            writes_by_from[a.get('from')] += 1

    print(f"\n=== {len(accesses)} accesses logged "
          f"({sum(1 for a in accesses if a['op']=='write')} writes) ===",
          file=sys.stderr)
    print("top 10 write sources:", file=sys.stderr)
    for src, n in writes_by_from.most_common(10):
        print(f"  {n:4d}× {src}", file=sys.stderr)

    print(json.dumps(accesses, indent=2))
    return 0


if __name__ == "__main__":
    sys.exit(main())
