#!/usr/bin/env python3
"""
bg_caller_trace.py — capture the caller VA + Thread.backtrace for every
FUN_004ad540 (C2DAnimation vtable[0x27]) call where `this == 0x006cc5d0`
(the external BG C2DAnimation at the title screen).

Open carry-forward from 2026-05-25 — scene[0] (cursor) and scene[1] (text
cursor) drive their vtable[0x27] fires from the engine's main render
loop, but the external BG instance @ 0x006cc5d0 fires once every ~60
sampled frames.  That dispatch path tells us which subsystem ticks the
title-screen background invalidation — a 60-frame cadence suggests a
1-second timer or an OS WM_PAINT, not the main loop.

Strategy:
1. Spawn retail with /nointro.
2. Hook FUN_004ad540 broadly, filter to `this == BG_VA`.
3. For each hit, capture:
   - immediate caller (return address at [esp])
   - Thread.backtrace(this.context, Backtracer.ACCURATE) limited to 12
     frames — the upstream tick source is whatever's at the bottom of
     this stack
   - the current main_loop frame number (so we can confirm cadence)
4. Stop after collecting N hits or M frames.

Usage:
    nix develop --command python3 tools/analyze/bg_caller_trace.py \\
        --remote cutestation.soy:27042 --out runs/bg_caller_trace.json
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
const DRAW_RVA      = 0x000ad540;        // FUN_004ad540 = vtable[0x27]
const MAIN_LOOP_RVA = 0x000b8a40;
const BG_VA         = 0x006cc5d0;        // external BG C2DAnimation
const F280_RVA      = 0x0002f280;        // fcn.0042f280 = direct caller of FUN_004ad540 (BG path)

let g_mod = null;
let g_t0 = 0;
let g_frame = 0;
let g_hits = [];
let g_max_hits = 30;
let g_done = false;

function nowMs() { return Date.now() - g_t0; }

function symbolize(addr) {
    try {
        const s = DebugSymbol.fromAddress(ptr(addr));
        if (!s) return null;
        return {
            name: s.name || null,
            module: s.moduleName || null,
            offset: s.address ? s.address.toString() : null,
            file: s.fileName || null,
        };
    } catch (e) {
        return null;
    }
}

function classifyAddr(addr) {
    if (!g_mod) return 'unknown';
    const baseU = g_mod.base.toUInt32();
    const sizeU = g_mod.size || 0x2f9000;  // image size from PLAN
    if (addr >= baseU && addr < baseU + sizeU) {
        return 'Patrician3.exe+0x' + (addr - baseU).toString(16);
    }
    return 'extern@' + addr.toString(16);
}

rpc.exports = {
    init: function (max_hits) {
        g_max_hits = max_hits || 30;
        g_mod = Process.findModuleByName('Patrician3.exe');
        if (!g_mod) { send({kind:'fatal', reason:'no module'}); return; }
        g_t0 = Date.now();
        send({kind:'ready', base: g_mod.base.toString()});

        const drawFn = g_mod.base.add(DRAW_RVA);
        const mainLoop = g_mod.base.add(MAIN_LOOP_RVA);

        function snapshotCaller(label, ctx, ctxThis) {
            const caller = ctx.esp.readU32();
            let bt = [];
            try {
                bt = Thread.backtrace(ctx, Backtracer.ACCURATE)
                            .slice(0, 16)
                            .map(p => {
                                const u = p.toUInt32();
                                return {
                                    addr: u,
                                    cls: classifyAddr(u),
                                    sym: symbolize(u),
                                };
                            });
            } catch (e) {
                bt = [{ error: String(e) }];
            }
            // Also dump first 16 dwords of raw stack — Backtracer often
            // skips frames in code that doesn't preserve EBP, but the
            // raw stack values reveal everything that's there.
            const raw_stack = [];
            try {
                for (let i = 0; i < 16; i++) {
                    const v = ctx.esp.add(i * 4).readU32();
                    raw_stack.push({
                        off: i * 4,
                        addr: v,
                        cls: classifyAddr(v),
                    });
                }
            } catch (e) {}
            g_hits.push({
                label: label,
                frame: g_frame,
                t_ms: nowMs(),
                this_va: ctxThis | 0,
                caller: caller,
                caller_cls: classifyAddr(caller),
                caller_sym: symbolize(caller),
                backtrace: bt,
                raw_stack: raw_stack,
            });
            send({ kind: 'hit', label: label, frame: g_frame, n: g_hits.length });
            if (!g_done && g_hits.length >= g_max_hits) {
                g_done = true;
                send({kind:'done', frames: g_frame, hits: g_hits.length});
            }
        }

        Interceptor.attach(drawFn, {
            onEnter: function () {
                const t = this.context.ecx;
                const tU = t.toUInt32();
                if (tU !== BG_VA) return;
                snapshotCaller('vtable27_BG', this.context, tU);
            },
        });

        // Also hook fcn.0042f280 itself.  Whatever calls IT is the
        // upstream subsystem tick we're after.  Filter to calls that
        // ultimately fire the BG draw via examining `edi[+0x19c]` (the
        // C2DAnimation pointer accessed at 0x42f2df).  But simpler — hook
        // it unconditionally and look at hits; the title-screen frequency
        // already tells us this is rare so noise is bounded.
        Interceptor.attach(g_mod.base.add(F280_RVA), {
            onEnter: function () {
                snapshotCaller('fcn.0042f280', this.context,
                               this.context.ecx.toUInt32());
            },
        });

        Interceptor.attach(mainLoop, {
            onEnter: function () { g_frame++; },
        });
    },
    drain: function () { return g_hits; },
    frame: function () { return g_frame; },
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
    ap.add_argument("--timeout-s", type=float, default=60.0)
    ap.add_argument("--max-hits", type=int, default=20)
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
    n_hits = 0

    def on_message(message, _data):
        nonlocal n_hits
        if message.get("type") != "send":
            if message.get("type") == "error":
                print(f"[frida-error] {message}", file=sys.stderr)
            return
        p = message.get("payload") or {}
        kind = p.get("kind")
        if kind == "ready":
            print(f"[ready] base={p.get('base')}", file=sys.stderr)
        elif kind == "hit":
            n_hits = p.get("n", n_hits)
            print(f"  +frame={p.get('frame')} [{p.get('label')}] hit #{n_hits}",
                  file=sys.stderr)
        elif kind == "done":
            print(f"[done] frames={p.get('frames')} hits={p.get('hits')}",
                  file=sys.stderr)
            done.set()
        elif kind == "fatal":
            print(f"[fatal] {p.get('reason')}", file=sys.stderr)
            done.set()

    pid = device.spawn([win_exe, "/nointro"], cwd=win_cwd)
    session = device.attach(pid)
    script = session.create_script(AGENT_JS)
    script.on("message", on_message)
    script.load()
    script.exports_sync.init(args.max_hits)
    device.resume(pid)

    done.wait(timeout=args.timeout_s)

    hits = []
    try:
        hits = script.exports_sync.drain()
    except Exception as e:
        print(f"[drain-warn] {e}", file=sys.stderr)

    try:
        script.unload()
        session.detach()
        device.kill(pid)
    except Exception as e:
        print(f"[teardown-warn] {e}", file=sys.stderr)

    print(f"\n=== {len(hits)} hits total ===", file=sys.stderr)
    for label in sorted({h["label"] for h in hits}):
        subset = [h for h in hits if h["label"] == label]
        print(f"\n--- label={label}: {len(subset)} hit(s) ---", file=sys.stderr)
        by_caller = Counter(h["caller_cls"] for h in subset)
        print("  Immediate callers:", file=sys.stderr)
        for c, n in by_caller.most_common(10):
            print(f"    {c}: {n}", file=sys.stderr)
        if subset:
            print(f"  First-hit backtrace (frame={subset[0]['frame']}, "
                  f"t={subset[0]['t_ms']} ms):", file=sys.stderr)
            for i, fr in enumerate(subset[0]["backtrace"]):
                cls = fr.get("cls") or fr.get("error") or "?"
                sym = fr.get("sym") or {}
                name = sym.get("name") or ""
                print(f"    #{i:<2} {cls}  {name}", file=sys.stderr)
            print(f"  First-hit raw stack (top 16 dwords):", file=sys.stderr)
            for s in subset[0].get("raw_stack", []):
                print(f"    +{s['off']:#04x} = {s['addr']:#010x}  {s['cls']}",
                      file=sys.stderr)
            frames_seen = [h["frame"] for h in subset]
            deltas = [frames_seen[i+1] - frames_seen[i]
                      for i in range(len(frames_seen)-1)]
            if deltas:
                print(f"  Frame deltas: min={min(deltas)} "
                      f"max={max(deltas)} mean={sum(deltas)/len(deltas):.1f}",
                      file=sys.stderr)

    if args.out:
        args.out.parent.mkdir(parents=True, exist_ok=True)
        args.out.write_text(json.dumps({"hits": hits}, indent=2))
        print(f"\nwrote {args.out}", file=sys.stderr)
    return 0 if hits else 1


if __name__ == "__main__":
    sys.exit(main())
