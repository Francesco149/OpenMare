#!/usr/bin/env python3
"""
c2danim_init_trace.py — hook C2DAnimation::vtable[0x08] (= FUN_004acf90,
the INI loader) and the reset helper FUN_004acea0; capture args + the
resulting channel-array state at `this+0x94..+0xa8`.

Hypothesis: a C2DAnimation scene's per-frame channels (key_a/key_b/rect/
channel_count at `+0x98..+0xa4`) get populated by FUN_004acf90 from an
INI file.  But at title-screen frame 1 the title scene's channels are
all NULL — implying either FUN_004acf90 was never called, was called
with a "skip" arg, or operates on a different scene.

This script answers: when does FUN_004acf90 fire, on what `this`, with
what args (arg_4ch, arg_50h), and what does the scene look like after?

Also hooks FUN_004acea0 (reset) to detect zeroing transitions — if a
scene's channels go from populated to NULL mid-run, that's the engine
prepping for a transition.

Usage:
    nix develop --command python3 tools/analyze/c2danim_init_trace.py \\
        --remote cutestation.soy:27042 --out runs/c2danim_init_trace.json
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
const INIT_RVA     = 0x000acf90;       // C2DAnimation::vtable[0x08]
const RESET_RVA    = 0x000acea0;       // shared reset (zeros channels)
const MAIN_LOOP_RVA = 0x000b8a40;

// CMainFrame scene-table window — only scenes inside CMainFrame
// (theApp @ 0x006da5f0) matter for the title screen.
const CMAINFRAME_LO = 0x006da5f0;
const CMAINFRAME_HI = 0x006dab00;

let g_mod = null;
let g_t0 = 0;
let g_frame = 0;
let g_max_frames = 200;

function nowMs() { return Date.now() - g_t0; }

function safeReadU32(p) {
    try { return p.readU32(); } catch (e) { return null; }
}

function snapScene(thisPtr) {
    if (!thisPtr || thisPtr.isNull()) return null;
    return {
        this_va:     thisPtr.toString(),
        frame_count: safeReadU32(thisPtr.add(0x94)),
        ch_key_a:    safeReadU32(thisPtr.add(0x98)),
        ch_key_b:    safeReadU32(thisPtr.add(0x9c)),
        ch_rects:    safeReadU32(thisPtr.add(0xa0)),
        ch_counts:   safeReadU32(thisPtr.add(0xa4)),
    };
}

function classifyThis(thisU) {
    if (thisU >= CMAINFRAME_LO && thisU < CMAINFRAME_HI) {
        const off = thisU - CMAINFRAME_LO;
        if (off === 0x20)  return 'CMainFrame.scene[0]';
        if (off === 0xf8)  return 'CMainFrame.scene[1]';
        if (off === 0x18 + 0x08)  return 'CScreenList.array[0] (=scene[0])';
        if (off === 0x18 + 0xe0)  return 'CScreenList.array[1] (=scene[1])';
        return 'CMainFrame+' + ptr(off).toString();
    }
    return 'external';
}

rpc.exports = {
    init: function (max_frames) {
        g_max_frames = max_frames || 200;
        g_mod = Process.findModuleByName('Patrician3.exe');
        if (!g_mod) { send({kind:'fatal', reason:'no module'}); return; }
        g_t0 = Date.now();
        send({kind:'ready', base: g_mod.base.toString()});

        const initFn  = g_mod.base.add(INIT_RVA);
        const resetFn = g_mod.base.add(RESET_RVA);
        const mainLoop = g_mod.base.add(MAIN_LOOP_RVA);

        Interceptor.attach(initFn, {
            onEnter: function () {
                // __thiscall: this in ECX, (arg_4ch, arg_50h) on stack
                // Actually the disasm shows the function reads [esp+0x4c]
                // and [esp+0x50] AFTER pushing locals — so the on-call
                // args sit at [esp+4] and [esp+8].
                this._this = this.context.ecx;
                this._arg1 = this.context.esp.add(4).readU32();
                this._arg2 = this.context.esp.add(8).readU32();
                this._ret  = this.context.esp.readU32();
                this._before = snapScene(this._this);
            },
            onLeave: function (rv) {
                const after = snapScene(this._this);
                send({
                    kind: 'init',
                    t_ms: nowMs(),
                    frame: g_frame,
                    this_va: this._this.toString(),
                    this_class: classifyThis(this._this.toUInt32()),
                    arg1: this._arg1,
                    arg2: this._arg2,
                    caller: this._ret,
                    before: this._before,
                    after: after,
                    retval: rv.toInt32(),
                });
            },
        });

        Interceptor.attach(resetFn, {
            onEnter: function () {
                this._this = this.context.ecx;
                this._before = snapScene(this._this);
            },
            onLeave: function () {
                const after = snapScene(this._this);
                // Only emit if there was a meaningful transition.
                if (!this._before) return;
                if (this._before.ch_key_a === 0 &&
                    this._before.ch_key_b === 0 &&
                    this._before.frame_count === 0) return;
                send({
                    kind: 'reset',
                    t_ms: nowMs(),
                    frame: g_frame,
                    this_va: this._this.toString(),
                    this_class: classifyThis(this._this.toUInt32()),
                    before: this._before,
                    after: after,
                });
            },
        });

        let g_done = false;
        Interceptor.attach(mainLoop, {
            onEnter: function () {
                g_frame++;
                if (!g_done && g_frame >= g_max_frames) {
                    g_done = true;
                    send({kind:'done', frames: g_frame});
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
    ap = argparse.ArgumentParser(
        description=__doc__,
        formatter_class=argparse.RawDescriptionHelpFormatter,
    )
    ap.add_argument("--remote", default="cutestation.soy:27042")
    ap.add_argument("--timeout-s", type=float, default=45.0)
    ap.add_argument("--frames", type=int, default=200)
    ap.add_argument("--out", type=Path, default=None)
    args = ap.parse_args(argv)

    dm = frida.get_device_manager()
    try:
        device = dm.add_remote_device(args.remote)
    except frida.InvalidArgumentError:
        device = dm.get_device(args.remote)

    win_exe = wslpath_w(RETAIL_EXE)
    win_cwd = wslpath_w(ASSET_CWD)

    inits: list[dict]  = []
    resets: list[dict] = []
    done = threading.Event()

    def on_message(message, _data):
        if message.get("type") != "send":
            if message.get("type") == "error":
                print(f"[frida-error] {message}", file=sys.stderr)
            return
        p = message.get("payload") or {}
        kind = p.get("kind")
        if kind == "ready":
            print(f"[ready] base={p.get('base')}", file=sys.stderr)
        elif kind == "init":
            inits.append(p)
            b = p['before']; a = p['after']
            print(f"  +{p['t_ms']:>5}ms  init  {p['this_class']:<32} "
                  f"arg1={p['arg1']:#x} arg2={p['arg2']:#x} "
                  f"caller={p['caller']:#x}  "
                  f"frame_count {b['frame_count']}→{a['frame_count']} "
                  f"ch_key_a {b['ch_key_a']:#x}→{a['ch_key_a']:#x}",
                  file=sys.stderr)
        elif kind == "reset":
            resets.append(p)
            b = p['before']
            print(f"  +{p['t_ms']:>5}ms  RESET {p['this_class']:<32} "
                  f"was frame_count={b['frame_count']} "
                  f"ch_key_a={b['ch_key_a']:#x}", file=sys.stderr)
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

    print(f"\n=== {len(inits)} inits, {len(resets)} non-trivial resets ===",
          file=sys.stderr)

    out = {"inits": inits, "resets": resets}
    if args.out:
        args.out.parent.mkdir(parents=True, exist_ok=True)
        args.out.write_text(json.dumps(out, indent=2))
        print(f"wrote {args.out}", file=sys.stderr)
    return 0 if inits or resets else 1


if __name__ == "__main__":
    sys.exit(main())
