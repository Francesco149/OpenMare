#!/usr/bin/env python3
"""
inspect_thunk_live.py — read live bytes from a running Patrician3.exe
to debug the post-init sgl_* trace silence.

Steady-state experiment:
    nix develop --command python3 tools/analyze/inspect_thunk_live.py \
        --remote cutestation.soy:27042 --duration-ms 5000

What it does:
    1. Spawns Patrician3.exe under the harness with --sgl-trace ON.
    2. Waits 4 seconds (well past the init+cleanup chain).
    3. Calls the agent's inspectSglPath RPC for sgl_GrabScreen:
       thunk @ 0x004bb550, slot @ 0x006da9ac, call site @ 0x004b908d.
    4. Prints the live bytes vs the known static bytes (from r2).

Static reference (from `r2 vendor/original/Patrician3.exe`):
    thunk @ 0x004bb550:    ff 25 ac a9 6d 00     jmp [0x6da9ac]
    callsite @ 0x004b908d: e8 be 24 00 00         call 0x4bb550

If the live thunk bytes still match the static bytes, Frida didn't
patch them (so Interceptor.attach is silently a no-op for 6-byte
ff-25 thunks).  If the live thunk bytes are something else, Frida
DID patch — and we expect to see a jump to a Frida trampoline.

Either way the slot_value should be a non-zero DLL pointer (sgl_*
target in the wrapper's SGL DLL).  If the slot value is zero or
points outside the DLL's range, the engine isn't calling through
this slot anymore.
"""
from __future__ import annotations

import argparse
import json
import sys
import threading
import time
from pathlib import Path

import frida

ROOT     = Path(__file__).resolve().parent.parent.parent
AGENT_JS = ROOT / "tools" / "frida" / "openmare-agent.js"
RETAIL_EXE = ROOT / "vendor" / "original" / "Patrician3.exe"
ASSET_CWD  = ROOT / "vendor" / "original"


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
    ap.add_argument("--duration-ms", type=int, default=5000,
                    help="how long to let the engine run before inspecting")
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
    init_done_t = [0.0]

    def on_message(message, _data):
        if message.get("type") != "send":
            if message.get("type") == "error":
                print(f"[frida-error] {message}", file=sys.stderr)
            return
        p = message.get("payload") or {}
        kind = p.get("kind")
        if kind == "ready":
            ready.set()
        elif kind == "sgl_trace_ready":
            sgl_ready.set()
            init_done_t[0] = time.monotonic()
            print(f"[sgl_trace_ready] installed={p.get('installed')} "
                  f"thunk_slots={p.get('thunk_slots')}")

    pid = device.spawn([win_exe, "/nointro"], cwd=win_cwd)
    session = device.attach(pid)
    script = session.create_script(AGENT_JS.read_text())
    script.on("message", on_message)
    script.load()

    script.exports_sync.init({
        "sgl_trace": True,
        "sgl_trace_until_frame": 100000,
        "hide_window": False,
        "capture_frames": [],
        "input_trace": [],
    })
    device.resume(pid)
    ready.wait(timeout=5)

    # Wait for the thunk install (happens onLeave fn_sgl_load_dll, ~1s in).
    sgl_ready.wait(timeout=5)

    # Then let the engine run for the requested duration (well past the
    # init+cleanup chain, so we're observing the steady-state silence).
    deadline = init_done_t[0] + args.duration_ms / 1000.0
    while time.monotonic() < deadline:
        time.sleep(0.1)

    # Inspect sgl_GrabScreen: thunk @ 0x004bb550, slot @ 0x006da9ac,
    # call site @ 0x004b908d. (from r2 disasm + the slot table dump)
    result = script.exports_sync.inspect_sgl_path(
        "0x004bb550", "0x006da9ac", "0x004b908d")
    print(json.dumps(result, indent=2))

    # Quick sanity: also inspect sgl_SwapBuffer (slot 0x6da9e8, thunk 0x4bb460,
    # called from fn_end_of_frame line at 0x4b9024 → call 0x4bb460)
    print("\n--- sgl_SwapBuffer ---")
    result2 = script.exports_sync.inspect_sgl_path(
        "0x004bb460", "0x006da9e8", "0x004b9024")
    print(json.dumps(result2, indent=2))

    script.unload()
    session.detach()
    device.kill(pid)


if __name__ == "__main__":
    main()
