#!/usr/bin/env python3
"""
c2danim_draw_trace.py — hook FUN_004ad540 (C2DAnimation::vtable[0x27],
the per-frame draw method) broadly and count which `this` instances fire
per frame, plus their channel state.

Previous probe (c2danim_init_trace.py) showed 396 external C2DAnimation
instances created at startup but NONE on CMainFrame.scene[0] / scene[1].
Yet the title screen visibly renders BG (key=6) + cursor (key=15000)
via FUN_004ad680 → FUN_004b3d50 lookups.  This script answers: which
specific C2DAnimation instances drive those draws?

Output:
  - Per draw: { t_ms, frame, this, frame_count, channels, caller }
  - Summary: instances ranked by draw count over the captured window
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
const DRAW_RVA      = 0x000ad540;       // vtable[0x27]
const MAIN_LOOP_RVA = 0x000b8a40;

const CMAINFRAME_LO = 0x006da5f0;
const CMAINFRAME_HI = 0x006dab00;

let g_mod = null;
let g_t0 = 0;
let g_frame = 0;
let g_max_frames = 50;
let g_draws = [];

function classifyThis(thisU) {
    if (thisU >= CMAINFRAME_LO && thisU < CMAINFRAME_HI) {
        const off = thisU - CMAINFRAME_LO;
        if (off === 0x20)  return 'CMainFrame.scene[0]';
        if (off === 0xf8)  return 'CMainFrame.scene[1]';
        if (off === 0x18 + 0x08)  return 'CScreenList.array[0]';
        if (off === 0x18 + 0xe0)  return 'CScreenList.array[1]';
        return 'CMainFrame+0x' + off.toString(16);
    }
    return 'external';
}

function safeReadU32(p) {
    try { return p.readU32(); } catch (e) { return null; }
}

rpc.exports = {
    init: function (max_frames) {
        g_max_frames = max_frames || 50;
        g_mod = Process.findModuleByName('Patrician3.exe');
        if (!g_mod) { send({kind:'fatal', reason:'no module'}); return; }
        g_t0 = Date.now();
        send({kind:'ready', base: g_mod.base.toString()});

        const drawFn = g_mod.base.add(DRAW_RVA);
        const mainLoop = g_mod.base.add(MAIN_LOOP_RVA);

        Interceptor.attach(drawFn, {
            onEnter: function () {
                const t = this.context.ecx;
                const tU = t.toUInt32();
                const fc = safeReadU32(t.add(0x94));
                // Filter: skip the early-exit cases (no frames, no channels)
                if (!fc) return;
                const ka = safeReadU32(t.add(0x98));
                if (!ka) return;
                g_draws.push({
                    frame: g_frame,
                    this_va: tU,
                    cls: classifyThis(tU),
                    frame_count: fc,
                    ch_key_a: ka,
                    caller: this.context.esp.readU32(),
                });
            },
        });

        let g_done = false;
        Interceptor.attach(mainLoop, {
            onEnter: function () {
                g_frame++;
                if (!g_done && g_frame >= g_max_frames) {
                    g_done = true;
                    send({kind:'done', frames: g_frame, draws: g_draws.length});
                }
            },
        });
    },
    drain: function () {
        const out = g_draws; g_draws = [];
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

    def on_message(message, _data):
        if message.get("type") != "send":
            if message.get("type") == "error":
                print(f"[frida-error] {message}", file=sys.stderr)
            return
        p = message.get("payload") or {}
        if p.get("kind") == "ready":
            print(f"[ready] base={p.get('base')}", file=sys.stderr)
        elif p.get("kind") == "done":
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

    draws = []
    try:
        draws = script.exports_sync.drain()
    except Exception as e:
        print(f"[drain-warn] {e}", file=sys.stderr)

    try:
        script.unload()
        session.detach()
        device.kill(pid)
    except Exception as e:
        print(f"[teardown-warn] {e}", file=sys.stderr)

    by_this = Counter(d["this_va"] for d in draws)
    by_caller = Counter(d["caller"] for d in draws)
    print(f"\n=== {len(draws)} non-empty draws ===", file=sys.stderr)
    print("\nTop drawing instances:", file=sys.stderr)
    for tva, n in by_this.most_common(15):
        sample = next((d for d in draws if d["this_va"] == tva), {})
        print(f"  this={tva:#010x}  {n:>4} draws  "
              f"frame_count={sample.get('frame_count')} "
              f"ch_key_a={sample.get('ch_key_a'):#x}  "
              f"cls={sample.get('cls')}", file=sys.stderr)
    print("\nTop callers (= dispatchers):", file=sys.stderr)
    for c, n in by_caller.most_common(10):
        print(f"  caller={c:#010x}  {n:>4} hits", file=sys.stderr)

    if args.out:
        args.out.parent.mkdir(parents=True, exist_ok=True)
        args.out.write_text(json.dumps({"draws": draws}, indent=2))
        print(f"wrote {args.out}", file=sys.stderr)
    return 0 if draws else 1


if __name__ == "__main__":
    sys.exit(main())
