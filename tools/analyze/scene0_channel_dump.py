#!/usr/bin/env python3
"""
scene0_channel_dump.py — dump CMainFrame.scene[0]'s C2DAnimation channel
arrays end-to-end.  Produces the precise title-screen render spec.

Per docs/findings/winmain-and-bootstrap.md §"vtable[0x27] → FUN_004ad540
(per-frame DRAW)", scene[0] holds (per frame_idx, per channel_idx):
    key_a[f][c]    int  — first cache key
    key_b[f][c]    int  — second cache key
    rect[f][c]     int[4]  — (x, y, w, h) in scene coords
    channel_count[f]  int  — how many channels for frame f

Layout:
    this+0x94    frame_count (int)
    this+0x98    int**  key_a    [frame_count] ptrs → arrays of int
    this+0x9c    int**  key_b    [frame_count] ptrs → arrays of int
    this+0xa0    int**  rects    [frame_count] ptrs → arrays of int[4]
    this+0xa4    int*   counts   [frame_count]      // channels per frame

Output: JSON with frame_count, plus a list of frames each containing
channel_count + a list of {key_a, key_b, rect} per channel.

Usage:
    nix develop --command python3 tools/analyze/scene0_channel_dump.py \\
        --remote cutestation.soy:27042 --out runs/scene0_channels.json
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
// Snapshot multiple scenes in one pass.
const SCENES = [
    ['CMainFrame.scene[0]', 0x006da610],
    ['CMainFrame.scene[1]', 0x006da6e8],
    // Scrollbar renderer caller stashed key=16012; if there's a known
    // external active C2DAnimation we want to inspect, add here.
];
const MAIN_LOOP_RVA  = 0x000b8a40;
const DRAW_RVA       = 0x000ad540;

let g_mod = null;
let g_done = false;
let g_external_draws = new Map();   // this_va → snapshot

function safeReadU32(p) {
    try { return p.readU32(); } catch (e) { return null; }
}

function readIntArrayAt(addrU, n) {
    const out = [];
    if (!addrU || n <= 0) return out;
    const base = ptr('0x' + addrU.toString(16));
    for (let i = 0; i < n; i++) {
        out.push(safeReadU32(base.add(i * 4)));
    }
    return out;
}

function dumpSceneAt(label, addr) {
    const SCENE0_VA = ptr(addr);
    const frame_count = safeReadU32(SCENE0_VA.add(0x94)) || 0;
    const ch_key_aU   = safeReadU32(SCENE0_VA.add(0x98));
    const ch_key_bU   = safeReadU32(SCENE0_VA.add(0x9c));
    const ch_rectsU   = safeReadU32(SCENE0_VA.add(0xa0));
    const ch_countsU  = safeReadU32(SCENE0_VA.add(0xa4));

    // The per-frame channel_count is at +0xa4 directly (flat int array).
    const counts = readIntArrayAt(ch_countsU, frame_count);

    // Outer arrays at +0x98, +0x9c, +0xa0 are arrays of pointers.
    const key_a_ptrs = readIntArrayAt(ch_key_aU, frame_count);
    const key_b_ptrs = readIntArrayAt(ch_key_bU, frame_count);
    const rects_ptrs = readIntArrayAt(ch_rectsU, frame_count);

    const frames = [];
    for (let f = 0; f < frame_count; f++) {
        const cc = counts[f] || 0;
        const ka = readIntArrayAt(key_a_ptrs[f], cc);
        const kb = readIntArrayAt(key_b_ptrs[f], cc);
        // rect array is [(x,y,w,h)] per channel → 4 ints per channel.
        const rectFlat = readIntArrayAt(rects_ptrs[f], cc * 4);
        const channels = [];
        for (let c = 0; c < cc; c++) {
            channels.push({
                key_a: ka[c],
                key_b: kb[c],
                rect: [
                    rectFlat[c * 4 + 0],   // x
                    rectFlat[c * 4 + 1],   // y
                    rectFlat[c * 4 + 2],   // w
                    rectFlat[c * 4 + 3],   // h
                ],
            });
        }
        frames.push({
            idx: f,
            channel_count: cc,
            ptrs: {
                key_a: key_a_ptrs[f],
                key_b: key_b_ptrs[f],
                rect:  rects_ptrs[f],
            },
            channels: channels,
        });
    }

    // Also read scene's sub-rect (cached at `+0x4c..+0x58`).
    const sub_rect = readIntArrayAt(SCENE0_VA.add(0x4c).toUInt32(), 4);

    send({
        kind: 'dump',
        label: label,
        this_va: SCENE0_VA.toString(),
        frame_count: frame_count,
        outer_ptrs: {
            key_a: ch_key_aU,
            key_b: ch_key_bU,
            rect:  ch_rectsU,
            counts: ch_countsU,
        },
        sub_rect: sub_rect,
        frames: frames,
    });
}

function dumpAll() {
    for (const [label, addr] of SCENES) {
        dumpSceneAt(label, addr);
    }
    // Also dump any external instance we saw drawing.
    for (const [thisVa, info] of g_external_draws.entries()) {
        dumpSceneAt('external@' + ptr(thisVa).toString(), thisVa);
    }
}

rpc.exports = {
    init: function () {
        g_mod = Process.findModuleByName('Patrician3.exe');
        if (!g_mod) { send({kind:'fatal', reason:'no module'}); return; }
        send({kind:'ready'});

        // Track every C2DAnimation that fires its draw with non-empty
        // channels, so we can dump those too.
        const drawFn = g_mod.base.add(DRAW_RVA);
        Interceptor.attach(drawFn, {
            onEnter: function () {
                const t  = this.context.ecx;
                const tU = t.toUInt32();
                // Skip the scenes we already enumerate explicitly.
                for (const [_, addr] of SCENES) {
                    if (tU === addr) return;
                }
                const fc = safeReadU32(t.add(0x94));
                const ka = safeReadU32(t.add(0x98));
                if (!fc || !ka) return;
                if (!g_external_draws.has(tU)) {
                    g_external_draws.set(tU, { first_seen: Date.now() });
                }
            },
        });

        const mainLoop = g_mod.base.add(MAIN_LOOP_RVA);
        // Snapshot at frame 1 (channels expected to be populated by then),
        // also at frame 30 and 120 to confirm stability.
        const targets = new Set([1, 30, 120]);
        let g_frame = 0;
        Interceptor.attach(mainLoop, {
            onEnter: function () {
                g_frame++;
                if (targets.has(g_frame)) {
                    dumpAll();
                    if (g_frame === 120) {
                        g_done = true;
                        send({kind:'done'});
                    }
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
    dumps: list[dict] = []

    def on_message(message, _data):
        if message.get("type") != "send":
            if message.get("type") == "error":
                print(f"[frida-error] {message}", file=sys.stderr)
            return
        p = message.get("payload") or {}
        kind = p.get("kind")
        if kind == "ready":
            print("[ready]", file=sys.stderr)
        elif kind == "dump":
            dumps.append(p)
            print(f"\n[dump #{len(dumps)}] {p['label']:<28} {p['this_va']}  "
                  f"frame_count={p['frame_count']}  "
                  f"sub_rect={p.get('sub_rect')}", file=sys.stderr)
            for f in p["frames"]:
                print(f"  frame {f['idx']}: channel_count={f['channel_count']}",
                      file=sys.stderr)
                for c, ch in enumerate(f["channels"]):
                    print(f"    ch{c}: key=({ch['key_a']},{ch['key_b']})  "
                          f"rect={ch['rect']}", file=sys.stderr)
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

    if args.out and dumps:
        args.out.parent.mkdir(parents=True, exist_ok=True)
        args.out.write_text(json.dumps({"dumps": dumps}, indent=2))
        print(f"\nwrote {args.out}", file=sys.stderr)
    return 0 if dumps else 1


if __name__ == "__main__":
    sys.exit(main())
