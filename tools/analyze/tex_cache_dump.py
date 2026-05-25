#!/usr/bin/env python3
"""
tex_cache_dump.py — snapshot the texture-cache singleton at 0x006da820 at
several points during startup, and log the live (key_a, key_b) lookups
flowing through FUN_004ad680 (the per-channel blit loop).

Goal: see when and how the primary buffer (+0x04/+0x08/+0x0c/+0x10) fills.
Static analysis enumerated 6 methods on the cache class and none of them
inserts into the primary — see docs/findings/winmain-and-bootstrap.md
§"Texture-cache class layout".  This script answers it dynamically.

Output:
  - three snapshots of the cache (after first main-loop, after ~60, ~600)
  - per-snapshot: primary count + keys + refcounts, secondary count + array,
    first 8 entries' texture_ptr/sub_count/first-meta-block
  - sampled blit-loop traces: for each second elapsed, up to 16 live
    (key_a, key_b, handle_hit?) tuples observed at FUN_004b3d50 entry

Usage:
    nix develop --command python3 tools/analyze/tex_cache_dump.py \\
        --remote cutestation.soy:27042 --out runs/tex_cache_dump.json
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

AGENT_JS = r"""
const MAIN_LOOP_BODY_RVA = 0x000b8a40;   // FUN_004b8a40
const CACHE_RVA          = 0x002da820;   // 0x006da820 - 0x00400000
const LOOKUP_RVA         = 0x000b3d50;   // FUN_004b3d50  (key_a, key_b, &h, &m)

const SNAPSHOT_FRAMES = [1, 60, 600];
const MAX_ENTRIES_DUMPED = 8;
const MAX_LOOKUPS_PER_SEC = 16;

let g_mod = null;
let g_frame = 0;
let g_done_snapshots = 0;
let g_lookups = [];
let g_lookup_count_this_sec = 0;
let g_lookup_window_start = 0;

function safeReadU32(p) {
    try { return p.readU32(); } catch (e) { return null; }
}

function readIntArray(basePtr, count) {
    const out = [];
    if (basePtr.isNull() || count <= 0) return out;
    for (let i = 0; i < count; i++) {
        out.push(safeReadU32(basePtr.add(i * 4)));
    }
    return out;
}

function readMeta16(p) {
    try {
        const bytes = p.readByteArray(16);
        const u8 = new Uint8Array(bytes);
        return Array.from(u8);
    } catch (e) { return null; }
}

function readEntry(entryPtr) {
    if (entryPtr === null || entryPtr.isNull()) return null;
    const out = { va: entryPtr.toString() };
    out.vtable      = safeReadU32(entryPtr);
    out.texture_ptr = safeReadU32(entryPtr.add(0x04));
    out.meta_base   = safeReadU32(entryPtr.add(0x0c));
    out.sub_count   = safeReadU32(entryPtr.add(0x14));
    if (out.meta_base && out.sub_count) {
        const mb = ptr('0x' + out.meta_base.toString(16));
        const dump_n = Math.min(out.sub_count, 4);
        out.meta_first = [];
        for (let i = 0; i < dump_n; i++) {
            out.meta_first.push(readMeta16(mb.add(i * 16)));
        }
    }
    return out;
}

function dumpCache(label) {
    const cache = g_mod.base.add(CACHE_RVA);
    const entriesPtrU = safeReadU32(cache.add(0x04));
    const keysPtrU    = safeReadU32(cache.add(0x08));
    const refsPtrU    = safeReadU32(cache.add(0x0c));
    const count       = safeReadU32(cache.add(0x10)) || 0;
    const secAU       = safeReadU32(cache.add(0x14));
    const secBU       = safeReadU32(cache.add(0x18));
    const secCount    = safeReadU32(cache.add(0x1c)) || 0;
    const flag        = safeReadU32(cache.add(0x20));

    const out = {
        label: label,
        frame: g_frame,
        cache_va: cache.toString(),
        primary: {
            count: count,
            entries_ptr: entriesPtrU,
            keys_ptr: keysPtrU,
            refcounts_ptr: refsPtrU,
            keys: keysPtrU ? readIntArray(ptr('0x' + keysPtrU.toString(16)), count) : [],
            refcounts: refsPtrU ? readIntArray(ptr('0x' + refsPtrU.toString(16)), count) : [],
        },
        secondary: {
            count: secCount,
            a_ptr: secAU,
            b_ptr: secBU,
            a: secAU ? readIntArray(ptr('0x' + secAU.toString(16)), secCount) : [],
            b: secBU ? readIntArray(ptr('0x' + secBU.toString(16)), secCount) : [],
        },
        flag: flag,
        entries_sample: [],
    };

    if (entriesPtrU && count > 0) {
        const ep = ptr('0x' + entriesPtrU.toString(16));
        const n = Math.min(count, MAX_ENTRIES_DUMPED);
        for (let i = 0; i < n; i++) {
            const eVal = safeReadU32(ep.add(i * 4));
            const e = (eVal && eVal !== 0)
                ? readEntry(ptr('0x' + eVal.toString(16)))
                : null;
            out.entries_sample.push({ idx: i, entry_ptr: eVal, entry: e });
        }
    }
    send({ kind: 'snapshot', payload: out });
}

rpc.exports = {
    init: function () {
        g_mod = Process.findModuleByName("Patrician3.exe");
        if (!g_mod) {
            send({ kind: "fatal", reason: "Patrician3.exe module not found" });
            return;
        }
        const mainLoop = g_mod.base.add(MAIN_LOOP_BODY_RVA);
        const lookup   = g_mod.base.add(LOOKUP_RVA);
        send({ kind: "ready", base: g_mod.base.toString(),
               main_loop: mainLoop.toString(),
               lookup:    lookup.toString(),
               cache:     g_mod.base.add(CACHE_RVA).toString() });

        Interceptor.attach(mainLoop, {
            onEnter: function () {
                g_frame++;
                if (g_done_snapshots < SNAPSHOT_FRAMES.length &&
                    g_frame >= SNAPSHOT_FRAMES[g_done_snapshots]) {
                    dumpCache('frame_' + g_frame);
                    g_done_snapshots++;
                    if (g_done_snapshots >= SNAPSHOT_FRAMES.length) {
                        send({ kind: 'snapshots_done' });
                    }
                }
            },
        });

        // FUN_004b3d50 is __thiscall: this in ECX, 4 stack args.
        // Rate-limit so we don't drown in messages.
        Interceptor.attach(lookup, {
            onEnter: function (args) {
                const now = Date.now();
                if (now - g_lookup_window_start >= 1000) {
                    g_lookup_window_start = now;
                    g_lookup_count_this_sec = 0;
                }
                if (g_lookup_count_this_sec >= MAX_LOOKUPS_PER_SEC) return;
                g_lookup_count_this_sec++;
                // [esp+4]=key_a, [esp+8]=key_b, [esp+c]=&handle, [esp+10]=&meta
                this._sp = this.context.esp;
                this._key_a = this._sp.add(4).readU32();
                this._key_b = this._sp.add(8).readU32();
                this._hOut  = this._sp.add(0xc).readPointer();
                this._mOut  = this._sp.add(0x10).readPointer();
                this._cache = this.context.ecx;
            },
            onLeave: function (retval) {
                if (!this._key_a && this._key_a !== 0) return;
                let handle = null;
                let meta = null;
                try {
                    handle = this._hOut.readU32();
                    meta   = Array.from(new Uint8Array(this._mOut.readByteArray(16)));
                } catch (e) {}
                send({
                    kind: 'lookup',
                    frame: g_frame,
                    cache_va: this._cache.toString(),
                    key_a: this._key_a,
                    key_b: this._key_b,
                    ret: retval.toInt32() & 0xff,
                    handle: handle,
                    meta: meta,
                });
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
    ap.add_argument("--timeout-s", type=float, default=45.0,
                    help="give the engine this long to reach the last snapshot frame")
    ap.add_argument("--out", type=Path, default=None)
    args = ap.parse_args(argv)

    dm = frida.get_device_manager()
    try:
        device = dm.add_remote_device(args.remote)
    except frida.InvalidArgumentError:
        device = dm.get_device(args.remote)

    win_exe = wslpath_w(RETAIL_EXE)
    win_cwd = wslpath_w(ASSET_CWD)

    ready = threading.Event()
    done  = threading.Event()
    snapshots: list[dict] = []
    lookups: list[dict] = []

    def on_message(message, _data):
        if message.get("type") != "send":
            if message.get("type") == "error":
                print(f"[frida-error] {message}", file=sys.stderr)
            return
        p = message.get("payload") or {}
        kind = p.get("kind")
        if kind == "ready":
            ready.set()
            print(f"[ready] base={p.get('base')} cache={p.get('cache')} "
                  f"main_loop={p.get('main_loop')} lookup={p.get('lookup')}",
                  file=sys.stderr)
        elif kind == "fatal":
            print(f"[fatal] {p.get('reason')}", file=sys.stderr)
            done.set()
        elif kind == "snapshot":
            snap = p.get("payload") or {}
            snapshots.append(snap)
            print(f"[snapshot] {snap.get('label')} primary.count="
                  f"{snap.get('primary', {}).get('count')} "
                  f"secondary.count={snap.get('secondary', {}).get('count')}",
                  file=sys.stderr)
        elif kind == "snapshots_done":
            done.set()
        elif kind == "lookup":
            lookups.append(p)

    pid = device.spawn([win_exe, "/nointro"], cwd=win_cwd)
    session = device.attach(pid)
    script = session.create_script(AGENT_JS)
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

    out = {"snapshots": snapshots, "lookups": lookups}
    blob = json.dumps(out, indent=2)
    if args.out:
        args.out.parent.mkdir(parents=True, exist_ok=True)
        args.out.write_text(blob)
        print(f"wrote {args.out}", file=sys.stderr)
    else:
        print(blob)
    return 0 if snapshots else 1


if __name__ == "__main__":
    sys.exit(main())
