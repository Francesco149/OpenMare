#!/usr/bin/env python3
"""
wrapper_inspect.py — inspect the wrapper ddraw.dll's runtime layout and
the bytes around the EndScene caller (retaddr 0x18042963 from the
d3d9_trace run at 2026-05-24).

Goal: identify the function in the wrapper that drives per-frame
EndScene calls, since the engine itself doesn't appear to call any
sgl_* or DDraw API per-frame post-init.
"""
from __future__ import annotations

import argparse
import json
import sys
import threading
import time
from pathlib import Path

import frida

ROOT = Path(__file__).resolve().parent.parent.parent
AGENT_JS = ROOT / "tools" / "frida" / "openmare-agent.js"
RETAIL_EXE = ROOT / "vendor" / "original" / "Patrician3.exe"
ASSET_CWD = ROOT / "vendor" / "original"


def wslpath_w(p: Path) -> str:
    import subprocess
    return subprocess.run(
        ["wslpath", "-w", str(p)],
        capture_output=True, text=True, check=True,
    ).stdout.strip()


def main():
    ap = argparse.ArgumentParser(description=__doc__,
        formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--remote", default="cutestation.soy:27042")
    ap.add_argument("--duration-ms", type=int, default=4000)
    args = ap.parse_args()

    dm = frida.get_device_manager()
    try:
        device = dm.add_remote_device(args.remote)
    except frida.InvalidArgumentError:
        device = dm.get_device(args.remote)

    win_exe = wslpath_w(RETAIL_EXE)
    win_cwd = wslpath_w(ASSET_CWD)

    ready = threading.Event()
    sgl_ready = threading.Event()

    def on_message(message, _data):
        if message.get("type") != "send":
            if message.get("type") == "error":
                print(f"[frida-error] {message}", file=sys.stderr)
            return
        p = message.get("payload") or {}
        if p.get("kind") == "ready":
            ready.set()
        elif p.get("kind") == "sgl_trace_ready":
            sgl_ready.set()

    pid = device.spawn([win_exe, "/nointro"], cwd=win_cwd)
    session = device.attach(pid)
    script = session.create_script(AGENT_JS.read_text())
    script.on("message", on_message)
    script.load()

    script.exports_sync.init({
        "sgl_trace": False, "hide_window": False,
        "capture_frames": [], "input_trace": [],
    })
    device.resume(pid)
    ready.wait(timeout=5)

    time.sleep(args.duration_ms / 1000.0)

    # Enumerate modules
    mods = script.exports_sync.enumerate_modules()
    interesting = sorted(
        [m for m in mods
         if any(k in m['name'].lower()
                for k in ['ddraw', 'd3d', 'patrician', 'sgl'])],
        key=lambda m: int(m['base'], 16))
    print("--- interesting modules ---")
    for m in interesting:
        base = int(m['base'], 16)
        end  = base + m['size']
        print(f"  {m['name']:40s} base=0x{base:08x} "
              f"size=0x{m['size']:08x} end=0x{end:08x} {m['path']}")

    # The retaddr from the d3d9_trace was 0x18042963 — somewhere in the
    # wrapper's address range. Find which module it's in.
    retaddr = 0x18042963
    print(f"\n--- looking up retaddr 0x{retaddr:08x} ---")
    for m in mods:
        base = int(m['base'], 16)
        end  = base + m['size']
        if base <= retaddr < end:
            print(f"  retaddr is in: {m['name']}  base=0x{base:08x}  "
                  f"offset=0x{retaddr - base:x}")
            # Read 32 bytes around the retaddr-5 (where the call sits)
            call_addr = retaddr - 5
            raw = script.exports_sync.read_bytes_at(hex(call_addr), 32)
            hex_str = ' '.join(f'{b:02x}' for b in raw)
            print(f"  bytes at retaddr-5 (call insn): {hex_str}")
            # Also read 64 bytes around for context
            bytes_ctx = script.exports_sync.read_bytes_at(
                hex(call_addr - 16), 80)
            hex_str = ' '.join(f'{b:02x}' for b in bytes_ctx)
            print(f"  bytes-16..+64 around: {hex_str}")
            break
    else:
        print(f"  retaddr 0x{retaddr:08x} not in any loaded module")

    script.unload()
    session.detach()
    device.kill(pid)


if __name__ == "__main__":
    main()
