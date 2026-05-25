#!/usr/bin/env python3
"""
grab_screen_formats.py — enumerate sgl_GrabScreen(format, flag) by sweeping
each (format, flag) pair against the live retail engine and reading back
the resulting file from <game-dir>/grabs/.

Why: retail only ever calls `sgl_GrabScreen(2, 0)` which writes a BMP.
The slot accepts a `(format, flag)` pair though, and PROGRESS.md
carries forward an open question of which other format values are
accepted and what they write.

Strategy:
1. Spawn retail with /nointro, attach Frida.
2. Hook `end_of_frame` (FUN_004b8ff0). On entry, if the host has staged a
   matrix entry, the agent calls sgl_GrabScreen(fmt, flag) directly via
   `NativeFunction(FUN_004bb550)` — the same thunk retail itself uses.
3. The host stages one (fmt, flag) entry, waits for the agent's
   grab_fired event, snapshots grabs/, and records the new file's name
   + parsed BMP/TGA header.  One matrix entry per round-trip = no
   pairing races.

Output: JSON + a Markdown summary table on stderr.

Usage:
    nix develop --command python3 tools/analyze/grab_screen_formats.py \\
        --remote cutestation.soy:27042 --out runs/grab_screen_formats.json

The default sweep is (fmt ∈ 0..7) × (flag ∈ {0, 1}).  Override via
--formats / --flags (comma-separated decimal lists).
"""
from __future__ import annotations

import argparse
import json
import struct
import subprocess
import sys
import threading
import time
from pathlib import Path
from typing import Any

import frida

ROOT       = Path(__file__).resolve().parent.parent.parent
RETAIL_EXE = ROOT / "vendor" / "original" / "Patrician3.exe"
ASSET_CWD  = ROOT / "vendor" / "original"

AGENT_JS = r"""
const END_OF_FRAME_RVA = 0x000b8ff0;   // FUN_004b8ff0
const THUNK_GRAB_RVA   = 0x000bb550;   // FUN_004bb550 → sgl_GrabScreen
const TRIGGER_A_RVA    = 0x002dcbd1;   // DAT_006dcbd1 — engine's grab gate A
const TRIGGER_B_RVA    = 0x002dcc13;   // DAT_006dcc13 — engine's grab gate B

let g_mod = null;
let g_grab = null;
let g_t0  = 0;
let g_eof_fires = 0;
let g_pending_fmt = null;
let g_pending_flag = null;

function nowMs() { return Date.now() - g_t0; }

rpc.exports = {
    init: function () {
        g_mod = Process.findModuleByName('Patrician3.exe');
        if (!g_mod) {
            send({ kind: 'fatal', reason: 'Patrician3.exe not found' });
            return;
        }
        g_t0 = Date.now();

        // Call FUN_004bb550 directly via NativeFunction — same call site
        // retail's end_of_frame uses (line 94224 of all.c).  cdecl, two
        // int32 args, int32 return.  In practice the return value
        // appears to always be 0; we report it but don't gate on it.
        g_grab = new NativeFunction(g_mod.base.add(THUNK_GRAB_RVA),
                                    'int32', ['int32', 'int32'], 'mscdecl');

        // Make sure the engine's own trigger-byte mechanism never fires
        // — would race with our deliberate calls. Zero them on every
        // end_of_frame entry, before the engine reads them itself.
        const trigA = g_mod.base.add(TRIGGER_A_RVA);
        const trigB = g_mod.base.add(TRIGGER_B_RVA);

        Interceptor.attach(g_mod.base.add(END_OF_FRAME_RVA), {
            onEnter: function () {
                g_eof_fires += 1;
                try { trigA.writeU8(0); trigB.writeU8(0); } catch (e) {}
                if (g_pending_fmt === null) return;
                const fmt  = g_pending_fmt;
                const flag = g_pending_flag;
                g_pending_fmt = null;
                g_pending_flag = null;
                let rc = null, threw = null;
                try { rc = g_grab(fmt, flag); }
                catch (e) { threw = String(e); }
                send({
                    kind: 'grab_fired',
                    fmt: fmt, flag: flag,
                    rc: rc, threw: threw,
                    eof_fires: g_eof_fires,
                    t_ms: nowMs(),
                });
            },
        });

        send({
            kind: 'ready',
            base: g_mod.base.toString(),
            grab_thunk: g_mod.base.add(THUNK_GRAB_RVA).toString(),
        });
    },

    setPending: function (fmt, flag) {
        g_pending_fmt  = fmt | 0;
        g_pending_flag = flag | 0;
    },
    eofFires: function () { return g_eof_fires; },
};
"""


def wslpath_w(p: Path) -> str:
    return subprocess.run(
        ["wslpath", "-w", str(p)],
        capture_output=True, text=True, check=True,
    ).stdout.strip()


def parse_image_header(path: Path) -> dict[str, Any]:
    """Best-effort header parse for BMP and TGA files."""
    out: dict[str, Any] = {"size_on_disk": path.stat().st_size}
    suffix = path.suffix.lower()
    try:
        with path.open("rb") as f:
            head = f.read(0x36)
        if suffix == ".bmp" and head[:2] == b"BM":
            biw, bih = struct.unpack_from("<ii", head, 0x12)
            biplanes, bibpp = struct.unpack_from("<HH", head, 0x1a)
            out["kind"] = "BMP"
            out["w"]    = biw
            out["h"]    = bih
            out["bpp"]  = bibpp
        elif suffix == ".tga":
            # Targa header (uncompressed): id_len(1), colormap_type(1),
            # image_type(1), colormap_spec(5), x_origin(2), y_origin(2),
            # w(2), h(2), bpp(1), descriptor(1).  18 bytes total.
            id_len, cmap_t, img_t = struct.unpack_from("<BBB", head, 0)
            w, h, bpp, desc = struct.unpack_from("<HHBB", head, 12)
            out["kind"]          = "TGA"
            out["w"]             = w
            out["h"]             = h
            out["bpp"]           = bpp
            out["image_type"]    = img_t
            out["colormap_type"] = cmap_t
            out["id_len"]        = id_len
            out["descriptor"]    = desc
        else:
            out["kind"] = head[:2].hex()
    except (OSError, struct.error) as e:
        out["error"] = str(e)
    return out


def snapshot_grabs(grabs_dir: Path) -> set[str]:
    if not grabs_dir.exists():
        return set()
    return {p.name for p in grabs_dir.iterdir() if p.is_file()}


def parse_int_list(s: str) -> list[int]:
    return [int(x.strip(), 0) for x in s.split(",") if x.strip()]


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(
        description=__doc__,
        formatter_class=argparse.RawDescriptionHelpFormatter,
    )
    ap.add_argument("--remote", default="cutestation.soy:27042")
    ap.add_argument("--out", type=Path, default=None)
    ap.add_argument("--formats", default="0,1,2,3,4,5,6,7",
                    help="comma-separated format values to sweep (default 0..7)")
    ap.add_argument("--flags", default="0,1",
                    help="comma-separated flag values to sweep (default 0, 1)")
    ap.add_argument("--game-dir", type=Path, default=ASSET_CWD,
                    help="game dir whose grabs/ is checked (default vendor/original)")
    ap.add_argument("--warmup-ms", type=int, default=3000,
                    help="ms to wait after spawn before starting the sweep")
    ap.add_argument("--per-call-ms", type=int, default=800,
                    help="ms to wait per matrix entry for engine + file write")
    args = ap.parse_args(argv)

    formats = parse_int_list(args.formats)
    flags   = parse_int_list(args.flags)
    matrix  = [(f, g) for f in formats for g in flags]
    print(f"[sweep] {len(matrix)} (fmt, flag) pair(s): "
          f"fmt={formats} flag={flags}", file=sys.stderr)

    grabs_dir = args.game_dir / "grabs"
    pre_global = snapshot_grabs(grabs_dir)
    print(f"[sweep] grabs/ pre-existing: {len(pre_global)} file(s)", file=sys.stderr)

    dm = frida.get_device_manager()
    try:
        device = dm.add_remote_device(args.remote)
    except frida.InvalidArgumentError:
        device = dm.get_device(args.remote)

    win_exe = wslpath_w(RETAIL_EXE)
    win_cwd = wslpath_w(ASSET_CWD)

    log_lines: list[str] = []
    ready_evt = threading.Event()
    grab_fired_q: list[dict] = []
    grab_fired_evt = threading.Event()

    def on_message(message: dict, _data):
        if message.get("type") != "send":
            if message.get("type") == "error":
                log_lines.append(f"[error] {message}")
                print(f"[frida-error] {message}", file=sys.stderr)
            return
        p = message.get("payload") or {}
        kind = p.get("kind")
        if kind == "ready":
            log_lines.append(f"ready base={p.get('base')} grab_thunk={p.get('grab_thunk')}")
            print(f"[ready] base={p.get('base')}", file=sys.stderr)
            ready_evt.set()
        elif kind == "grab_fired":
            grab_fired_q.append(p)
            grab_fired_evt.set()
        elif kind == "fatal":
            log_lines.append(f"fatal: {p.get('reason')}")
            print(f"[fatal] {p.get('reason')}", file=sys.stderr)

    pid = device.spawn([win_exe, "/nointro"], cwd=win_cwd)
    session = device.attach(pid)
    script = session.create_script(AGENT_JS)
    script.on("message", on_message)
    script.load()
    script.exports_sync.init()
    device.resume(pid)

    if not ready_evt.wait(timeout=10.0):
        print("[sweep] agent never sent ready", file=sys.stderr)
        try:
            device.kill(pid)
        except Exception:
            pass
        return 2

    print(f"[sweep] warming up {args.warmup_ms} ms…", file=sys.stderr)
    time.sleep(args.warmup_ms / 1000.0)

    results: list[dict] = []
    pre = snapshot_grabs(grabs_dir)
    for tag, (fmt, flag) in enumerate(matrix):
        grab_fired_evt.clear()
        try:
            script.exports_sync.set_pending(fmt, flag)
        except frida.InvalidOperationError:
            print(f"[error] script destroyed before tag {tag}", file=sys.stderr)
            break

        if not grab_fired_evt.wait(timeout=args.per_call_ms / 1000.0):
            results.append({
                "tag": tag, "fmt": fmt, "flag": flag,
                "grab_fired": False,
                "produced": [],
            })
            print(f"  [{tag:>2}] fmt={fmt} flag={flag} → grab event TIMEOUT",
                  file=sys.stderr)
            continue

        fired = grab_fired_q.pop(0) if grab_fired_q else None

        # Give the engine a beat to finish writing the file.  ~150 ms is
        # generous — the file write is synchronous inside the grab call.
        time.sleep(0.15)
        after = snapshot_grabs(grabs_dir)
        new_names = sorted(after - pre)
        new_paths = [grabs_dir / n for n in new_names]
        files = [{"name": p.name, **parse_image_header(p)} for p in new_paths]
        results.append({
            "tag": tag, "fmt": fmt, "flag": flag,
            "grab_fired": True,
            "fired": fired,
            "produced": files,
        })
        pre = after
        rc_s = fired.get("rc") if fired else None
        threw_s = fired.get("threw") if fired else None
        suffix = f" rc={rc_s}" + (f" threw={threw_s!r}" if threw_s else "")
        print(f"  [{tag:>2}] fmt={fmt} flag={flag} →"
              f" {', '.join(f['name'] for f in files) or '(no file)'}{suffix}",
              file=sys.stderr)

    try:
        script.unload()
        session.detach()
        device.kill(pid)
    except Exception as e:
        print(f"[teardown-warn] {e}", file=sys.stderr)

    # Markdown summary table — most useful artefact for the docs.
    print("\n| tag | fmt | flag | file | size | kind | w×h | bpp |", file=sys.stderr)
    print("|-----|-----|------|------|------|------|-----|-----|", file=sys.stderr)
    for r in results:
        prod = r["produced"]
        if prod:
            for p in prod:
                wh = f"{p.get('w', '?')}×{p.get('h', '?')}" if "w" in p else "?"
                print(f"| {r['tag']} | {r['fmt']} | {r['flag']} | "
                      f"{p.get('name', '?')} | {p.get('size_on_disk', '?')} | "
                      f"{p.get('kind', '?')} | {wh} | {p.get('bpp', '?')} |",
                      file=sys.stderr)
        else:
            print(f"| {r['tag']} | {r['fmt']} | {r['flag']} | "
                  f"(none) | — | — | — | — |", file=sys.stderr)

    out = {
        "remote": args.remote,
        "formats": formats,
        "flags": flags,
        "grabs_dir_pre": sorted(pre_global),
        "results": results,
        "log": log_lines,
    }
    blob = json.dumps(out, indent=2)
    if args.out:
        args.out.parent.mkdir(parents=True, exist_ok=True)
        args.out.write_text(blob)
        print(f"\nwrote {args.out}  ({len(results)} results)", file=sys.stderr)
    return 0 if results else 1


if __name__ == "__main__":
    sys.exit(main())
