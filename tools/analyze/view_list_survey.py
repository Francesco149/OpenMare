#!/usr/bin/env python3
"""
view_list_survey.py — walk the dynamic view linked list at CMainFrame +0x8
and identify each node's view class + vtable.

Open question (docs/findings/winmain-and-bootstrap.md §"View linked list"):
the per-frame walk calls view->vtable[0x26/0x4c/0x3e] on each node, but we
don't know what gets added to this list, when, or by whom.  Hypothesis: the
5 pre-loaded title-related assets that the C2DAnimation path never queries
(buttons atlas, globe atlas, colormap, edit cursor, 8-frame menu art)
render through views in this list — most likely as CButton/CStatic widgets
or a CDialog driven by FrameWnd/MFC.

Strategy:
  1. Hook FUN_004b8a40 (main loop body) onEnter — read CMainFrame from ECX.
  2. Snapshot list at frame 1 / 60 / 600:
     - count from +0x10
     - walk +0x8 head → next → next → ... up to N nodes, dumping {next,
       slot1, view_ptr} for each
     - for each view_ptr, read its vtable (first dword), then read the
       relevant vtable slots (0x26=Update, 0x4c=Render, 0x3e=post,
       0x4d=last-pass) → resolves to a code VA inside the engine.
  3. ALSO hook the head pointer `+0x8` itself with a small poller — when it
     transitions from sentinel-or-NULL to a real value, log the call stack
     so we can identify the inserter.

Usage:
    nix develop --command python3 tools/analyze/view_list_survey.py \\
        --remote cutestation.soy:27042 --out runs/view_list_survey.json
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
const MAIN_LOOP_BODY_RVA = 0x000b8a40;        // FUN_004b8a40
const CMAINFRAME_VA      = 0x006da5f0;        // singleton theApp
const VIEW_LIST_OFF      = 0x08;              // head pointer
const VIEW_COUNT_OFF     = 0x10;              // count
const DOC_PTR_OFF        = 0x0c;              // CDocument*
const SENTINEL_DAT       = 0x006dd564;        // doc says this is the sentinel
const DEFAULT_VIEW_DAT   = 0x006cbb40;        // global fallback view

const SNAPSHOT_FRAMES = [1, 5, 30, 120, 600];
const MAX_NODES       = 64;
// Vtable slots of interest (per docs §"View linked list"):
const VTABLE_SLOTS_OF_INTEREST = [
    0x00, 0x01, 0x02, 0x03,                  // ctor/dtor surface
    0x26,   // 0x98 — Update
    0x3d,   // 0xf4 — pre-render (doc-list path)
    0x3e,   // 0xf8 — post-render
    0x4b,   // 0x12c — Resize (doc-list)
    0x4c,   // 0x130 — Render (gated by +0x228)
    0x4d,   // 0x134 — last-pass
];

let g_mod = null;
let g_frame = 0;
let g_done_snapshots = 0;
let g_last_head = 0;
let g_t0 = 0;

function safeReadU32(p) {
    try { return p.readU32(); } catch (e) { return null; }
}
function safeReadPtr(p) {
    try { return p.readPointer(); } catch (e) { return null; }
}

function readVtableInteresting(vtPtr) {
    if (vtPtr === null || vtPtr.isNull()) return null;
    const out = {};
    for (const ix of VTABLE_SLOTS_OF_INTEREST) {
        out[ix] = safeReadU32(vtPtr.add(ix * 4));
    }
    return out;
}

function readNode(nodePtr) {
    if (!nodePtr || nodePtr.isNull()) return null;
    const out = {
        node_va: nodePtr.toString(),
        next:    safeReadU32(nodePtr.add(0)),
        slot1:   safeReadU32(nodePtr.add(4)),     // unknown
        view:    safeReadU32(nodePtr.add(8)),
    };
    if (out.view) {
        const vp = ptr('0x' + out.view.toString(16));
        out.view_vtable = safeReadU32(vp);
        if (out.view_vtable) {
            out.vtable_slots = readVtableInteresting(
                ptr('0x' + out.view_vtable.toString(16)));
        }
    }
    return out;
}

function snapshot(label) {
    const cmf = ptr(CMAINFRAME_VA);
    const headU  = safeReadU32(cmf.add(VIEW_LIST_OFF));
    const count  = safeReadU32(cmf.add(VIEW_COUNT_OFF));
    const docPtr = safeReadU32(cmf.add(DOC_PTR_OFF));
    const defView = safeReadU32(ptr(DEFAULT_VIEW_DAT));

    // Doc view: (*(this+0xc)+8)
    let docView = null;
    let docViewVtable = null;
    let docViewSlots = null;
    if (docPtr) {
        try {
            const dvp = ptr('0x' + docPtr.toString(16)).add(8).readU32();
            docView = dvp;
            if (dvp) {
                const dvtP = ptr('0x' + dvp.toString(16));
                docViewVtable = safeReadU32(dvtP);
                if (docViewVtable) {
                    docViewSlots = readVtableInteresting(
                        ptr('0x' + docViewVtable.toString(16)));
                }
            }
        } catch (e) {}
    }

    // Walk the +0x8 list — stop on NULL, sentinel, or wrap.
    const nodes = [];
    const seen = new Set();
    let curU = headU;
    let i = 0;
    while (curU && curU !== SENTINEL_DAT && i < MAX_NODES) {
        if (seen.has(curU)) {
            nodes.push({ note: 'cycle detected', loop_to: curU });
            break;
        }
        seen.add(curU);
        const nodePtr = ptr('0x' + curU.toString(16));
        const n = readNode(nodePtr);
        nodes.push(n);
        curU = n && n.next ? n.next : 0;
        i++;
    }
    if (curU === SENTINEL_DAT) {
        nodes.push({ note: 'reached sentinel', sentinel: SENTINEL_DAT });
    }

    send({
        kind: 'snapshot',
        label: label,
        t_ms: Date.now() - g_t0,
        frame: g_frame,
        head: headU,
        head_is_null:     headU === 0,
        head_is_sentinel: headU === SENTINEL_DAT,
        count: count,
        doc_ptr: docPtr,
        doc_view: docView,
        doc_view_vtable: docViewVtable,
        doc_view_slots: docViewSlots,
        default_view: defView,
        nodes: nodes,
    });
}

rpc.exports = {
    init: function () {
        g_mod = Process.findModuleByName('Patrician3.exe');
        if (!g_mod) {
            send({ kind: 'fatal', reason: 'Patrician3.exe not found' });
            return;
        }
        g_t0 = Date.now();
        send({ kind: 'ready', base: g_mod.base.toString() });

        const mainLoop = g_mod.base.add(MAIN_LOOP_BODY_RVA);
        Interceptor.attach(mainLoop, {
            onEnter: function () {
                g_frame++;
                // Snapshot at each scheduled frame.
                while (g_done_snapshots < SNAPSHOT_FRAMES.length &&
                       g_frame >= SNAPSHOT_FRAMES[g_done_snapshots]) {
                    snapshot('frame_' + g_frame);
                    g_done_snapshots++;
                }
                // Always report when head changes vs last frame.
                const cmf = ptr(CMAINFRAME_VA);
                const head = safeReadU32(cmf.add(VIEW_LIST_OFF)) || 0;
                if (head !== g_last_head) {
                    send({
                        kind: 'head_change',
                        frame: g_frame,
                        t_ms: Date.now() - g_t0,
                        from: g_last_head,
                        to: head,
                    });
                    g_last_head = head;
                }
                if (g_done_snapshots >= SNAPSHOT_FRAMES.length) {
                    send({ kind: 'done' });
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
    ap.add_argument("--out", type=Path, default=None)
    args = ap.parse_args(argv)

    dm = frida.get_device_manager()
    try:
        device = dm.add_remote_device(args.remote)
    except frida.InvalidArgumentError:
        device = dm.get_device(args.remote)

    win_exe = wslpath_w(RETAIL_EXE)
    win_cwd = wslpath_w(ASSET_CWD)

    snapshots: list[dict] = []
    head_changes: list[dict] = []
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
        elif kind == "snapshot":
            snapshots.append(p)
            print(f"  +{p['t_ms']:>5}ms  snapshot {p['label']:<10} "
                  f"head={p['head']:#x} count={p['count']} "
                  f"nodes={len([n for n in p['nodes'] if n and not n.get('note')])}",
                  file=sys.stderr)
        elif kind == "head_change":
            head_changes.append(p)
            print(f"  +{p['t_ms']:>5}ms  HEAD_CHANGE frame={p['frame']} "
                  f"{p['from']:#x} -> {p['to']:#x}", file=sys.stderr)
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

    out = {"snapshots": snapshots, "head_changes": head_changes}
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
