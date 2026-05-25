#!/usr/bin/env python3
"""
cache_count_poll.py — poll cache.count every few ms during startup and
log every transition.  Also hooks the documented init boundaries so the
transitions can be tied to known engine events.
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
const CACHE_VA   = ptr('0x006da820');
const COUNT_OFF  = 0x10;

function readCount() {
    try { return CACHE_VA.add(COUNT_OFF).readU32(); }
    catch (e) { return -1; }
}

const BOUNDARIES = [
    ['InitInstance.enter',  0x00063240, 'enter'],
    ['InitInstance.leave',  0x00063240, 'leave'],
    ['FUN_004b8940.enter',  0x000b8940, 'enter'],
    ['FUN_004b8940.leave',  0x000b8940, 'leave'],
    ['FUN_004bf110.enter',  0x000bf110, 'enter'],
    ['FUN_004bf110.leave',  0x000bf110, 'leave'],
    ['main_loop.first',     0x000b8a40, 'enter_once'],
];

let g_mod  = null;
let g_last = 0;
let g_t0   = 0;

function bump(label) {
    const c = readCount();
    const dt = Date.now() - g_t0;
    send({ kind: 'event', dt_ms: dt, label: label, count: c });
    g_last = c;
}

function startPoller() {
    setInterval(function () {
        const c = readCount();
        if (c !== g_last) {
            const dt = Date.now() - g_t0;
            send({ kind: 'count_change', dt_ms: dt, from: g_last, to: c });
            g_last = c;
        }
    }, 5);
}

rpc.exports = {
    init: function () {
        g_mod = Process.findModuleByName("Patrician3.exe");
        if (!g_mod) {
            send({ kind: "fatal", reason: "no module" });
            return;
        }
        g_t0 = Date.now();
        send({ kind: "ready" });

        const onceFlags = {};
        for (const [label, rva, mode] of BOUNDARIES) {
            const va = g_mod.base.add(rva);
            const enterFlag = '_e_' + label;
            Interceptor.attach(va, {
                onEnter: function () {
                    if (mode === 'enter')      bump(label);
                    if (mode === 'enter_once' && !onceFlags[label]) {
                        onceFlags[label] = true;
                        bump(label);
                        send({ kind: 'done' });
                    }
                    this[enterFlag] = true;
                },
                onLeave: function () {
                    if (mode === 'leave') bump(label);
                },
            });
        }

        startPoller();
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
    ap.add_argument("--timeout-s", type=float, default=45.0)
    args = ap.parse_args(argv)

    dm = frida.get_device_manager()
    try:
        device = dm.add_remote_device(args.remote)
    except frida.InvalidArgumentError:
        device = dm.get_device(args.remote)

    win_exe = wslpath_w(RETAIL_EXE)
    win_cwd = wslpath_w(ASSET_CWD)

    events: list[dict] = []
    done = threading.Event()

    def on_message(message, _data):
        if message.get("type") != "send":
            if message.get("type") == "error":
                print(f"[frida-error] {message}", file=sys.stderr)
            return
        p = message.get("payload") or {}
        kind = p.get("kind")
        if kind == "ready":
            print("[ready]", file=sys.stderr)
        elif kind == "event":
            events.append(p)
            print(f"  +{p['dt_ms']:>5}ms  {p['label']:<22} count={p['count']}",
                  file=sys.stderr)
        elif kind == "count_change":
            events.append(p)
            print(f"  +{p['dt_ms']:>5}ms  COUNT_CHANGE         {p['from']} -> {p['to']}",
                  file=sys.stderr)
        elif kind == "done":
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

    return 0


if __name__ == "__main__":
    sys.exit(main())
