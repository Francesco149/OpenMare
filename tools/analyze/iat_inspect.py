#!/usr/bin/env python3
"""
iat_inspect.py — verify the wrapper-IAT-patch hypothesis empirically.

Hypothesis (from docs/PROGRESS.md 2026-05-24 InitInstance fidelity pass):
the wrapper DDRAW.dll patches the host EXE's IAT entries (USER32 functions)
at DllMain time, redirecting them through wrapper-internal hooks. If
true, the IAT slot value should change after ddraw.dll loads — pointing
into DDRAW.dll's range, not USER32.dll's.

Static evidence already collected via r2 on the wrapper:
  - fcn @ 0x18046a70 takes one arg N (small int) and dispatches per-N
    to a per-(target_module, target_dll, target_func) patch block.
  - Each block: GetModuleHandleA(name) → walk imports → strlwr+strcmp
    name to "user32.dll" → walk thunks → strcmp name to "CreateWindowExW"
    etc → VirtualProtect → patch IAT slot.
  - 142 separate `push N; call 0x18001037 (=> 0x18046a70 thunk)` calls
    in the .text — so 142 distinct patches attempted at init.

This script reads selected IAT slots of the running process and reports
whether the slot value points into USER32 (=unpatched) or somewhere else
(=patched). Run twice: once with --exe dropin (openmare-debug.exe),
once with --exe retail (Patrician3.exe). Comparing the two tells us
which retail patches our drop-in's IAT misses.

Drop-in IAT slots (from i686-w64-mingw32-objdump -x build/openmare.exe;
RVAs, add image base 0x00400000 for VA):
    0x1e3d0  AdjustWindowRect       0x1e3fc  PostQuitMessage
    0x1e3d4  BeginPaint             0x1e400  RegisterClassA
    0x1e3d8  CreateWindowExA        0x1e404  SendMessageA
    0x1e3dc  DefWindowProcA         0x1e408  ShowCursor
    0x1e3e0  DestroyWindow          0x1e40c  ShowWindow
    0x1e3e4  DispatchMessageA       0x1e410  SystemParametersInfoA
    0x1e3e8  EndPaint               0x1e414  TranslateMessage
    0x1e3ec  GetSystemMetrics       0x1e418  UpdateWindow
    0x1e3f0  LoadIconA
    0x1e3f4  MessageBoxA
    0x1e3f8  PeekMessageA

Retail Patrician3.exe slots (subset, from objdump -x; same RVA→VA):
    0x26a3a4  CreateWindowExA       0x26a514  SetWindowLongA
    0x26a3a0  SetWindowsHookExA     0x26a518  SetWindowPos
    0x26a510  GetWindowLongA        0x26a53c  ShowWindow
    0x26a528  SystemParametersInfoA 0x26a540  PostMessageA

Usage:
    nix develop -c python3 tools/analyze/iat_inspect.py --target dropin
    nix develop -c python3 tools/analyze/iat_inspect.py --target retail
"""
from __future__ import annotations

import argparse
import json
import os
import shutil
import subprocess
import sys
import threading
import time
from pathlib import Path

import frida

ROOT       = Path(__file__).resolve().parent.parent.parent
AGENT_JS   = ROOT / "tools" / "frida" / "openmare-agent.js"
RETAIL_EXE = ROOT / "vendor" / "original" / "Patrician3.exe"
DROPIN_EXE = ROOT / "build" / "openmare-debug.exe"
ASSET_CWD  = ROOT / "vendor" / "original"

# (rva, friendly_name) — drop-in's USER32 IAT slots
DROPIN_USER32_SLOTS = [
    (0x1e3d0, "AdjustWindowRect"),
    (0x1e3d4, "BeginPaint"),
    (0x1e3d8, "CreateWindowExA"),
    (0x1e3dc, "DefWindowProcA"),
    (0x1e3e0, "DestroyWindow"),
    (0x1e3e4, "DispatchMessageA"),
    (0x1e3e8, "EndPaint"),
    (0x1e3ec, "GetSystemMetrics"),
    (0x1e3f0, "LoadIconA"),
    (0x1e3f4, "MessageBoxA"),
    (0x1e3f8, "PeekMessageA"),
    (0x1e3fc, "PostQuitMessage"),
    (0x1e400, "RegisterClassA"),
    (0x1e404, "SendMessageA"),
    (0x1e408, "ShowCursor"),
    (0x1e40c, "ShowWindow"),
    (0x1e410, "SystemParametersInfoA"),
    (0x1e414, "TranslateMessage"),
    (0x1e418, "UpdateWindow"),
]

# (rva, friendly_name) — retail Patrician3.exe USER32 IAT slots (subset
# focused on functions the wrapper is known to patch)
RETAIL_USER32_SLOTS = [
    (0x26a3a0, "SetWindowsHookExA"),
    (0x26a3a4, "CreateWindowExA"),
    (0x26a438, "MoveWindow"),
    (0x26a4b4, "GetWindowRect"),
    (0x26a510, "GetWindowLongA"),
    (0x26a514, "SetWindowLongA"),
    (0x26a518, "SetWindowPos"),
    (0x26a528, "SystemParametersInfoA"),
    (0x26a53c, "ShowWindow"),
    (0x26a540, "PostMessageA"),
    (0x26a360, "GetWindowPlacement"),
]


def wslpath_w(p: Path) -> str:
    return subprocess.run(
        ["wslpath", "-w", str(p)],
        capture_output=True, text=True, check=True,
    ).stdout.strip()


def find_owning_module(value: int, modules: list[dict]) -> tuple[str, int]:
    """Return (module_name, offset_within_module) for the module that
    contains the given VA, or ('?', 0) if unknown."""
    for m in modules:
        base = int(m["base"], 16)
        end  = base + m["size"]
        if base <= value < end:
            return m["name"], value - base
    return "?", 0


def main() -> int:
    ap = argparse.ArgumentParser(
        description=__doc__,
        formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--remote", default=os.environ.get(
        "OPENMARE_FRIDA_REMOTE", "cutestation.soy:27042"))
    ap.add_argument("--target", choices=["dropin", "retail"], required=True)
    ap.add_argument("--duration-ms", type=int, default=3000,
                    help="how long to wait after spawn before reading slots")
    args = ap.parse_args()

    if args.target == "dropin":
        slots = DROPIN_USER32_SLOTS
        # Copy the drop-in to /tmp so each run gets a fresh image
        # mapping (see tools/run-openmare.sh — WSL caches PE images
        # by path).
        stamp = os.getpid()
        tmp_exe = Path(f"/tmp/openmare-iat-{stamp}.exe")
        shutil.copy2(DROPIN_EXE, tmp_exe)
        try:
            win_exe = wslpath_w(tmp_exe)
            win_cwd = wslpath_w(ASSET_CWD)
            # IMPORTANT: don't pass --no-sgl — we WANT ddraw_dll.dll to
            # load, since that's what brings the wrapper ddraw.dll in.
            # --frames is set high so the process stays alive past the
            # init sequence + our duration-ms wait.
            argv = [win_exe, "--hide-window", "--frames", "10000"]
            return run_inspection(
                args.remote, argv, win_cwd, args.duration_ms,
                slots, label="dropin")
        finally:
            tmp_exe.unlink(missing_ok=True)
    else:
        slots = RETAIL_USER32_SLOTS
        win_exe = wslpath_w(RETAIL_EXE)
        win_cwd = wslpath_w(ASSET_CWD)
        # /nointro skips the intro videos but still runs DllMain etc.
        argv = [win_exe, "/nointro"]
        return run_inspection(
            args.remote, argv, win_cwd, args.duration_ms,
            slots, label="retail")


def run_inspection(remote: str, argv: list[str], win_cwd: str,
                   duration_ms: int, slots: list[tuple[int, str]],
                   label: str) -> int:
    dm = frida.get_device_manager()
    try:
        device = dm.add_remote_device(remote)
    except frida.InvalidArgumentError:
        device = dm.get_device(remote)

    ready = threading.Event()

    def on_message(message, _data):
        if message.get("type") == "error":
            print(f"[frida-error] {message}", file=sys.stderr)
            return
        if message.get("type") != "send":
            return
        p = message.get("payload") or {}
        if p.get("kind") == "ready":
            ready.set()

    print(f"[{label}] spawning {argv[0]} (cwd {win_cwd})")
    pid = device.spawn(argv, cwd=win_cwd)
    session = device.attach(pid)
    script = session.create_script(AGENT_JS.read_text())
    script.on("message", on_message)
    script.load()
    # Minimal init — we don't need any harness behaviors, just the
    # readU32 + enumerateModules RPCs.
    script.exports_sync.init({
        "hide_window": True,
        "capture_frames": [],
        "input_trace": [],
    })
    device.resume(pid)
    if not ready.wait(timeout=5):
        print(f"[{label}] agent didn't reach ready in 5s", file=sys.stderr)
        device.kill(pid)
        return 1

    # Wait for ddraw.dll DllMain to complete. The prior session logs
    # show wrapper init done by ~60ms — but we also want sgl_InitHardware
    # to fire (which is what triggers the wrapper to apply later
    # patches if any). The retail t_ms baseline is 220 (round 2)
    # and ~370 (round 3); 3 seconds is comfortably past all of that.
    time.sleep(duration_ms / 1000.0)

    # Enumerate modules to classify slot targets
    modules = script.exports_sync.enumerate_modules()
    user32 = next((m for m in modules
                   if m["name"].lower() == "user32.dll"), None)
    ddraw  = next((m for m in modules
                   if m["name"].lower() == "ddraw.dll"), None)

    print(f"\n[{label}] loaded module summary:")
    for nm in ("user32.dll", "ddraw.dll", "ddraw_dll.dll",
               "Patrician3.exe", "openmare-debug.exe",
               os.path.basename(argv[0])):
        m = next((x for x in modules
                  if x["name"].lower() == nm.lower()), None)
        if m:
            base = int(m["base"], 16)
            end  = base + m["size"]
            print(f"  {m['name']:32s} base=0x{base:08x}  end=0x{end:08x}  "
                  f"size=0x{m['size']:x}")

    if not user32:
        print(f"[{label}] WARN: user32.dll not loaded — can't classify",
              file=sys.stderr)

    # Read each slot, classify
    print(f"\n[{label}] IAT slots:")
    print(f"  {'rva':>8s}  {'name':24s}  {'slot_va':>10s}  "
          f"{'slot_value':>10s}  {'owner':24s}  {'offset':>8s}  patched?")
    patched_count = 0
    unpatched_count = 0
    for rva, fname in slots:
        slot_va = 0x00400000 + rva
        slot_value = script.exports_sync.read_u32(f"{slot_va:x}")
        slot_value &= 0xFFFFFFFF
        owner, off = find_owning_module(slot_value, modules)
        is_patched = (user32 is None) or (owner.lower() != "user32.dll")
        flag = "YES" if is_patched else "no"
        if is_patched:
            patched_count += 1
        else:
            unpatched_count += 1
        print(f"  0x{rva:06x}  {fname:24s}  0x{slot_va:08x}  "
              f"0x{slot_value:08x}  {owner:24s}  0x{off:06x}  {flag}")

    print(f"\n[{label}] summary: patched={patched_count}  "
          f"unpatched={unpatched_count}  total={len(slots)}")

    script.unload()
    session.detach()
    device.kill(pid)
    return 0


if __name__ == "__main__":
    sys.exit(main())
