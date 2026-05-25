#!/usr/bin/env python3
"""
scene0_populate_watch.py — snapshot CMainFrame.scene[0] (= 0x006da610)
every frame until +0x98 transitions from NULL to a heap address.  When
the transition happens, fire a MemoryAccessMonitor / stalker bracket
to capture the writer's PC on the next write to that location.

Two-phase strategy because Frida's MemoryAccessMonitor is one-shot per
page (de-arms after first hit, can miss bursts).  Instead we'll:
  Phase 1: poll the address every frame; once it's populated, stop.
  Phase 2: at that point, hook all common heap allocators in the engine
           (operator new = 0x64f7b9) and capture which call returns the
           pointer that's now stored at scene[0]+0x98.

Actually simpler: enumerate ALL writes to scene[0]+0x98 by hooking the
small set of functions that write to a "this+0x98" offset — and filter
by `this == 0x006da610`.  But finding "all functions that write +0x98"
is the same search as the static byte-search we already tried, which
came up empty.

So fall back to: snapshot at each frame, identify the transition
frame, then run a stalker on that single function call (FUN_004b8a40,
single dispatch) and bracket the writer.

This first cut just does Phase 1 — confirms the transition frame and
captures the pointer.  Phase 2 is a follow-up if we need it.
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
const SCENE0_VA     = ptr('0x006da610');
const MAIN_LOOP_RVA = 0x000b8a40;
const NEW_RVA       = 0x0024f7b9;          // operator new at 0x64f7b9 - 0x400000

let g_mod = null;
let g_t0 = 0;
let g_frame = 0;
let g_max_frames = 50;
let g_populated_frame = null;
let g_recent_new_calls = [];   // bounded ring of recent operator-new returns

function snap() {
    try {
        return {
            frame_count: SCENE0_VA.add(0x94).readU32(),
            ch_key_a:    SCENE0_VA.add(0x98).readU32(),
            ch_key_b:    SCENE0_VA.add(0x9c).readU32(),
            ch_rects:    SCENE0_VA.add(0xa0).readU32(),
            ch_counts:   SCENE0_VA.add(0xa4).readU32(),
        };
    } catch (e) { return null; }
}

rpc.exports = {
    init: function (max_frames) {
        g_max_frames = max_frames || 50;
        g_mod = Process.findModuleByName('Patrician3.exe');
        if (!g_mod) { send({kind:'fatal', reason:'no module'}); return; }
        g_t0 = Date.now();
        send({kind:'ready'});

        // Hook operator new to keep a recent ring of (size, retval, caller).
        const newFn = g_mod.base.add(NEW_RVA);
        Interceptor.attach(newFn, {
            onEnter: function () {
                this._size   = this.context.esp.add(4).readU32();
                this._caller = this.context.esp.readU32();
            },
            onLeave: function (rv) {
                if (g_populated_frame !== null) return;   // stop after capture
                g_recent_new_calls.push({
                    t_ms:    Date.now() - g_t0,
                    frame:   g_frame,
                    size:    this._size,
                    retval:  rv.toUInt32(),
                    caller:  this._caller,
                });
                if (g_recent_new_calls.length > 4000) {
                    g_recent_new_calls.splice(0, g_recent_new_calls.length - 2000);
                }
            },
        });

        const mainLoop = g_mod.base.add(MAIN_LOOP_RVA);
        let g_done = false;
        Interceptor.attach(mainLoop, {
            onEnter: function () {
                g_frame++;
                const s = snap();
                if (s && s.ch_key_a !== 0 && g_populated_frame === null) {
                    g_populated_frame = g_frame;
                    // Find recent operator-new call that returned each of
                    // the 4 channel pointers.
                    const matches = {};
                    for (const off of ['ch_key_a', 'ch_key_b', 'ch_rects', 'ch_counts']) {
                        const target = s[off];
                        const hit = g_recent_new_calls.filter(
                            n => n.retval === target);
                        matches[off] = { target: target, candidates: hit };
                    }
                    send({
                        kind: 'populated',
                        frame: g_frame,
                        t_ms: Date.now() - g_t0,
                        state: s,
                        matches: matches,
                    });
                }
                if (!g_done && g_frame >= g_max_frames) {
                    g_done = true;
                    send({kind:'done'});
                }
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
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--remote", default="cutestation.soy:27042")
    ap.add_argument("--timeout-s", type=float, default=30.0)
    ap.add_argument("--frames", type=int, default=50)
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
    captured = {}

    def on_message(message, _data):
        if message.get("type") != "send":
            if message.get("type") == "error":
                print(f"[frida-error] {message}", file=sys.stderr)
            return
        p = message.get("payload") or {}
        kind = p.get("kind")
        if kind == "ready":
            print("[ready]", file=sys.stderr)
        elif kind == "populated":
            captured.update(p)
            print(f"  +{p['t_ms']:>5}ms  POPULATED at frame {p['frame']}",
                  file=sys.stderr)
            for off, m in p["matches"].items():
                cands = m["candidates"]
                print(f"    {off:<12} = {m['target']:#x}  "
                      f"({len(cands)} alloc candidates)", file=sys.stderr)
                for c in cands[:3]:
                    print(f"      size={c['size']:#x} caller={c['caller']:#x} "
                          f"frame={c['frame']} t={c['t_ms']}ms",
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
    script.exports_sync.init(args.frames)
    device.resume(pid)

    done.wait(timeout=args.timeout_s)

    try:
        script.unload()
        session.detach()
        device.kill(pid)
    except Exception as e:
        print(f"[teardown-warn] {e}", file=sys.stderr)

    if args.out and captured:
        args.out.parent.mkdir(parents=True, exist_ok=True)
        args.out.write_text(json.dumps(captured, indent=2))
        print(f"wrote {args.out}", file=sys.stderr)
    return 0 if captured else 1


if __name__ == "__main__":
    sys.exit(main())
