"""drive/port.py — drive the OpenMare drop-in through a session spec's window.

The port self-captures (src/anchor_trace.c emits anchors; --capture-at-anchor
grabs grabs/anchor_<label>.bmp via sgl_GrabScreen — no Frida). We run it via
tools/run-openmare.sh (which REBUILDS src/ first — so a recapture picks up
code changes — copies the exe to a fresh /tmp image, and supervises through
the Job-Object launcher), then collect the labelled BMPs + the anchor stream
from the game dir into port_dir.

Collection contract (the openrecet label coordinate, verbatim):
    grabs/anchor_<ANCHOR>+<label>.bmp  →  port_dir/frames/frame_<label:05d>.bmp
    grabs/anchors.studio.jsonl         →  port_dir/anchors.jsonl
The raw Grab_NNNN.bmp intermediates the engine leaves behind are deleted so
grabs/ is left as found (the retail sweep snapshot-excludes pre-existing files,
but only if we don't accumulate junk run over run).
"""
from __future__ import annotations

import os
import re
import shutil
import subprocess
import time
from pathlib import Path

from ..model.spec import Spec
from ..paths import ROOT

RUN_SH = ROOT / "tools" / "run-openmare.sh"
ANCHORS_NAME = "anchors.studio.jsonl"


def _log(msg: str) -> None:
    print(f"trace_studio: [port] {msg}", flush=True)


def game_dir() -> Path | None:
    gd = os.environ.get("OPENMARE_GAME_DIR")
    return Path(gd) if gd else None


def _cap_flag(anchor: str, offset: int) -> str:
    return anchor if offset == 0 else f"{anchor}{offset:+d}"


def _label_of(stem: str, anchor: str) -> int | None:
    """anchor_INGAME+12 → 12; anchor_INGAME → 0; foreign stems → None."""
    m = re.fullmatch(rf"anchor_{re.escape(anchor)}(?:\+(\d+))?", stem)
    if not m:
        return None
    return int(m.group(1) or 0)


def capture_port(*, spec: Spec, port_dir: Path, result: dict) -> None:
    gd = game_dir()
    if gd is None:
        result["port_error"] = ("OPENMARE_GAME_DIR unset — run inside "
                                "`nix develop`")
        _log(result["port_error"])
        return
    grabs = gd / "grabs"
    grabs.mkdir(parents=True, exist_ok=True)

    port_dir.mkdir(parents=True, exist_ok=True)
    frames_dir = port_dir / "frames"
    frames_dir.mkdir(exist_ok=True)

    # Clear THIS run's artifact names (label grabs + the studio anchor stream);
    # snapshot what else exists so we can delete only the run's new raw grabs.
    for old in grabs.glob("anchor_*.bmp"):
        old.unlink()
    (grabs / ANCHORS_NAME).unlink(missing_ok=True)
    pre_existing = {p.name for p in grabs.iterdir()}

    # Stage the spec's input trace into the game dir so the exe (cwd = game
    # dir) finds it via a bare `--input-trace <basename>` in port_args. Keeps a
    # port-replay session self-contained: the port replays the SAME segtrace
    # retail does (frida_capture stages it host-side; here we mirror it into the
    # game dir). No-op for forced_state / idle sessions (no trace).
    if spec.trace:
        src = spec.resolve_trace()
        dst = gd / src.name
        try:
            if not dst.exists() or dst.read_bytes() != src.read_bytes():
                shutil.copyfile(src, dst)
                _log(f"staged input trace → {dst.name}")
        except OSError as e:                          # noqa: BLE001 — non-fatal
            _log(f"trace stage failed ({e!r}) — port replay may not load")

    win = spec.window
    cap_flags: list[str] = []
    for cs in win.cap_specs():
        cap_flags += ["--capture-at-anchor", _cap_flag(cs["name"], cs["offset"])]

    # Frame budget: the port enters MAIN_MENU at ~frame 1 and INGAME (forced)
    # within a few frames, so last_label + margin covers the window unless the
    # spec pins it.
    nframes = spec.port_frames or max(120, win.last_label + 90)
    timeout_ms = spec.port_timeout_ms or (nframes * 40 + 30_000)

    env = dict(os.environ)
    env["OPENMARE_FRAMES"] = str(nframes)
    env["OPENMARE_TIMEOUT_MS"] = str(timeout_ms)
    cmd = [str(RUN_SH), "--",
           "--anchor-trace", f"grabs/{ANCHORS_NAME}",
           *spec.port_args, *cap_flags]

    _log(f"window {win.anchor}+[{win.start}..{win.last_label}] stride "
         f"{win.stride} ({win.count} frames), {nframes} engine frames"
         + (" [FORCED STATE]" if spec.port_forced_state else ""))
    t0 = time.monotonic()
    try:
        proc = subprocess.run(cmd, env=env, cwd=str(ROOT),
                              capture_output=True, text=True,
                              timeout=timeout_ms / 1000 + 60)
        result["port_rc"] = proc.returncode
        for line in (proc.stderr or "").splitlines():
            if "anchor:" in line or "error" in line.lower():
                _log(f"  {line.strip()}")
        if proc.returncode != 0:
            tail = "\n".join((proc.stdout or "").splitlines()[-12:])
            result["port_error"] = f"run-openmare rc={proc.returncode}: {tail}"
    except subprocess.TimeoutExpired:
        result["port_rc"] = None
        result["port_error"] = "run-openmare.sh timed out"
        _log(result["port_error"])
    result["port_elapsed_ms"] = int((time.monotonic() - t0) * 1000)

    # Collect: labelled grabs → frames/frame_<label>.bmp (label space),
    # cropping to the spec's port content box when set (the port's fixed
    # 1280x1024 secondary leaves menu-phase content top-left in an oversized
    # surface — see model/spec.py port_crop).
    n = 0
    for p in sorted(grabs.glob("anchor_*.bmp")):
        lb = _label_of(p.stem, win.anchor)
        if lb is None:
            continue
        dst = frames_dir / f"frame_{lb:05d}.bmp"
        if spec.port_crop:
            from PIL import Image
            x, y, w, h = spec.port_crop
            Image.open(p).crop((x, y, x + w, y + h)).save(dst)
        else:
            shutil.copyfile(p, dst)
        p.unlink()
        n += 1
    result["port_frames"] = n
    _log(f"collected {n}/{win.count} window frames "
         f"({result['port_elapsed_ms']} ms)")

    # Anchor stream → port_dir/anchors.jsonl.
    src_anchors = grabs / ANCHORS_NAME
    if src_anchors.exists():
        shutil.copyfile(src_anchors, port_dir / "anchors.jsonl")
        src_anchors.unlink()
    else:
        _log("WARNING: port wrote no anchor stream "
             f"(grabs/{ANCHORS_NAME} missing)")

    # Leave grabs/ as found: drop the raw Grab_* intermediates this run added.
    for p in grabs.iterdir():
        if p.name not in pre_existing and p.suffix.lower() == ".bmp":
            p.unlink(missing_ok=True)
