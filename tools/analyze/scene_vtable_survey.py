#!/usr/bin/env python3
"""
scene_vtable_survey.py — read the live CMainFrame to identify the scene-class
vtable addresses installed at embedded offsets +0x20 (scene 0) and +0xf8
(scene 1), and dump the first ~80 slots of each.

Static analysis got stuck: FUN_004b8940 dereferences `*(this+0x20)` as a
vtable, but the construction site that installs that vtable isn't in the
InitInstance pre-init chain (FUN_00402de0 zero-fills +0x1c..+0x34) and we
couldn't find a `lea reg,[this+0x20]; call ctor` pattern with the matching
+0xf8 follower.  Most likely candidates: a CMainFrame ctor invoked from a
CRT static initialiser, or a deferred allocator/path before FUN_004b8940
fires.  Either way, the fastest path to the vtable address is to read it
out of the live engine memory once FUN_004b8940 returns successfully.

Usage:
    nix develop --command python3 tools/analyze/scene_vtable_survey.py \
        --remote cutestation.soy:27042

Output is two JSON dumps (scene 0 + scene 1), each with:
    this_va       — CMainFrame instance VA
    vtable_va     — *(this+0x20 or +0xf8) at observation time
    slots         — [{ix, byte_off, va}] for the first ~80 vtable entries
    key_slots     — the slot meanings we already know from the main loop
                    body (per docs/findings/winmain-and-bootstrap.md)

Why hook fn_main_loop_body (not fn_init_instance / fn_004b8940): by the
time the message pump turns over for the first time, every embedded-scene
ctor has fired and both vtables are installed.  Hook = onEnter on the
*first* observed call; second invocation is a no-op.
"""
from __future__ import annotations

import argparse
import json
import subprocess
import sys
import threading
import time
from pathlib import Path

import frida

ROOT       = Path(__file__).resolve().parent.parent.parent
RETAIL_EXE = ROOT / "vendor" / "original" / "Patrician3.exe"
ASSET_CWD  = ROOT / "vendor" / "original"

# Tiny standalone agent — keeps the prod agent untouched.  Maps the engine
# module by name, reads CMainFrame fields, and emits one message.
AGENT_JS = r"""
const MAIN_LOOP_BODY_RVA = 0x000b8a40;      // FUN_004b8a40 - 0x400000
const SCENE0_OFF = 0x20;
const SCENE1_OFF = 0xf8;
const SLOT_COUNT = 80;

let g_mod   = null;
let g_done  = false;

function readVtableSlots(vtable_ptr, n) {
    const out = [];
    for (let i = 0; i < n; i++) {
        const slot = vtable_ptr.add(i * 4);
        let va;
        try {
            va = slot.readU32();
        } catch (e) {
            va = -1;
        }
        out.push({ ix: i, byte_off: i * 4, va: va });
    }
    return out;
}

function survey(thisPtr) {
    const out = { this_va: thisPtr.toString() };
    for (const [name, off] of [["scene0", SCENE0_OFF], ["scene1", SCENE1_OFF]]) {
        const fieldPtr = thisPtr.add(off);
        let vt;
        try {
            vt = fieldPtr.readPointer();
        } catch (e) {
            out[name] = { error: "read failed @ " + fieldPtr.toString() };
            continue;
        }
        out[name] = {
            field_va: fieldPtr.toString(),
            vtable_va: vt.toString(),
            slots: vt.isNull() ? [] : readVtableSlots(vt, SLOT_COUNT),
        };
    }
    return out;
}

rpc.exports = {
    init: function () {
        g_mod = Process.findModuleByName("Patrician3.exe");
        if (!g_mod) {
            send({ kind: "fatal", reason: "Patrician3.exe module not found" });
            return;
        }
        const tgt = g_mod.base.add(MAIN_LOOP_BODY_RVA);
        send({ kind: "ready", base: g_mod.base.toString(), hook: tgt.toString() });

        Interceptor.attach(tgt, {
            onEnter: function (args) {
                if (g_done) return;
                g_done = true;
                const ecx = this.context.ecx;
                const data = survey(ecx);
                send({ kind: "survey", payload: data });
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
    ap.add_argument("--timeout-s", type=float, default=15.0)
    ap.add_argument("--out", type=Path, default=None,
                    help="write full JSON dump to this path (default: stdout)")
    args = ap.parse_args(argv)

    dm = frida.get_device_manager()
    try:
        device = dm.add_remote_device(args.remote)
    except frida.InvalidArgumentError:
        device = dm.get_device(args.remote)

    win_exe = wslpath_w(RETAIL_EXE)
    win_cwd = wslpath_w(ASSET_CWD)

    ready = threading.Event()
    got = threading.Event()
    captured: dict = {}

    def on_message(message, _data):
        if message.get("type") != "send":
            if message.get("type") == "error":
                print(f"[frida-error] {message}", file=sys.stderr)
            return
        p = message.get("payload") or {}
        kind = p.get("kind")
        if kind == "ready":
            ready.set()
            print(f"[ready] base={p.get('base')} hook={p.get('hook')}",
                  file=sys.stderr)
        elif kind == "fatal":
            print(f"[fatal] {p.get('reason')}", file=sys.stderr)
            got.set()
        elif kind == "survey":
            captured.update(p.get("payload") or {})
            got.set()

    pid = device.spawn([win_exe, "/nointro"], cwd=win_cwd)
    session = device.attach(pid)
    script = session.create_script(AGENT_JS)
    script.on("message", on_message)
    script.load()
    script.exports_sync.init()
    device.resume(pid)

    if not ready.wait(timeout=args.timeout_s):
        print("[timeout] never got ready", file=sys.stderr)
    elif not got.wait(timeout=args.timeout_s):
        print("[timeout] never observed main_loop_body", file=sys.stderr)

    try:
        script.unload()
        session.detach()
        device.kill(pid)
    except Exception as e:
        print(f"[teardown-warn] {e}", file=sys.stderr)

    if not captured:
        return 1

    blob = json.dumps(captured, indent=2)
    if args.out:
        args.out.write_text(blob)
        print(f"wrote {args.out}", file=sys.stderr)
    else:
        print(blob)
    return 0


if __name__ == "__main__":
    sys.exit(main())
