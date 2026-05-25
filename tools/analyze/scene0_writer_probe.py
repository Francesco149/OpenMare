#!/usr/bin/env python3
"""
scene0_writer_probe.py — find the writer that populates
CMainFrame.scene[0]+0x98..+0xa4 (the C2DAnimation channel pointers).

Background: scene[0] is the visible title-screen cursor C2DAnimation.
Its channels live at +0x98..+0xa4 (`ch_key_a`, `ch_key_b`, `ch_rect`,
`ch_zone`).  Prior trace (`c2danim_init_trace.py`) hooked
FUN_004acf90 (vtable[2], the INI loader) and reported scene[0] never
fired through it.  But FUN_004b8940 (InitInstance's "Error loading
standard settings" gate) appears to call `scene[0]->vtable[2]` directly.

This script probes the population path with three orthogonal hooks:

1. **FUN_004b8940 wrapper hook.**  Snapshots `scene[0]+0x94..+0xa8`
   before and after the call.  If the channel pointers transition
   from 0→non-NULL during this call, it IS the writer.

2. **FUN_004acf90 (vtable[2] init) raw hook.**  No filter — captures
   every fire with `this` and caller VA.  Confirms whether scene[0]
   ever appears as `this`.

3. **Memory poll (every 1 ms during the first 2 s after spawn).**
   Records the first frame at which `scene[0]+0x98` transitions
   from 0 to non-zero, plus the value it became and the call stack
   if available.  Belt and braces for the case where the writer
   isn't on either of the hooks above.

Output: JSON with all three findings.

Usage:
    nix develop --command python3 tools/analyze/scene0_writer_probe.py \\
        --remote cutestation.soy:27042 --out runs/scene0_writer_probe.json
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
const F004B8940_RVA = 0x000b8940;       // "Error loading standard settings"
const F004ACF90_RVA = 0x000acf90;       // C2DAnimation vtable[2] (INI init)
const F004ACDD0_RVA = 0x000acdd0;       // C2DAnimation ctor
const SCENE0_VA     = 0x006da610;       // CMainFrame.scene[0]
const SCENE1_VA     = 0x006da6e8;       // CMainFrame.scene[1]

let g_mod = null;
let g_t0  = 0;
let g_findings = {
    f004b8940_calls:    [],
    f004acf90_calls:    [],
    f004acdd0_scene_calls: [],
    poll_transitions:   [],
    scene_vtables:      {},
};
let g_poll_done = false;

function nowMs() { return Date.now() - g_t0; }

function safeReadU32(p) {
    try { return p.readU32(); } catch (e) { return null; }
}

function snapScene(addr) {
    const ap = ptr(addr);
    return {
        vtable:       safeReadU32(ap),
        frame_count:  safeReadU32(ap.add(0x94)),
        ch_key_a:     safeReadU32(ap.add(0x98)),
        ch_key_b:     safeReadU32(ap.add(0x9c)),
        ch_rect:      safeReadU32(ap.add(0xa0)),
        ch_zone:      safeReadU32(ap.add(0xa4)),
    };
}

rpc.exports = {
    init: function () {
        g_mod = Process.findModuleByName('Patrician3.exe');
        if (!g_mod) { send({kind:'fatal', reason:'no module'}); return; }
        g_t0 = Date.now();
        send({kind:'ready', base: g_mod.base.toString()});

        // Hook 1: FUN_004b8940 — snapshot scene[0]/[1] before+after.
        Interceptor.attach(g_mod.base.add(F004B8940_RVA), {
            onEnter: function () {
                this._before0 = snapScene(SCENE0_VA);
                this._before1 = snapScene(SCENE1_VA);
                this._this_ecx = this.context.ecx.toUInt32();
            },
            onLeave: function (rv) {
                const after0 = snapScene(SCENE0_VA);
                const after1 = snapScene(SCENE1_VA);
                g_findings.f004b8940_calls.push({
                    t_ms: nowMs(),
                    this_ecx: this._this_ecx,
                    before_scene0: this._before0,
                    after_scene0:  after0,
                    before_scene1: this._before1,
                    after_scene1:  after1,
                    retval: rv.toInt32(),
                });
            },
        });

        // Hook 2: FUN_004acf90 — every fire.
        Interceptor.attach(g_mod.base.add(F004ACF90_RVA), {
            onEnter: function () {
                const t = this.context.ecx.toUInt32();
                if (t === SCENE0_VA || t === SCENE1_VA ||
                        g_findings.f004acf90_calls.length < 50) {
                    g_findings.f004acf90_calls.push({
                        t_ms: nowMs(),
                        this_va: t,
                        is_scene: (t === SCENE0_VA) ? 'scene[0]' :
                                  (t === SCENE1_VA) ? 'scene[1]' : null,
                        caller: this.context.esp.readU32(),
                        arg0: this.context.esp.add(4).readU32(),
                        arg1: this.context.esp.add(8).readU32(),
                    });
                }
            },
        });

        // Hook 3: FUN_004acdd0 — C2DAnimation ctor (so we know when
        // scene[0]/[1] are actually constructed).
        Interceptor.attach(g_mod.base.add(F004ACDD0_RVA), {
            onEnter: function () {
                const t = this.context.ecx.toUInt32();
                if (t === SCENE0_VA || t === SCENE1_VA) {
                    g_findings.f004acdd0_scene_calls.push({
                        t_ms: nowMs(),
                        this_va: t,
                        is_scene: (t === SCENE0_VA) ? 'scene[0]' : 'scene[1]',
                        caller: this.context.esp.readU32(),
                    });
                }
            },
        });

        // Hook 4: poll loop — watch scene[0]+0x98 transition.
        let prev = safeReadU32(ptr(SCENE0_VA).add(0x98));
        const poll = setInterval(function () {
            if (g_poll_done) { clearInterval(poll); return; }
            const cur = safeReadU32(ptr(SCENE0_VA).add(0x98));
            if (cur !== prev) {
                g_findings.poll_transitions.push({
                    t_ms: nowMs(),
                    from: prev, to: cur,
                    full_state: snapScene(SCENE0_VA),
                });
                send({kind: 'transition',
                      t_ms: nowMs(), from: prev, to: cur});
                prev = cur;
            }
        }, 1);

        // Wrap up after 5 seconds.
        setTimeout(function () {
            g_poll_done = true;
            try {
                g_findings.scene_vtables = {
                    scene0: snapScene(SCENE0_VA),
                    scene1: snapScene(SCENE1_VA),
                };
            } catch (e) {}
            send({kind: 'done', t_ms: nowMs()});
        }, 5000);
    },
    drain: function () { return g_findings; },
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
    ap.add_argument("--timeout-s", type=float, default=20.0)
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
        kind = p.get("kind")
        if kind == "ready":
            print(f"[ready] base={p.get('base')}", file=sys.stderr)
        elif kind == "transition":
            print(f"  +{p['t_ms']}ms  scene[0]+0x98: "
                  f"0x{p['from']:x} → 0x{p['to']:x}", file=sys.stderr)
        elif kind == "done":
            print(f"[done] +{p['t_ms']}ms", file=sys.stderr)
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

    findings: dict = {}
    try:
        findings = script.exports_sync.drain()
    except Exception as e:
        print(f"[drain-warn] {e}", file=sys.stderr)

    try:
        script.unload()
        session.detach()
        device.kill(pid)
    except Exception as e:
        print(f"[teardown-warn] {e}", file=sys.stderr)

    print(f"\n=== summary ===", file=sys.stderr)
    print(f"FUN_004b8940 calls:  {len(findings.get('f004b8940_calls', []))}",
          file=sys.stderr)
    for c in findings.get("f004b8940_calls", []):
        b0 = c["before_scene0"]
        a0 = c["after_scene0"]
        b1 = c["before_scene1"]
        a1 = c["after_scene1"]
        print(f"  +{c['t_ms']}ms ecx={c['this_ecx']:#x} retval={c['retval']}",
              file=sys.stderr)
        print(f"    scene[0] before vt={b0['vtable']} fc={b0['frame_count']}"
              f" ka={b0['ch_key_a']} kb={b0['ch_key_b']}", file=sys.stderr)
        print(f"    scene[0]  after vt={a0['vtable']} fc={a0['frame_count']}"
              f" ka={a0['ch_key_a']} kb={a0['ch_key_b']}", file=sys.stderr)
        print(f"    scene[1] before vt={b1['vtable']} fc={b1['frame_count']}"
              f" ka={b1['ch_key_a']} kb={b1['ch_key_b']}", file=sys.stderr)
        print(f"    scene[1]  after vt={a1['vtable']} fc={a1['frame_count']}"
              f" ka={a1['ch_key_a']} kb={a1['ch_key_b']}", file=sys.stderr)

    f4acf90 = findings.get("f004acf90_calls", [])
    scene_acf90 = [c for c in f4acf90 if c.get("is_scene")]
    print(f"\nFUN_004acf90 (vtable[2]) fires total: {len(f4acf90)}",
          file=sys.stderr)
    print(f"  on scene[0]/[1]: {len(scene_acf90)}", file=sys.stderr)
    for c in scene_acf90[:10]:
        print(f"    +{c['t_ms']}ms {c['is_scene']} caller={c['caller']:#x}",
              file=sys.stderr)

    print(f"\nFUN_004acdd0 (C2DAnimation ctor) on scene[0]/[1]:",
          file=sys.stderr)
    for c in findings.get("f004acdd0_scene_calls", []):
        print(f"  +{c['t_ms']}ms {c['is_scene']} caller={c['caller']:#x}",
              file=sys.stderr)

    print(f"\nPoll transitions of scene[0]+0x98:", file=sys.stderr)
    for t in findings.get("poll_transitions", []):
        print(f"  +{t['t_ms']}ms  0x{t['from']:x} → 0x{t['to']:x}",
              file=sys.stderr)

    if args.out:
        args.out.parent.mkdir(parents=True, exist_ok=True)
        args.out.write_text(json.dumps(findings, indent=2))
        print(f"\nwrote {args.out}", file=sys.stderr)
    return 0


if __name__ == "__main__":
    sys.exit(main())
