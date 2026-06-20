#!/usr/bin/env python3
"""OpenMare native Trace Studio — PORT capture driver + replay verifier.

Drives the drop-in (build/openmare-debug.exe) with the capture proxy staged, pulls
the container from %LOCALAPPDATA% into a run dir, and (default) replays every kept
frame asserting bit-exact vs the proxy's secondary-surface reference.

Staging (non-invasive, robust): the game dir keeps a PERMANENT pristine copy of
the real SGL renderer as `ddraw_Dll_orig.dll` (the proxy's .def forwards there AND
replay loads it). During capture the proxy is staged AS `ddraw_Dll.dll`; on exit
(even on crash) `ddraw_Dll.dll` is restored from the pristine orig. A stale proxy
left by a killed run is auto-detected (by size) and restored before staging.

  nix develop --command python3 tools/trace_studio_native/port_capture.py \
      --session ingame --capframe 80 --capcount 8 --frames 110 --args --render-town
"""
import argparse
import os
import shutil
import subprocess
import sys
from pathlib import Path

ROOT      = Path(__file__).resolve().parents[2]
PROXY     = ROOT / "tools/trace_studio_native/proxy/ddraw_Dll.dll"
REPLAY    = ROOT / "tools/trace_studio_native/replay/replay.exe"
PORT_EXE  = ROOT / "build/openmare-debug.exe"
LAUNCHER  = ROOT / "build/openmare-launcher.exe"
REAL_PROXY_MAX = 300_000   # proxy DLL is ~140 KB; the real SGL is ~540 KB


def game_dir() -> Path:
    g = os.environ.get("OPENMARE_GAME_DIR") or "/mnt/c/GOG Games/Patrician 3"
    return Path(g)


def winpath(p) -> str:
    return subprocess.run(["wslpath", "-w", str(p)], capture_output=True, text=True,
                          check=True).stdout.strip()


def localappdata_trace() -> Path:
    out = subprocess.run(["cmd.exe", "/c", "echo %LOCALAPPDATA%"], capture_output=True,
                         text=True, cwd="/mnt/c").stdout.strip()
    wsl = subprocess.run(["wslpath", "-u", out], capture_output=True, text=True,
                         check=True).stdout.strip()
    return Path(wsl) / "openmare" / "trace"


def ensure_pristine(game: Path):
    """Guarantee game/ddraw_Dll_orig.dll is the pristine real SGL, and that
    game/ddraw_Dll.dll is real (not a stale proxy)."""
    real = game / "ddraw_Dll.dll"
    orig = game / "ddraw_Dll_orig.dll"
    if orig.exists():
        # a killed run may have left the proxy as ddraw_Dll.dll — restore it
        if real.exists() and real.stat().st_size < REAL_PROXY_MAX:
            shutil.copy2(orig, real)
            print("[stage] restored stale proxy -> real ddraw_Dll.dll from orig")
    else:
        if real.stat().st_size < REAL_PROXY_MAX:
            raise SystemExit("ddraw_Dll.dll looks like a proxy but no pristine orig exists — "
                             "restore the real SGL renderer first")
        shutil.copy2(real, orig)
        print(f"[stage] created pristine ddraw_Dll_orig.dll ({orig.stat().st_size} B)")


def capture(session: str, capframe: int, capcount: int, frames: int, args: list[str],
            verify: bool = True) -> int:
    game = game_dir()
    real = game / "ddraw_Dll.dll"
    orig = game / "ddraw_Dll_orig.dll"
    cfg  = game / "sgltrace.cfg"
    ensure_pristine(game)

    runs = ROOT / "runs/trace-studio-native" / session
    runs.mkdir(parents=True, exist_ok=True)
    out = localappdata_trace()
    shutil.rmtree(out, ignore_errors=True)

    # stage exe (fresh /tmp image so WSL doesn't reuse a mapping) + proxy + cfg
    stage = Path(f"/tmp/omcap-{os.getpid()}")
    stage.mkdir(exist_ok=True)
    exe = stage / "openmare-cap.exe"
    shutil.copy2(PORT_EXE, exe)
    shutil.copy2(PROXY, real)
    cfg.write_text(f"capframe={capframe}\ncapcount={capcount}\n")
    try:
        cmd = [str(LAUNCHER), "--timeout-ms", "40000", "--",
               str(exe), "--hide-window", "--frames", str(frames), *args]
        print(f"[capture] {' '.join(cmd)}")
        r = subprocess.run(["nix", "develop", str(ROOT), "--command", *cmd],
                           capture_output=True, text=True)
        for ln in (r.stdout + r.stderr).splitlines():
            if any(k in ln for k in ("KEEP", "FINALIZE", "error", "FATAL", "sgl_InitScreen")):
                print("   " + ln)
    finally:
        shutil.copy2(orig, real)        # restore pristine
        cfg.unlink(missing_ok=True)
        shutil.rmtree(stage, ignore_errors=True)
        print("[stage] restored real ddraw_Dll.dll")

    cap = out / "sgltrace.bin"
    if not cap.exists():
        print("[capture] FAILED — no container produced"); return 1
    for f in out.iterdir():
        shutil.copy2(f, runs / f.name)
    print(f"[capture] container + refs -> {runs}")

    # Keep the "OpenMare Trace Studio" desktop/Start-Menu shortcut pointed at this
    # fresh capture (best-effort; no-op if C:\ is unavailable). The native viewer
    # is the studio — the browser SPA is archived. See studio_pointer.py +
    # install-studio-shortcut.sh.
    try:
        from studio_pointer import write_pointer
        if write_pointer(runs):
            print(f"[capture] studio shortcut -> {runs.name}")
    except Exception as e:
        print(f"[capture] (studio pointer not updated: {e})")

    if verify:
        return verify_run(runs)
    return 0


def verify_run(runs: Path) -> int:
    """Replay every frame and assert bit-exact vs the captured references."""
    if not REPLAY.exists():
        print("[verify] replay.exe not built"); return 1
    r = subprocess.run(["nix", "develop", str(ROOT), "--command", str(REPLAY),
                        winpath(runs / "sgltrace.bin"), "--gamedir", winpath(game_dir()),
                        "--dll", "ddraw_Dll_orig.dll", "--verify-dir", winpath(runs)],
                       capture_output=True, text=True)
    out = r.stdout + r.stderr
    for ln in out.splitlines():
        if any(k in ln for k in ("frame", "SUMMARY", "opened", "fail")):
            print("   " + ln)
    return 0 if "fails=0" in out and "DIFF" not in out else (0 if "fails=0" in out else 2)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--session", default="port")
    ap.add_argument("--capframe", type=int, default=30)
    ap.add_argument("--capcount", type=int, default=4)
    ap.add_argument("--frames", type=int, default=60)
    ap.add_argument("--args", nargs=argparse.REMAINDER, default=[],
                    help="extra args passed to the port (e.g. --render-town)")
    ap.add_argument("--no-verify", action="store_true")
    a = ap.parse_args()
    return capture(a.session, a.capframe, a.capcount, a.frames, a.args, not a.no_verify)


if __name__ == "__main__":
    sys.exit(main())
