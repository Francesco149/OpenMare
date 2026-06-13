#!/usr/bin/env python3
"""OpenMare native Trace Studio — RETAIL capture driver (Frida) + replay verify.

The retail counterpart of port_capture.py. Both the port and retail load the same
real SGL renderer by name, so the SAME proxy ddraw_Dll.dll captures retail's
render program. Frida only does orchestration (spawn, turbo, hide, resolution
pin, the anchor arm); the proxy does ALL the d3d/SGL capture in-process.

Retail's present-count to a state is nondeterministic (intro videos / loads), so
the window is armed ANCHOR-RELATIVE: the agent calls the proxy's
OrSglArmRelative(offset,count) the first time the target anchor fires
(cfg.sgl_arm). The window lands `offset` presents after the anchor, relative to
the proxy's own present clock — no agent↔proxy clock alignment needed.

Staging mirrors port_capture: a permanent pristine ddraw_Dll_orig.dll in the game
dir (the proxy's .def forwards there AND replay loads it); the proxy is staged AS
ddraw_Dll.dll for the run and restored on exit (even on crash).

  nix develop --command python3 tools/trace_studio_native/retail_capture.py \
      --session retail-menu --anchor MAIN_MENU --offset 4 --count 4 --seconds 40
"""
import argparse
import shutil
import subprocess
import sys
import threading
import time
from pathlib import Path

import frida

ROOT       = Path(__file__).resolve().parents[2]
PROXY      = ROOT / "tools/trace_studio_native/proxy/ddraw_Dll.dll"
REPLAY     = ROOT / "tools/trace_studio_native/replay/replay.exe"
AGENT_JS   = ROOT / "tools/frida/openmare-agent.js"
RETAIL_EXE = ROOT / "vendor/original/Patrician3.exe"
DEFAULT_REMOTE = "cutestation.soy:27042"
REAL_PROXY_MAX = 300_000


def game_dir() -> Path:
    import os
    return Path(os.environ.get("OPENMARE_GAME_DIR") or "/mnt/c/GOG Games/Patrician 3")


def winpath(p) -> str:
    return subprocess.run(["wslpath", "-w", str(p)], capture_output=True, text=True, check=True).stdout.strip()


def localappdata_trace() -> Path:
    out = subprocess.run(["cmd.exe", "/c", "echo %LOCALAPPDATA%"], capture_output=True,
                         text=True, cwd="/mnt/c").stdout.strip()
    wsl = subprocess.run(["wslpath", "-u", out], capture_output=True, text=True, check=True).stdout.strip()
    return Path(wsl) / "openmare" / "trace"


def ensure_pristine(game: Path):
    real, orig = game / "ddraw_Dll.dll", game / "ddraw_Dll_orig.dll"
    if orig.exists():
        if real.exists() and real.stat().st_size < REAL_PROXY_MAX:
            shutil.copy2(orig, real); print("[stage] restored stale proxy from orig")
    else:
        if real.stat().st_size < REAL_PROXY_MAX:
            raise SystemExit("ddraw_Dll.dll looks like a proxy but no pristine orig — restore the real SGL first")
        shutil.copy2(real, orig); print(f"[stage] created pristine ddraw_Dll_orig.dll")


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--session", default="retail")
    ap.add_argument("--anchor", default="MAIN_MENU", help="anchor whose entry arms the window")
    ap.add_argument("--offset", type=int, default=4, help="presents after the anchor to start (proxy clock)")
    ap.add_argument("--count", type=int, default=4, help="presents to keep")
    ap.add_argument("--seconds", type=float, default=45.0, help="wall-clock to let retail turbo-run")
    ap.add_argument("--res", default="1280x1024", help="force_resolution to match the port")
    ap.add_argument("--max-frames", type=int, default=60000)
    ap.add_argument("--no-verify", action="store_true")
    ap.add_argument("--frida-remote", default=DEFAULT_REMOTE)
    a = ap.parse_args()
    res_w, res_h = (int(x) for x in a.res.lower().split("x"))

    game = game_dir(); real = game / "ddraw_Dll.dll"; orig = game / "ddraw_Dll_orig.dll"
    ensure_pristine(game)
    runs = ROOT / "runs/trace-studio-native" / a.session; runs.mkdir(parents=True, exist_ok=True)
    out = localappdata_trace(); shutil.rmtree(out, ignore_errors=True); out.mkdir(parents=True, exist_ok=True)
    log = out / "sgltrace.log"

    shutil.copy2(PROXY, real)   # stage proxy AS ddraw_Dll.dll (forwards to orig)
    print(f"[stage] proxy staged; arm {a.anchor}+{a.offset} count={a.count}")

    detached = threading.Event(); armed = threading.Event(); msgs = []
    def on_message(message, data):
        if message.get("type") == "error":
            msgs.append("[frida-error] " + message.get("description", "")); return
        if message.get("type") == "send":
            p = message.get("payload") or {}
            if p.get("kind") == "sgl_arm":
                print(f"[arm]   agent armed proxy: {p.get('anchor')}@f={p.get('frame')} +{p.get('offset')} x{p.get('count')}")
                armed.set()
            elif p.get("kind") == "anchor":
                print(f"[anchor] {p.get('anchor')} @ f={p.get('frame')}")
            elif p.get("kind") == "log":
                m = str(p.get("msg", ""))
                if any(k in m.lower() for k in ("window", "popup", "fullscreen", "createdevice", "resol", "winhook", "hide")):
                    print(f"[agent] {m}")

    dm = frida.get_device_manager()
    try: dev = dm.add_remote_device(a.frida_remote)
    except frida.InvalidArgumentError: dev = dm.get_device(a.frida_remote)
    try: dev.enumerate_processes()
    except frida.ServerNotRunningError as e: raise SystemExit(f"frida-server unreachable at {a.frida_remote}: {e}")

    win_exe, win_cwd = winpath(RETAIL_EXE), winpath(game)
    # /nointro: skip the Bink intro videos (Intro_*.bik via binkplay.exe — a SEPARATE
    # fullscreen process the SGL windowing can't touch). The harness always passes it.
    print(f"[spawn] {win_exe} /nointro  cwd {win_cwd}")
    pid = dev.spawn([win_exe, "/nointro"], cwd=win_cwd)
    session = dev.attach(pid)
    session.on("detached", lambda reason, crash: (msgs.append(f"[detached] {reason} {crash}"), detached.set()))
    script = session.create_script(AGENT_JS.read_text())
    script.on("message", on_message); script.load()

    init_cfg = {
        "max_frames": a.max_frames, "input_trace": [], "force_input": False,
        # force_windowed: override the GOG ddraw wrapper's fullscreen desktop
        # takeover (retail passes fullscreen=1; the wrapper's D3D9 windowed device
        # re-shows the window, so hide_window alone is not enough — same override
        # the port's winhook applies). hide_window then keeps it off-screen.
        "force_windowed": True, "hide_window": True,
        "turbo": True, "turbo_step_ms": 17, "silent_audio": True,
        "anchor_trace": True, "force_resolution": [res_w, res_h],
        "sgl_arm": {"anchor": a.anchor, "offset": a.offset, "count": a.count},
    }
    print(f"[init]  force_resolution={res_w}x{res_h}, anchor-arm {a.anchor}+{a.offset}:{a.count}")
    script.exports_sync.init(init_cfg)

    def teardown():
        try: script.unload()
        except Exception as e: print(f"[teardown] unload: {e}")
        try: dev.kill(pid)
        except Exception as e: print(f"[teardown] kill: {e}")

    try:
        dev.resume(pid)
        t0 = time.monotonic(); deadline = t0 + a.seconds
        while time.monotonic() < deadline and not detached.is_set():
            time.sleep(0.3)
            if log.exists() and "FINALIZE" in log.read_text(errors="replace"):
                print(f"[run]   window finalized after {time.monotonic()-t0:.1f}s"); break
        print(f"[run]   ran {time.monotonic()-t0:.1f}s, detached={detached.is_set()}, armed={armed.is_set()}")
    finally:
        teardown()
        # dev.kill is async — the process may still hold ddraw_Dll.dll for a moment,
        # so retry the restore until the file unlocks (or give up after ~10 s).
        for attempt in range(40):
            try:
                shutil.copy2(orig, real); print("[stage] restored real ddraw_Dll.dll"); break
            except PermissionError:
                time.sleep(0.25)
        else:
            print("[stage] WARNING: could not restore ddraw_Dll.dll (still locked) — "
                  "run again to auto-restore from orig")
    for m in msgs: print(m)

    cap = out / "sgltrace.bin"
    if not cap.exists():
        print("[fail] no container produced");
        if log.exists(): print("--- proxy log ---\n" + log.read_text(errors="replace"))
        return 1
    keeps = [l for l in log.read_text(errors="replace").splitlines() if l.startswith("KEEP")]
    print(f"[cap]   {len(keeps)} frame(s) kept · {cap.stat().st_size/1048576:.1f} MB")
    if not keeps:
        print("[fail] proxy loaded but kept 0 frames — anchor never fired or window past run end")
        print("--- proxy log ---\n" + log.read_text(errors="replace")); return 1
    for f in out.iterdir(): shutil.copy2(f, runs / f.name)
    print(f"[cap]   -> {runs}")

    if a.no_verify: return 0
    r = subprocess.run(["nix", "develop", str(ROOT), "--command", str(REPLAY),
                        winpath(runs / "sgltrace.bin"), "--gamedir", winpath(game),
                        "--dll", "ddraw_Dll_orig.dll", "--verify-dir", winpath(runs)],
                       capture_output=True, text=True)
    for ln in (r.stdout + r.stderr).splitlines():
        if any(k in ln for k in ("frame", "SUMMARY", "opened", "fail")): print("   " + ln)
    return 0


if __name__ == "__main__":
    sys.exit(main())
