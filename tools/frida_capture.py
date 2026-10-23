#!/usr/bin/env python3
# RETIRED 2026-10-23 (owner decision): retail-side truth now comes from rhost — retail running inside our own process, hidden + deterministic (tools/rhost/README.md, docs/audits/2026-10-23-rhost-methodology.md). Kept for reference only; don't extend or run it for new work.
"""
tools/frida_capture.py — OpenMare Frida-driven retail harness.

Connects to a Windows-side frida-server (default cutestation.soy:27042 —
the standing server, shared with the openrecet sibling project), spawns
`vendor/original/Patrician3.exe` with `tools/frida/openmare-agent.js`
loaded, and lays artifacts down in a scenario-compatible run directory:

    <run_dir>/
        frames/frame_NNNNN.bmp        (once the DDraw hook is wired)
        audio.jsonl                   (Miles AIL_* events)
        trace.jsonl                   (input mask events, sparse)
        run.json                      (metadata)
        agent.log                     (Frida send(log) + errors)

The shape mirrors openrecet's frida_capture.py exactly so the same
downstream scenario-test pipeline can consume both projects' outputs.

The Phase A capability set:
    --hide-window         multi-API hide on all owned HWNDs
    --turbo               Sleep no-op + virtualised timeGetTime
    --silent-audio        Miles AIL_set_*_volume@8 clamp to 0
    --force-windowed      block desktop takeover (GDI + D3D9 layers)
    --record-input        log every WM_* the engine dispatches
    --input-trace FILE    replay a recorded WM_* trace (mouse-safe by default:
                          pins the engine's logical cursor globals + Send/Post
                          Message; never moves the OS cursor. --input-via-
                          messages for the legacy pure-message path)
    --capture-frames LIST trigger the engine's built-in BMP grab at given frames
    --force-resolution WxH   (stub — DDraw mode-set call site not yet resolved)
    --window-rect WxH[+X+Y]  reliable movable titled window at a chosen client
                          size + position (content fills it only at desktop
                          aspect; see the arg help — wrapper presents 4:3)
    --allow-cursor-clip   keep native ClipCursor confinement (default: release
                          it — the wrapper otherwise traps the host cursor)

The CLI exposes everything; module-level `run_capture()` is what
`tools/scenario-test.py` will call once we have scenarios.

frida-server setup (Windows side, one-time — same as openrecet):
    1. Download frida-server-<ver>-windows-x86_64.exe from the
       Frida releases page matching the Python frida version in nix.
    2. Rename → frida-server.exe, run it as Administrator (or use the
       auto-start helper below — needs UAC approval).
    3. Listens on 0.0.0.0:27042 so WSL can reach it across NAT.
"""

from __future__ import annotations

import argparse
import datetime as dt
import json
import os
import shutil
import signal
import struct
import subprocess
import sys
import threading
import time
from dataclasses import dataclass, field
from pathlib import Path
from typing import Any

import frida


ROOT       = Path(__file__).resolve().parent.parent
AGENT_JS   = ROOT / "tools" / "frida" / "openmare-agent.js"
RETAIL_EXE = ROOT / "vendor" / "original" / "Patrician3.exe"
ASSET_CWD  = ROOT / "vendor" / "original"

# Screen-state anchors the agent's anchorTick can emit / capture at. Shared by
# the CLI (--capture-at-anchor) and run_capture()'s scenario-harness callers.
ANCHOR_NAMES = {"MAIN_MENU", "SUBSCREEN", "INGAME"}


def parse_anchor_spec(spec: "str | dict") -> dict:
    """Normalize one capture-at-anchor spec → {"name", "offset"}.

    Accepts either a CLI string (``"INGAME"`` / ``"INGAME+5"``) or an
    already-parsed ``{"name", "offset"}`` dict (scenario.yaml hands us the
    latter). Raises ValueError on an unknown anchor or a bad/negative offset so
    callers can surface a clean message."""
    if isinstance(spec, dict):
        name = str(spec["name"]).strip().upper()
        offset = int(spec.get("offset", 0))
    else:
        name, sep, off_s = str(spec).partition("+")
        name = name.strip().upper()
        offset = int(off_s) if sep else 0
    if name not in ANCHOR_NAMES:
        raise ValueError(f"unknown anchor {name!r} (want one of "
                         f"{sorted(ANCHOR_NAMES)})")
    if offset < 0:
        raise ValueError("offset must be ≥ 0 (anchors fire forward in time)")
    return {"name": name, "offset": offset}

# cutestation.soy:27042 is the standing frida-server (always up on the Windows
# host); use it by default. The WSL2 Hyper-V firewall blocks the 127.0.0.1
# loopback to the host, so a literal localhost default times out — reach the
# host by name instead. Override with $OPENMARE_FRIDA_REMOTE (or the shared
# $OPENRECET_FRIDA_REMOTE) when pointing at a different server.
DEFAULT_REMOTE = os.environ.get("OPENMARE_FRIDA_REMOTE",
                                os.environ.get("OPENRECET_FRIDA_REMOTE",
                                               "cutestation.soy:27042"))

# Where to look for the Windows-side frida-server.exe when auto-starting.
# Same path layout openrecet uses (the user has one install for both projects).
DEFAULT_FRIDA_SERVER_EXE = Path(os.environ.get(
    "OPENMARE_FRIDA_SERVER_EXE",
    os.environ.get(
        "OPENRECET_FRIDA_SERVER_EXE",
        f"/mnt/c/Users/headpats/Documents/_devtools/"
        f"frida-server-{frida.__version__}-windows-x86_64/"
        f"frida-server-{frida.__version__}-windows-x86_64.exe")))


# ─── helpers ──────────────────────────────────────────────────────────────


def wslpath_w(p: Path) -> str:
    """Translate a Linux path to its Windows form for frida-server.exe.

    Pass-through when the input already looks Windows-style (drive letter
    or UNC) — `wslpath -w` SILENTLY CORRUPTS those by stripping backslashes
    (e.g. `C:\\GOG Games\\Patrician 3` becomes `CGOG GamesPatrician 3`),
    then frida.spawn fails with NotSupportedError 0x10b (ERROR_DIRECTORY)
    that takes a while to debug. Detect and skip.
    """
    s = str(p)
    if len(s) >= 2 and s[1] == ":":           # drive letter like C:\
        return s
    if s.startswith("\\\\"):                  # UNC like \\wsl.localhost\...
        return s
    r = subprocess.run(
        ["wslpath", "-w", str(p)],
        capture_output=True, text=True, check=True,
    )
    return r.stdout.strip()


def _frida_ping(remote: str, timeout_s: float = 1.0) -> bool:
    """Real Frida-transport probe — connects to `remote` as a Frida client
    and asks for system parameters.  Returns True only if a frida-server
    actually answers (TCP bind alone is NOT enough — port could be held by
    any other process listening on 27042).  False on any Frida-side error
    or timeout.

    `query_system_parameters` is the lightest-weight RPC that proves the
    other end speaks frida-server's wire protocol (it's what
    `enumerate_processes` does internally as part of attach, but cheaper).
    """
    dm = frida.get_device_manager()
    device = None
    try:
        try:
            device = dm.add_remote_device(remote)
        except frida.InvalidArgumentError:
            # add_remote_device throws if the same id was added before; the
            # already-registered device is then accessible via get_device.
            device = dm.get_device(remote, timeout=timeout_s)
        device.query_system_parameters()
        return True
    except (frida.ServerNotRunningError,
            frida.TransportError,
            frida.InvalidArgumentError,
            frida.InvalidOperationError,
            frida.TimedOutError,
            OSError):
        return False
    finally:
        # Remove the transient device so subsequent retries (or the real
        # add_remote_device in _run_capture_impl) get a fresh registration.
        if device is not None:
            try:
                dm.remove_remote_device(remote)
            except (frida.InvalidArgumentError, frida.InvalidOperationError):
                pass


def ensure_frida_server(remote: str, exe_wsl_path: Path,
                       startup_timeout_s: float = 15.0) -> bool:
    """Ensure frida-server.exe is reachable at `remote`. If not, spawn it via
    `Start-Process -Verb runAs` on the Windows side (UAC will prompt) and
    poll until the port answers. Returns True if reachable.

    Idempotent: if already up, returns True immediately. Same elevation
    flow openrecet uses — and the same frida-server.exe instance can serve
    both projects.

    Uses a real Frida-transport ping (`_frida_ping`) rather than a raw
    `connect()` so a TCP-bound but non-Frida listener (e.g. an unrelated
    service that grabbed 27042) doesn't get mistaken for a healthy server.
    """
    host, _, port_s = remote.partition(":")
    port = int(port_s or "27042")
    if _frida_ping(remote, timeout_s=1.0):
        return True

    if not exe_wsl_path.exists():
        print(f"[ensure_frida_server] {exe_wsl_path} not found; cannot auto-start. "
              f"Override with $OPENMARE_FRIDA_SERVER_EXE or start manually.",
              file=sys.stderr)
        return False

    win_exe = subprocess.run(
        ["wslpath", "-w", str(exe_wsl_path)],
        capture_output=True, text=True, check=True).stdout.strip()
    print(f"[ensure_frida_server] launching elevated: {win_exe} "
          f"(approve the UAC prompt)", file=sys.stderr)

    ps_cmd = (
        f"Start-Process -Verb runAs -WindowStyle Normal "
        f"-FilePath '{win_exe}' "
        f"-ArgumentList '-l','0.0.0.0:{port}'")
    subprocess.run(
        ["powershell.exe", "-NoProfile", "-Command", ps_cmd],
        check=False)

    deadline = time.monotonic() + startup_timeout_s
    while time.monotonic() < deadline:
        if _frida_ping(remote, timeout_s=0.5):
            print(f"[ensure_frida_server] up on {remote}", file=sys.stderr)
            return True
        time.sleep(0.5)
    print(f"[ensure_frida_server] timed out waiting for {remote}",
          file=sys.stderr)
    return False


def _snapshot_grabs(grabs_dir: Path) -> dict[Path, float]:
    """Snapshot {path: mtime} of the BMPs already in <gamedir>/grabs/ before
    a run starts. A file is "ours" after the run if its name is new OR its
    mtime advanced — the engine resets its grab counter to Grab_0000 every
    run and REUSES filenames, so a name-only diff silently misses any grab
    whose name already existed (overwritten in place). Tracking mtime catches
    those overwrites."""
    if not grabs_dir.exists():
        return {}
    snap: dict[Path, float] = {}
    for p in grabs_dir.iterdir():
        if p.is_file():
            try:
                snap[p.resolve()] = p.stat().st_mtime
            except OSError:
                pass
    return snap


def _grab_sort_key(p: Path):
    """Order detected grabs by the engine's numeric filename suffix
    (Grab_0000, Grab_0001, …) — the engine increments this once per grab, so
    it matches capture/trigger order exactly. mtime order is unreliable: the
    /mnt/c (9p/drvfs) mount's coarse mtime resolution can't separate grabs
    written within the same second under --turbo. Falls back to the name."""
    digits = "".join(c for c in p.stem if c.isdigit())
    return (int(digits) if digits else 1 << 30, p.name)


def _sweep_grabs(
    grabs_dir: Path,
    frames_dir: Path,
    pre_snapshot: dict[Path, float],
    triggers: list[dict[str, int]],
    f_log,
) -> list[int]:
    """Move BMPs the engine wrote during the run from <gamedir>/grabs/ into
    frames_dir, renaming them to frame_<requested_frame:05d>.bmp by pairing
    with `triggers` in mtime order. Returns the list of requested_frame
    values for which a BMP was successfully matched.

    Pairing rule: the engine names grabs Grab_NNNN with a counter bumped once
    per grab, so sorting the detected files by that numeric suffix
    (_grab_sort_key) reproduces capture/trigger order exactly — matching the
    agent's in-order trigger fires 1:1. (We don't pair by mtime: see
    _grab_sort_key.) If the counts don't match we still rename what we can
    and warn.
    """
    if not grabs_dir.exists():
        if triggers:
            f_log.write(f"[grabs] expected {len(triggers)} BMPs but "
                        f"{grabs_dir} does not exist; engine never wrote\n")
        return []
    # "New" = a name we hadn't seen, OR a name whose mtime advanced (the
    # engine overwrote a reused Grab_NNNN from a prior run).
    new_paths = []
    for p in grabs_dir.iterdir():
        if not p.is_file():
            continue
        rp = p.resolve()
        try:
            mt = p.stat().st_mtime
        except OSError:
            continue
        prev = pre_snapshot.get(rp)
        if prev is None or mt > prev:
            new_paths.append(rp)
    new_paths.sort(key=_grab_sort_key)
    if not new_paths and not triggers:
        return []

    f_log.write(f"[grabs] sweep: {len(new_paths)} new file(s) in {grabs_dir}, "
                f"{len(triggers)} trigger fire(s) recorded\n")
    if len(new_paths) != len(triggers):
        f_log.write(
            f"[grabs] WARNING: count mismatch — pairing {min(len(new_paths), len(triggers))} "
            f"in order, leaving the rest in place\n")

    matched: list[int] = []
    for trig, src in zip(triggers, new_paths):
        rf = int(trig["requested_frame"])
        ext = src.suffix.lower() or ".bmp"
        # Preserve the engine's extension (BMP today; format TBD per the
        # sgl-renderer.md open question — could be TGA/PCX on some configs).
        # Anchor-relative captures carry a label (e.g. "INGAME", "SUBSCREEN+5")
        # → anchor_<label>.bmp, which is stable across runs (the whole point of
        # capturing relative to an anchor); absolute frames → frame_<NNNNN>.bmp.
        label = trig.get("label")
        if label:
            dst = frames_dir / f"anchor_{label}{ext}"
        else:
            dst = frames_dir / f"frame_{rf:05d}{ext}"
        try:
            # shutil.move handles cross-device moves (copy + unlink). The
            # engine's grabs/ lives under /mnt/c/... (9p Windows mount)
            # while frames_dir is under /opt/src/... (ext4 native); a
            # naive Path.replace fails with EXDEV.
            shutil.move(str(src), str(dst))
            matched.append(rf)
            f_log.write(f"[grabs] {src.name} → {dst.name} "
                        f"(requested={rf} actual={trig['actual_frame']})\n")
        except OSError as e:
            f_log.write(f"[grabs] failed to move {src} → {dst}: {e}\n")
    return matched


def write_bmp_topdown_bgra(path: Path, w: int, h: int, pixels: bytes) -> None:
    """Same on-disk layout openrecet uses, so the same scenario-test diff
    path can eat both projects' BMPs unmodified.

    32-bit top-down BMP: BITMAPFILEHEADER (14) + BITMAPINFOHEADER (40) +
    BGRA pixels (w*4 bytes per row, no padding, h rows). Negative biHeight
    ⇒ top-down.
    """
    row_bytes = w * 4
    img_size  = row_bytes * h
    file_size = 14 + 40 + img_size

    fhdr = struct.pack("<2sIHHI", b"BM", file_size, 0, 0, 54)
    ihdr = struct.pack(
        "<IiiHHIIiiII",
        40, w, -h, 1, 32, 0, img_size, 0, 0, 0, 0,
    )
    with path.open("wb") as f:
        f.write(fhdr); f.write(ihdr); f.write(pixels)


# ─── capture session ──────────────────────────────────────────────────────


@dataclass
class CaptureConfig:
    capture_frames: list[int] = field(default_factory=list)
    max_frames:     int = 600
    duration_ms:    int = 30_000
    remote:         str = DEFAULT_REMOTE
    exe:            Path = RETAIL_EXE
    cwd:            Path = ASSET_CWD
    auto_start_server: bool = True
    server_exe:        Path = DEFAULT_FRIDA_SERVER_EXE
    input_trace_path:  Path | None = None
    force_input:       bool = False
    # True → PostMessageA (queued, async, but Windows recomputes WM_MOUSE_*
    #        lParam at GetMessage time so click coords get mangled).
    # False (default) → SendMessageA (synchronous, calls WindowProc on our
    #        thread, preserves lparam verbatim).
    force_input_async: bool = False
    # True (default) → replay mouse by writing the engine's logical cursor
    #   globals (var_mouse_x/y) directly; clicks dispatch via SendMessage but
    #   read those globals. Never moves the OS cursor, so a replay can run
    #   while you do other things. False → legacy pure-message path.
    input_via_globals: bool = True
    # Drop the user's real mouse/keyboard from the engine's pump during
    # replay so it can't perturb a hidden-window test. None ⇒ auto (on when
    # hide_window and replaying). Injected clicks switch to SendMessage in
    # this mode so they bypass the filtered queue.
    suppress_real_input: bool | None = None
    # Call tracer (parity diff). When call_trace is on, the agent hooks every
    # Ghidra VA in call_trace_vas and writes per-frame {va,ret_va,frame} to
    # call_trace.jsonl. call_trace_frames bounds emit to those frames.
    call_trace:       bool = False
    call_trace_vas:   list[int] = field(default_factory=list)
    call_trace_frames: list[int] = field(default_factory=list)
    # Resolve the active screen's input vtable live via the FUN_004b9320
    # forwarder; logs the per-screen LButtonDown/move handler VAs to agent.log.
    screen_input_probe: bool = False
    # arc_* file-load trace: hook Archiver.dll (arc_CreateFile/Read/ReleaseFile)
    # and emit per-file {arc_open, arc_close} with the EXE-side open-site
    # backtrace (Ghidra VAs) + total bytes read, to arc_trace.jsonl. Locates the
    # binary save/scenario world deserializer (M2). See findings/save-load.md.
    arc_file_trace:   bool = False
    # sim-object placement write-trace (M3): hook the scrollmap placement
    # primitives FUN_005934e0 (per-cell stamp) + FUN_00559810 (per-object
    # footprint) and emit each call's args + EXE-side backtrace (Ghidra VAs) to
    # sim_write_trace.jsonl, plus an INGAME-time de-duped creator-chain summary.
    # Locates the new-game world-build that populates +0xc310/+0x3fc (the
    # buildings/wall/warehouses). See findings/ingame-sim-objects.md.
    sim_write_trace:  bool = False
    # M3 first-pixels: at the first settled INGAME frame, trace the sim-object
    # render pass (leaf blit FUN_00559470) fully expanded into individual
    # building-sprite blits → sim_obj_leaf.jsonl. Each line carries the resolved
    # frame record + final blit rect + texture path + plc orient/subframe — the
    # ground-truth snapshot that drives the port's blit_anim. See
    # findings/ingame-sim-objects.md §"Port plan".
    sim_obj_trace:    bool = False
    # State watches: [{name, va, type}] read every frame, emitted on change to
    # watch.jsonl. The ground-truth state probe (--watch NAME=0xVA:type).
    watches:          list[dict] = field(default_factory=list)
    # Memory-dump oracle: [{addr, len, frame}] — read LEN bytes at ADDR at
    # FRAME, write memdump_<frame>_<addr>.bin (--mem-dump ADDR:LEN@FRAME).
    mem_dumps:        list[dict] = field(default_factory=list)
    # M3 tick-diff determinism dumper: Ghidra VAs of case-0 daily callees to
    # hook (--tick-diff-va); on the tick_diff_nth-th firing, dump the
    # GAME_WORLD econ+tracker state at onEnter/onLeave to tickdiff/*.bin.
    tick_diff_vas:    list[int] = field(default_factory=list)
    tick_diff_nth:    int = 1
    # only count firings AT a week boundary (live tick % 1792 == 0), so the
    # capture reliably targets is_new_week=1 regardless of turbo tick pacing.
    tick_diff_week:   bool = False
    # Anchor emission: emit screen-state transitions to anchors.jsonl
    # (MAIN_MENU/SUBSCREEN/INGAME). The port↔retail alignment pin.
    anchor_trace:     bool = False
    # Anchor-relative capture: [{name, offset}] — grab a BMP at the frame the
    # named anchor is entered (+ offset frames). Robust to the frame-count
    # non-determinism absolute capture_frames suffers; named anchor_<label>.bmp.
    capture_at_anchor: list[dict] = field(default_factory=list)
    hide_window:      bool = False
    keep_window_style: bool = False
    turbo:            bool = False
    turbo_step_ms:    int  = 17
    silent_audio:     bool = False
    force_windowed:   bool = False
    record_input:     bool = False
    sgl_trace:        bool = False
    sgl_trace_until_frame: int = 30
    d3d9_trace:       bool = False
    d3d9_trace_until_frame: int = 30
    ddraw_trace:      bool = False
    ddraw_trace_until_frame: int = 30
    sgl_init_trace:   bool = False
    # M2 minimap hunt: hook the panel-composing SGL thunks (DrawBitmapRect /
    # StretchBitmapRect / FillSolidRect / SetRenderSource / SetRenderDest) and
    # log every blit/fill landing in the right panel (or into an offscreen RT)
    # while in-game → minimap_blit.jsonl. Each event's `ret` is the EXE
    # function issuing the blit (the widget draw routine).
    minimap_trace:    bool = False
    # Trace-window override for --minimap-trace: start logging at this engine
    # frame regardless of game_mode (catches the town-load minimap-base build,
    # which runs a few frames before the mode flips to in-game). 0 = off
    # (in-game gate only).
    minimap_from_frame: int = 0
    # --minimap-watch: arm a hardware write-watchpoint on the live minimap
    # widget's +0x94 (display-surface slot) right after the placeholder build,
    # to catch the function that swaps in the real green live-terrain surface.
    # Implies minimap_trace (shares the build-hook install path).
    minimap_watch: bool = False
    # M2 top-bar text: hook the sgl_DrawText thunk (+ SetFont /
    # SetConstantColor / SetTextMode / SetRenderDest state setters) and log
    # every in-game text draw → text_trace.jsonl. Each event carries
    # (x, y, str, font slot, color, mode, dest) + `ret` = the EXE text-layout
    # routine issuing the draw.
    text_trace:       bool = False
    # --animbtn-trace: one event per CAnimButton PlayAnim/SetStaticFrame
    # call (this, col, total_ms, start, repeat, force, vclock, issuing ret)
    # → animbtn_trace.jsonl.  Recovers widget anim periods/phases (the
    # period is total_ms/(framecount·repeat), derived in PlayAnim).
    animbtn_trace:    bool = False
    # --water-bake-trace (M3 water teal): hook the SGL texture-load exports
    # for any filename matching /wasser/i and dump its surface struct
    # (w,h,bpp,flags + the first 64 palette entries off +0x1c) the instant
    # it loads, plus the SetRenderSource/SetConstantColor state at the first
    # blits that bind it → water_bake_trace.jsonl. Pins findings/
    # water-desaturation.md's open: gray-loaded+runtime-tinted vs a teal
    # variant, and if tinted, the exact constant-color operand.
    water_bake_trace: bool = False
    # Trace-window override for --text-trace, like minimap_from_frame:
    # start logging at this engine frame regardless of game_mode.
    # -1 = unset (INGAME-gated); 0 = from the very first frame.
    text_from_frame:  int = -1
    # Override the blit-trace's dst-x filter (default 980 = right panel
    # only). 0 logs every on-screen blit — for hunting widgets that live
    # outside the right panel (e.g. the top-bar einwohner/kontor icons).
    minimap_panel_x:  int = 980
    force_resolution: tuple[int, int] | None = None
    # Fixed CRT-rand seed: pin the engine's srand(timeGetTime()) to this value
    # so the in-game scene (harbor ships / fog / water) replays identically
    # run-to-run. None = leave the engine non-deterministic. The determinism
    # lever for bit-exact captures past the menu (anchor INGAME).
    rng_seed:         int | None = None
    # Release the GOG wrapper's host-cursor confinement (ddraw.dll/MFC call
    # ClipCursor(&windowRect) which traps the OS cursor against the hidden
    # window's edge until a desktop switch). Default ON; the harness never
    # wants the engine clipping the host cursor.
    release_cursor_clip: bool = True
    # Reliable, movable titled window at a chosen client size + screen
    # position (w, h, x, y). Overrides the wrapper's borderless desktop
    # takeover + does the force-windowed flip. Content fills the window
    # undistorted only at desktop aspect (the wrapper presents 4:3 fullscreen
    # geometry); use --capture-frames for pixel-exact frames. None = leave the
    # wrapper's window alone.
    window_rect: tuple[int, int, int, int] | None = None
    # Engine accepts /nointro (skip Intro_*.bik / Trailer.bik playback via
    # binkplay.exe) and /lowintro (play the shortest intro only). The
    # harness always wants /nointro — Bink intros run in a separate process
    # so our in-process hooks don't see them, they take ~12-20 s of wall
    # time, and they hold a fullscreen window we can't hide. See strings
    # output on Patrician3.exe.
    exe_args: list[str] = field(default_factory=lambda: ["/nointro"])


@dataclass
class CaptureResult:
    exit_code:        int = 0
    elapsed_ms:       int = 0
    captured_frames:  list[int] = field(default_factory=list)
    last_engine_frame: int = -1
    engine_shutdown_frame: int = -1   # ≥0 ⇒ engine self-quit (WM_QUIT) at this frame
    detached_reason: str = ""         # non-empty ⇒ Frida detached (e.g. process exit)


def _run_capture_impl(cfg: CaptureConfig, run_dir: Path) -> CaptureResult:
    frames_dir   = run_dir / "frames"
    frames_dir.mkdir(parents=True, exist_ok=True)
    audio_jsonl  = run_dir / "audio.jsonl"
    trace_jsonl  = run_dir / "trace.jsonl"
    input_jsonl  = run_dir / "input.jsonl"
    sgl_jsonl    = run_dir / "sgl_trace.jsonl"
    d3d9_jsonl   = run_dir / "d3d9_trace.jsonl"
    ddraw_jsonl  = run_dir / "ddraw_trace.jsonl"
    calltrace_jsonl = run_dir / "call_trace.jsonl"
    arctrace_jsonl = run_dir / "arc_trace.jsonl"
    simwrite_jsonl = run_dir / "sim_write_trace.jsonl"
    simleaf_jsonl = run_dir / "sim_obj_leaf.jsonl"
    watch_jsonl  = run_dir / "watch.jsonl"
    anchor_jsonl = run_dir / "anchors.jsonl"
    minimap_jsonl = run_dir / "minimap_blit.jsonl"
    text_jsonl   = run_dir / "text_trace.jsonl"
    animbtn_jsonl = run_dir / "animbtn_trace.jsonl"
    water_jsonl  = run_dir / "water_bake_trace.jsonl"
    agent_log    = run_dir / "agent.log"

    f_audio = audio_jsonl.open("w", buffering=1)
    f_trace = trace_jsonl.open("w", buffering=1)
    f_input = input_jsonl.open("w", buffering=1)
    f_sgl   = sgl_jsonl  .open("w", buffering=1)
    f_d3d9  = d3d9_jsonl .open("w", buffering=1)
    f_ddraw = ddraw_jsonl.open("w", buffering=1)
    f_ct    = calltrace_jsonl.open("w", buffering=1)
    f_arc   = arctrace_jsonl.open("w", buffering=1)
    f_simwrite = simwrite_jsonl.open("w", buffering=1)
    f_simleaf = simleaf_jsonl.open("w", buffering=1)
    f_watch = watch_jsonl.open("w", buffering=1)
    f_anchor = anchor_jsonl.open("w", buffering=1)
    f_minimap = minimap_jsonl.open("w", buffering=1)
    f_text  = text_jsonl .open("w", buffering=1)
    f_animbtn = animbtn_jsonl.open("w", buffering=1)
    f_water = water_jsonl.open("w", buffering=1)
    f_log   = agent_log  .open("w", buffering=1)

    captured: list[int] = []
    last_mask: int | None = None
    last_engine_frame = -1
    engine_shutdown_frame = -1   # set when the engine self-quits (WM_QUIT)
    target_detached_reason = ""  # set if Frida detaches (e.g. process exit)
    input_event_count = 0
    # Trigger bookkeeping for screenshot fires. Each entry is the agent's
    # (requested_frame, actual_frame, seq, t_ms) tuple in fire order. We
    # use it to pair up new BMPs swept from <gamedir>/grabs/ — the engine's
    # internal filename pattern is unknown ahead of time, so we match by
    # mtime order against this list (the agent fires in-order at engine
    # main-loop time, and the engine writes synchronously on the same
    # thread inside fn_end_of_frame).
    screenshot_triggers: list[dict[str, int]] = []
    done = threading.Event()

    def on_message(message: dict[str, Any], data: bytes | None):
        nonlocal last_mask, last_engine_frame, input_event_count
        nonlocal engine_shutdown_frame

        if message.get("type") == "error":
            f_log.write(f"[frida-error] {message.get('description','')} "
                        f"@ {message.get('fileName','')}:{message.get('lineNumber','')}\n")
            f_log.write(f"  stack: {message.get('stack','')}\n")
            return

        if message.get("type") != "send":
            return

        p = message.get("payload") or {}
        kind = p.get("kind")

        if kind == "log":
            f_log.write(f"[agent] {p.get('msg','')}\n")
            return
        if kind == "error":
            f_log.write(f"[agent-error] {p.get('where','?')}: {p.get('msg','')}\n")
            return
        if kind == "ready":
            f_log.write(
                f"[ready] base={p.get('base')} module={p.get('module')} "
                f"frida={p.get('fridaVersion')} hide={p.get('hide_window')} "
                f"turbo={p.get('turbo')} silent={p.get('silent_audio')} "
                f"fwin={p.get('force_windowed')} "
                f"rec_in={p.get('record_input')} "
                f"force_in={p.get('force_input')} ({p.get('trace_entries')} entries) "
                f"shot_frames={p.get('screenshot_frames', 0)} "
                f"unclip={p.get('release_cursor_clip')} "
                f"win_rect={p.get('window_rect')}\n")
            return
        if kind == "hwnd_owned":
            f_log.write(f"[hwnd] {p.get('hwnd')} via {p.get('source')}\n")
            return
        if kind == "hwnd_owned_detail":
            f_log.write(f"[hwnd+] {p.get('hwnd')} via {p.get('api')} "
                        f"cls={p.get('cls')!r} title={p.get('title')!r}\n")
            return
        if kind == "input_forced":
            # PostMessage'd a recorded WM_* into the game-main HWND. `ok`
            # is the PostMessageA BOOL return (non-zero = queued). The
            # frame mismatch (requested vs actual) is useful for debugging
            # replay drift but should normally be small/zero.
            f_log.write(
                f"[forced] seq={p.get('seq')} "
                f"requested={p.get('requested_frame')} "
                f"actual={p.get('actual_frame')} "
                f"msg={p.get('msg_name') or hex(int(p.get('msg', 0)))} "
                f"wparam=0x{int(p.get('wparam', 0)) & 0xffffffff:08x} "
                f"lparam=0x{int(p.get('lparam', 0)) & 0xffffffff:08x} "
                f"target={p.get('target_hwnd')}({p.get('target_src')}) "
                f"via={p.get('api')} "
                f"ok={p.get('ok')} err={p.get('last_error')}\n")
            return
        if kind == "hide_force":
            f_log.write(f"[hide] {p.get('api')} hwnd={p.get('hwnd')} "
                        f"original=0x{int(p.get('original', 0)) & 0xffffffff:08x}\n")
            return
        if kind == "cursor_clip_release":
            # Root-cause evidence: who clipped the host cursor to what rect
            # (released to NULL). A handful are logged then the agent goes quiet.
            f_log.write(
                f"[cursor-clip] released "
                f"rect=({p.get('left')},{p.get('top')},{p.get('right')},{p.get('bottom')}) "
                f"caller={p.get('caller')}\n")
            return
        if kind == "messagebox_intercepted":
            # Loud, unmistakable banner — mirrors src/dev_hooks.c's
            # output so the same eye-catching token appears whether
            # the modal was in our drop-in or in retail.
            banner = (
                "\n"
                "================================================================================\n"
                f"[!!! REDIRECTED MESSAGEBOX !!!] {p.get('api')} — auto-returning IDOK\n"
                f"  hwnd:    {p.get('hwnd')}\n"
                f"  caption: {p.get('caption')!r}\n"
                f"  body:    {p.get('body')!r}\n"
                f"  type:    0x{int(p.get('type', 0)):x}\n"
                "================================================================================\n"
                "\n")
            # Both the per-run log AND stderr — the agent run is often
            # tail -f'd from a shell session and we want the banner to
            # surface in either place.
            f_log.write(banner)
            f_log.flush()
            print(banner, file=sys.stderr, flush=True)
            return
        if kind == "msg":
            f_log.write(f"[pump] {p.get('api')} count={p.get('count')} "
                        f"t_ms={p.get('t_ms')} frame={p.get('frame')}\n")
            return
        if kind == "odbg":
            # Target-side log_line() goes through OutputDebugStringA
            # (stderr is dropped under Frida spawn). Forward verbatim
            # so the drop-in's own logs land in agent.log.
            f_log.write(f"[odbg] t_ms={p.get('t_ms')} {p.get('msg')}\n")
            return
        if kind == "frame":
            # Reserved for the eventual DDraw-hook BGRA-payload path.
            # Current screenshot mechanism is the engine's built-in
            # sgl_GrabScreen, swept from <gamedir>/grabs/ post-run.
            frame = int(p["frame"])
            w     = int(p["w"])
            h     = int(p["h"])
            if data is None or len(data) != w * h * 4:
                f_log.write(f"[frame] frame={frame} BAD payload "
                            f"(w={w} h={h} got={len(data) if data else 0} "
                            f"expect={w*h*4})\n")
                return
            bmp_path = frames_dir / f"frame_{frame:05d}.bmp"
            write_bmp_topdown_bgra(bmp_path, w, h, data)
            captured.append(frame)
            last_engine_frame = max(last_engine_frame, frame)
            f_log.write(f"[frame] {bmp_path.name} {w}x{h}\n")
            return
        if kind == "capture_at_anchor_armed":
            # The agent saw the named anchor entered and armed an absolute
            # screenshot at (entry_frame + offset). Informational; the BMP
            # itself arrives later as a labelled screenshot_triggered.
            f_log.write(
                f"[shot] capture-at-anchor armed: {p.get('label')} → "
                f"target f={p.get('target_frame')} "
                f"(anchor {p.get('anchor')} @ f={p.get('frame')})\n")
            return
        if kind == "screenshot_triggered":
            # Agent poked the engine's screenshot trigger bytes on the
            # current end_of_frame entry. The BMP itself lands under
            # <gamedir>/grabs/ via the engine's own sgl_GrabScreen call;
            # the post-run sweep below moves it into frames_dir.
            screenshot_triggers.append({
                "seq":             int(p.get("seq", 0)),
                "requested_frame": int(p.get("requested_frame", -1)),
                "actual_frame":    int(p.get("actual_frame", -1)),
                # Non-null for anchor-relative captures (--capture-at-anchor);
                # drives the BMP filename in the post-run sweep.
                "label":           p.get("label"),
                "remaining":       int(p.get("remaining", -1)),
                "t_ms":            int(p.get("t_ms", 0)),
            })
            last_engine_frame = max(last_engine_frame,
                                    int(p.get("actual_frame", -1)))
            _lbl = p.get("label")
            f_log.write(
                f"[shot] seq={p.get('seq')} requested={p.get('requested_frame')} "
                f"actual={p.get('actual_frame')} "
                f"{('label=' + str(_lbl) + ' ') if _lbl else ''}"
                f"remaining={p.get('remaining')} "
                f"t_ms={p.get('t_ms')}\n")
            return
        if kind == "ail_event":
            f_audio.write(json.dumps({
                "t_ms":  int(p.get("t_ms", 0)),
                "kind":  p.get("subkind", "ail"),
                "frame": int(p.get("frame", -1)),
                "name":  p.get("name", ""),
                "extra": p.get("extra", {}),
            }) + "\n")
            return
        if kind == "input_event":
            # Lossless WM_* dump — every keyboard / mouse / wheel event the
            # engine consumed via DispatchMessage*. The fields are written as
            # JSON-friendly integers; the analyser (tools/analyze/input_summary.py)
            # is responsible for any digesting (presses-only, mouse-at-press,
            # coalesced moves, …).
            f_input.write(json.dumps({
                "seq":      int(p.get("seq", 0)),
                "frame":    int(p.get("frame", -1)),
                "t_ms":     int(p.get("t_ms", 0)),
                "v_ms":     int(p.get("v_ms", 0)),
                "api":      p.get("api", ""),
                "hwnd":     int(p.get("hwnd", 0)),
                "msg":      int(p.get("msg", 0)),
                "msg_name": p.get("msg_name", ""),
                "wparam":   int(p.get("wparam", 0)),
                "lparam":   int(p.get("lparam", 0)),
                "msg_time": int(p.get("msg_time", 0)),
                "pt_x":     int(p.get("pt_x", 0)),
                "pt_y":     int(p.get("pt_y", 0)),
            }) + "\n")
            input_event_count += 1
            return
        if kind == "input_state":
            frame = int(p["frame"])
            mask  = int(p["buttons"])
            last_engine_frame = max(last_engine_frame, frame)
            if mask != last_mask:
                f_trace.write(json.dumps({
                    "frame":   frame,
                    "buttons": f"0x{mask:04x}",
                }) + "\n")
                last_mask = mask
            return
        if kind == "max_frames_reached":
            f_log.write(f"[max_frames] engine frame={p.get('frame')}\n")
            done.set()
            return
        if kind == "engine_shutdown":
            engine_shutdown_frame = int(p.get("frame", -1))
            f_log.write(f"[engine_shutdown] engine quit at frame="
                        f"{engine_shutdown_frame} (WM_QUIT seen)\n")
            done.set()
            return
        if kind == "call_trace_batch":
            for ev in p.get("events", []):
                f_ct.write(json.dumps(
                    {"va": ev.get("va"), "ret_va": ev.get("ret_va"),
                     "frame": ev.get("frame")}) + "\n")
            return
        if kind in ("arc_open", "arc_close"):
            # One JSONL line per CArcFile open/close. arc_close carries the
            # total bytes + Read count and the open-site backtrace (Ghidra VAs)
            # — the deserializer that read the file. See findings/save-load.md.
            f_arc.write(json.dumps(p) + "\n")
            return
        if kind in ("sim_write", "sim_write_summary"):
            # M3 placement write-trace: one line per FUN_005934e0/FUN_00559810
            # call (args + EXE backtrace), then a de-duped creator-chain summary
            # at INGAME. See findings/ingame-sim-objects.md.
            f_simwrite.write(json.dumps(p) + "\n")
            return
        if kind in ("simleaf", "simleaf_summary"):
            # M3 first-pixels (--sim-obj-trace): one line per sim-object leaf
            # blit at the first INGAME frame (frame record + blit rect + texture
            # + plc orient/subframe), then a count summary. The ground-truth
            # snapshot for the port's building render.
            f_simleaf.write(json.dumps(p) + "\n")
            return
        if kind == "c30c_grid":
            # M3 faithful building overlay (pm63): the full live c30c (layer-1)
            # grid as raw bytes. The runtime world-build ADDS the building/dock/
            # structure tiles to this grid; the diff vs the .town file's layer-1
            # is the building set, which renders through the SAME object pass the
            # port's draw_objects mirrors. Distilled by distill_c30c_overlay.py.
            if data:
                (run_dir / "c30c_grid.bin").write_bytes(data)
                f_log.write(f"[c30c] live grid {p.get('grid_w')}x"
                            f"{p.get('grid_h')} -> c30c_grid.bin "
                            f"({len(data)} bytes)\n")
                f_log.flush()
            return
        if kind == "c308_grid":
            # M3 faithful terrain co-registration (pm68): the full live c308
            # (layer-0 TERRAIN) grid as raw bytes. The diff vs the .town file's
            # layer-0 is the runtime terrain delta (if any); needed so the port's
            # draw_layer co-registers with the captured shadows/objects.
            if data:
                (run_dir / "c308_grid.bin").write_bytes(data)
                f_log.write(f"[c308] live grid {p.get('grid_w')}x"
                            f"{p.get('grid_h')} -> c308_grid.bin "
                            f"({len(data)} bytes)\n")
                f_log.flush()
            return
        if kind == "sgl_trace_ready":
            # EXE-thunk-side install: `installed` is the number of
            # Interceptor.attach calls landed on `jmp [slot]` thunks in
            # Patrician3.exe's .text.  `thunk_slots` is how many distinct
            # SGL slots had at least one thunk found (usually 1 per slot;
            # the engine doesn't emit duplicate thunks).  `thunkless` =
            # SGL-table slots that have no `ff 25 <slot>` stub in the
            # EXE (no caller uses the indirect-jump form — these slots
            # are either dead exports or called via some other dispatch
            # we don't yet cover).
            f_log.write(f"[sgl_trace] {p.get('installed')} thunk(s) "
                        f"attached covering "
                        f"{p.get('thunk_slots')}/180 slots "
                        f"(thunkless={p.get('thunkless')}, "
                        f"null={p.get('null_slots')}, "
                        f"until_frame={p.get('until_frame')})\n")
            return
        if kind == "sgl_call":
            # One event per sgl_* call (via the EXE-side thunk hook).
            # Volume is high (potentially hundreds per main-loop iteration
            # after boot); the agent auto-stops once g_manual_frame_counter
            # exceeds the configured until_frame.  Stream directly into
            # sgl_trace.jsonl; agent.log gets only the install summary
            # so it stays readable.  `thunk_va` = EXE address of the
            # `jmp [slot]` stub we hooked; `slot_va` = .data slot the
            # thunk jumps through; `fn_addr` = current DLL function the
            # slot points at (read per-call so re-binds would surface).
            f_sgl.write(json.dumps({
                "name":     p.get("name", ""),
                "slot_va":  p.get("slot_va", ""),
                "thunk_va": p.get("thunk_va", ""),
                "fn_addr":  p.get("fn_addr", ""),
                "args":     p.get("args", []),
                "frame":    int(p.get("frame", -1)),
                "t_ms":     int(p.get("t_ms", 0)),
                "thread":   int(p.get("thread", 0)),
                "retaddr":  p.get("retaddr", ""),
            }) + "\n")
            return
        if kind == "d3d9_trace_ready":
            # Two-mode install: 'patched' once we've walked the vtable
            # and hooked Present/EndScene; 'pending' if d3d9.dll wasn't
            # loaded yet and we're waiting on LoadLibrary*.
            mode = p.get("mode", "?")
            if mode == "patched":
                f_log.write(f"[d3d9_trace] device vtable patched: "
                            f"present={p.get('present_addr')} "
                            f"endscene={p.get('endscene_addr')} "
                            f"attached={p.get('attached')}/2 "
                            f"until_frame={p.get('until_frame')}\n")
            else:
                f_log.write(f"[d3d9_trace] waiting for d3d9.dll to load "
                            f"(until_frame={p.get('until_frame')})\n")
            return
        if kind == "d3d9_call":
            # IDirect3DDevice9::Present or ::EndScene fired. If these
            # land per-frame while sgl_trace is silent, hypothesis #1
            # (wrapper bypasses SGL for per-frame render) is confirmed.
            f_d3d9.write(json.dumps({
                "method":    p.get("method", ""),
                "args":      p.get("args", []),
                "frame":     int(p.get("frame", -1)),
                "t_ms":      int(p.get("t_ms", 0)),
                "thread":    int(p.get("thread", 0)),
                "retaddr":   p.get("retaddr", ""),
                "backtrace": p.get("backtrace") or [],
            }) + "\n")
            return
        if kind == "ddraw_trace_ready":
            mode = p.get("mode", "?")
            if mode == "attached":
                exports = p.get("exports") or []
                attached = p.get("attached") or []
                f_log.write(
                    f"[ddraw_trace] attached {len(attached)} known-API "
                    f"export(s) on {p.get('path')} (base={p.get('base')} "
                    f"size={p.get('size')} total_exports={len(exports)} "
                    f"until_frame={p.get('until_frame')})\n")
                f_log.write(f"[ddraw_trace] hooked: {','.join(attached)}\n")
                # Full inventory goes into ddraw_trace.jsonl as a synthetic
                # first record so we can diff exports across runs without
                # re-running with verbose logging.
                f_ddraw.write(json.dumps({
                    "kind":     "inventory",
                    "path":     p.get("path"),
                    "base":     p.get("base"),
                    "size":     p.get("size"),
                    "exports":  exports,
                    "attached": attached,
                }) + "\n")
            else:
                f_log.write(f"[ddraw_trace] mode={mode} "
                            f"until_frame={p.get('until_frame')}\n")
            return
        if kind == "sgl_init_trace_ready":
            mode = p.get("mode", "?")
            if mode == "attached":
                f_log.write(
                    f"[sgl_init_trace] attached on {p.get('path')} "
                    f"(base={p.get('base')} flag@{p.get('flag_addr')} "
                    f"probe@{p.get('probe_addr')} "
                    f"init_hw@{p.get('init_hw_addr')})\n")
            else:
                f_log.write(f"[sgl_init_trace] mode={mode}\n")
            return
        if kind == "sgl_init_call":
            method = p.get("method", "")
            line = (f"[sgl_init] t={p.get('t_ms'):>5}ms thread={p.get('thread')} "
                    f"{method}")
            if "flag_value" in p:
                line += f" flag={p.get('flag_value')}"
            if "retval" in p:
                line += f" retval={p.get('retval')}"
            if "args" in p:
                line += f" args={p.get('args')}"
            if "hwnd_cls" in p and p.get("hwnd_cls"):
                line += f" cls={p.get('hwnd_cls')!r}"
            if "hwnd_title" in p and p.get("hwnd_title"):
                line += f" title={p.get('hwnd_title')!r}"
            if "width_height" in p:
                line += f" *width_height={p.get('width_height')}"
            if "retaddr" in p:
                line += f" retaddr={p.get('retaddr')}"
            f_log.write(line + "\n")
            # Pretty-print the back_buffer_probe and Blt_RC probe payloads
            # so the data is greppable from the agent log directly.
            for key in ("back_buffer_probe", "probe"):
                if key in p and isinstance(p.get(key), dict):
                    for k, v in p[key].items():
                        f_log.write(f"[sgl_init]     {key}.{k} = {v}\n")
            bt = p.get("backtrace")
            if bt:
                for frame in bt[:6]:
                    f_log.write(f"[sgl_init]   ↑ {frame}\n")
            return
        if kind == "ddraw_call":
            f_ddraw.write(json.dumps({
                "kind":      "call",
                "method":    p.get("method", ""),
                "args":      p.get("args", []),
                "frame":     int(p.get("frame", -1)),
                "t_ms":      int(p.get("t_ms", 0)),
                "thread":    int(p.get("thread", 0)),
                "retaddr":   p.get("retaddr", ""),
                "backtrace": p.get("backtrace") or [],
            }) + "\n")
            return
        if kind == "anchor":
            # Deterministic anchor stream (--anchor-trace): one line per
            # screen-state transition; the alignment pin for port↔retail.
            frame = int(p.get("frame", -1))
            name = str(p.get("anchor", "?"))
            f_anchor.write(json.dumps({
                "anchor": name, "frame": frame, "t_ms": int(p.get("t_ms", 0)),
            }) + "\n")
            f_log.write(f"[anchor] {name} @ f={frame}\n")
            return

        if kind == "blit":
            # M2 minimap hunt (--minimap-trace): one line per panel/offscreen
            # blit or fill while in-game. `ret` = the EXE function issuing it
            # (the widget draw routine); `src`/`src_dims` = the bound source
            # surface; `dest` = active render target (-1/-3/-4 screen, >0 RT).
            f_minimap.write(json.dumps(p) + "\n")
            return
        if kind == "text":
            # M2 top-bar text (--text-trace): one line per in-game DrawText
            # with the live render state. `ret` = the EXE text-layout routine.
            f_text.write(json.dumps(p) + "\n")
            return
        if kind == "animbtn":
            # --animbtn-trace: CAnimButton PlayAnim/SetStaticFrame calls.
            f_animbtn.write(json.dumps(p) + "\n")
            return
        if kind in ("water_tex_load", "water_load_name", "water_blit", "water_lock", "water_wide"):
            # --water-bake-trace: water-asset load dump (palette) + the
            # SetRenderSource/SetConstantColor state at the blits binding it.
            f_water.write(json.dumps(p) + "\n")
            if kind == "water_tex_load":
                f_log.write(f"[water] LOADED {p.get('name')} handle={p.get('handle')} "
                            f"{p.get('w')}x{p.get('h')} bpp={p.get('bpp')} "
                            f"pal[0:4]={p.get('pal', [])[:4]}\n")
            return
        if kind == "mmdisp":
            # Built minimap display surface bytes (post-build, pre-box/
            # markers), dumped one-shot at FUN_0059ceb0 onLeave. Raw blob +
            # dims → minimap_disp.bin / .json (pm47b .aim-transform probe).
            f_minimap.write(json.dumps(p) + "\n")
            if data is not None:
                (run_dir / "minimap_disp.bin").write_bytes(data)
                (run_dir / "minimap_disp.json").write_text(json.dumps(
                    {k: p.get(k) for k in ("w", "h", "pitch", "frame")}))
                line = (f"[minimap] DISPLAY surface dumped ({len(data)} B, "
                        f"{p.get('w')}x{p.get('h')} pitch={p.get('pitch')})")
            else:
                line = "[minimap] DISPLAY dump had no payload"
            f_log.write(line + "\n")
            print(line, flush=True)
            return
        if kind == "rdest":
            # SetRenderDest while the minimap trace is active — reveals any
            # offscreen-build excursion (dest flips to a positive RT index).
            f_minimap.write(json.dumps(p) + "\n")
            f_log.write(f"[minimap] SetRenderDest({p.get('dest')}) "
                        f"@ f={p.get('frame')} ret={p.get('ret')}\n")
            return
        if kind == "mmsrc":
            # Minimap source-bitmap producer (FUN_0058f1b0): the exact per-town
            # filename loaded into grid[+0xc32c] (the 272x155 source) + returned
            # surface handle. Pins asset-vs-rasterizer + the path to extract.
            f_minimap.write(json.dumps(p) + "\n")
            line = (f"[minimap] SOURCE load file={p.get('file')!r} "
                    f"flags={p.get('flags')} surf={p.get('surf')} "
                    f"@ f={p.get('frame')}")
            f_log.write(line + "\n")
            print(line, flush=True)
            return
        if kind == "mmlut":
            # Minimap recolor LUT (256 B at minimap widget +0xc4) + the
            # load-bearing widget fields, dumped one-shot from the build
            # FUN_0059ceb0. The LUT is runtime-built (not in the EXE image),
            # so the port bakes these bytes. Write the raw blob next to the
            # JSONL line for the port to consume.
            f_minimap.write(json.dumps(p) + "\n")
            if data is not None and len(data) == 256:
                lut_path = run_dir / "minimap_lut.bin"
                lut_path.write_bytes(data)
                line = (f"[minimap] LUT dumped ({len(data)} B) → {lut_path.name} "
                        f"fields={p.get('fields')}")
            else:
                line = (f"[minimap] LUT dump BAD payload "
                        f"(got={len(data) if data else 0}, expect 256)")
            f_log.write(line + "\n")
            print(line, flush=True)
            return

        if kind == "mmdispsurf":
            # The LIVE composite-source surface (minimap this+0x94) pixels, dumped
            # at draw time — resolves whether the displayed minimap is the build
            # placeholder (teal) or a refilled live render (green).
            f_minimap.write(json.dumps(p) + "\n")
            if data is not None:
                dp = run_dir / "minimap_dispsurf.bin"
                import struct as _s
                dp.write_bytes(_s.pack("<3i", int(p["w"]), int(p["h"]), int(p["pitch"])) + data)
                line = (f"[minimap] DISP surface dumped ({len(data)} B) → {dp.name} "
                        f"{p['w']}x{p['h']} pitch={p['pitch']} fields={p.get('fields')}")
            else:
                line = "[minimap] DISP surface: no payload"
            f_log.write(line + "\n"); print(line, flush=True)
            return

        if kind == "mmwork":
            # Full pre-LUT minimap working surface (BGRA, h*pitch bytes), dumped
            # from the build's LockTexture. Lets the port compare retail's work
            # surface + apply the LUT offline.
            f_minimap.write(json.dumps(p) + "\n")
            if data is not None:
                wp = run_dir / "minimap_work.bin"
                import struct as _struct
                hdr = _struct.pack("<3i", int(p["w"]), int(p["h"]), int(p["pitch"]))
                wp.write_bytes(hdr + data)
                line = (f"[minimap] WORK surface dumped ({len(data)} B) → {wp.name} "
                        f"{p['w']}x{p['h']} pitch={p['pitch']}")
            else:
                line = "[minimap] WORK dump: no payload"
            f_log.write(line + "\n")
            print(line, flush=True)
            return

        if kind == "mmkids":
            # Child views of the container that renders into the minimap surface;
            # each child's draw_9c is a candidate live green-terrain renderer.
            f_minimap.write(json.dumps(p) + "\n")
            line = (f"[minimap] CHILDREN container={p.get('container')} "
                    f"count={p.get('count')} sel={p.get('sel')}")
            f_log.write(line + "\n"); print(line, flush=True)
            for k in p.get("kids", []):
                kl = (f"    child[{k['i']}] obj={k['child']} vt={k['vt']} "
                      f"draw_9c={k['draw_9c']} pres_dc={k['pres_dc']} off=({k['ox']},{k['oy']})")
                f_log.write(kl + "\n"); print(kl, flush=True)
            return

        if kind == "mmcolor":
            # Per-frame coarse mean RGB of the minimap surface — pins the frame
            # it flips teal→green (the one-time live-terrain render).
            f_minimap.write(json.dumps(p) + "\n")
            line = (f"[minimap] MEAN frame={p.get('frame')} rgb={p.get('rgb')} "
                    f"wh={p.get('wh')}")
            f_log.write(line + "\n"); print(line, flush=True)
            return

        if kind == "mmsurf":
            # Outer minimap surface struct dump + the pointer match-set (outer
            # handle + inner D3D/DDraw surface pointers) used by the 3D census.
            f_minimap.write(json.dumps(p) + "\n")
            line = (f"[minimap] SURF {p.get('surf')} {p.get('w')}x{p.get('h')} "
                    f"matchset={p.get('matchset')}\n          words={p.get('words')}")
            f_log.write(line + "\n"); print(line, flush=True)
            return

        if kind == "mmclip":
            # First sight of a distinct SGL clipper (3D render target). backsMM
            # flags the clipper whose struct references the minimap surface —
            # i.e. the minimap's own 3D render target.
            f_minimap.write(json.dumps(p) + "\n")
            tag = " <== BACKS MINIMAP SURF" if p.get("backsMM") else ""
            line = (f"[minimap] CLIPPER {p.get('clipper')} frame={p.get('frame')}{tag} "
                    f"words={p.get('words')}")
            f_log.write(line + "\n"); print(line, flush=True)
            return

        if kind == "mm3d":
            # An SGL high-level draw / camera / clipper call that fired while the
            # minimap display surface was the active render target — names how the
            # steady-state green minimap is actually submitted (3D path).
            f_minimap.write(json.dumps(p) + "\n")
            line = (f"[minimap] 3D#{p.get('n')} {p.get('name')} "
                    f"frame={p.get('frame')} args={p.get('args')} "
                    f"argd={p.get('argd')} ret={p.get('ret')}")
            f_log.write(line + "\n"); print(line, flush=True)
            return

        if kind == "mmdestbt":
            # Backtrace captured when the minimap display surface is bound as the
            # render target — names the live green-terrain render function chain.
            f_minimap.write(json.dumps(p) + "\n")
            line = (f"[minimap] DEST-bind#{p.get('n')} frame={p.get('frame')} "
                    f"dest={p.get('dest')} bt={p.get('bt')}")
            f_log.write(line + "\n")
            print(line, flush=True)
            return

        if kind == "mmwatch":
            # Hardware-watchpoint hit on the minimap widget's +0x94 (display
            # surface). Each line is a write to that slot caught after the
            # placeholder build — the pc + backtrace localise the function that
            # swaps in the real green live-terrain surface.
            f_minimap.write(json.dumps(p) + "\n")
            line = (f"[minimap] WATCH hit#{p.get('hit')} frame={p.get('frame')} "
                    f"pc={p.get('pc')} new[+0x94]={p.get('new94')} "
                    f"bt={p.get('bt')}")
            f_log.write(line + "\n")
            print(line, flush=True)
            return

        if kind == "watch":
            # Ground-truth state probe (--watch): the agent emits only when a
            # watched global changes. One JSONL line per change-frame, plus a
            # human-readable log line localising the transition.
            f_watch.write(json.dumps({
                "frame":   int(p.get("frame", -1)),
                "values":  p.get("values", {}),
                "changed": p.get("changed", []),
                "t_ms":    int(p.get("t_ms", 0)),
            }) + "\n")
            vals = p.get("values", {})
            chg = p.get("changed", [])
            f_log.write(f"[watch] f={p.get('frame')} changed={chg} "
                        f"{ {k: vals.get(k) for k in chg} }\n")
            return

        if kind == "mem_dump":
            # Memory-dump oracle: write the binary blob to
            # memdump_<frame>_<hexaddr>.bin for offline state diffing.
            addr = int(p.get("addr", 0)) & 0xffffffff
            frame = int(p.get("frame", -1))
            out = run_dir / f"memdump_{frame:05d}_{addr:08x}.bin"
            if data is not None:
                out.write_bytes(data)
                f_log.write(f"[mem_dump] f={frame} addr=0x{addr:08x} "
                            f"len={len(data)} -> {out.name}\n")
            else:
                f_log.write(f"[mem_dump] f={frame} addr=0x{addr:08x} "
                            f"NO DATA (read fault?)\n")
            return

        if kind == "tick_diff_meta":
            # M3 determinism dumper header (one per callee phase): the counts
            # the port needs to size the array blobs + the callee arg.
            td_dir = run_dir / "tickdiff"
            td_dir.mkdir(exist_ok=True)
            va = int(p.get("va", 0)) & 0xffffffff
            phase = str(p.get("phase", "?"))
            with (td_dir / "manifest.jsonl").open("a") as mf:
                mf.write(json.dumps({
                    "va": f"0x{va:06x}", "phase": phase,
                    "arg": int(p.get("arg", 0)) & 0xffffffff,
                    "tick": int(p.get("tick", 0)) & 0xffffffff,
                    "town_count": int(p.get("town_count", 0)),
                    "office_count": int(p.get("office_count", 0)),
                    "merchant_count": int(p.get("merchant_count", 0)),
                }) + "\n")
            f_log.write(f"[tick_diff] meta va=0x{va:06x} {phase} "
                        f"arg={p.get('arg')} tick={p.get('tick')} "
                        f"nt={p.get('town_count')} no={p.get('office_count')} "
                        f"nm={p.get('merchant_count')}\n")
            return

        if kind == "tick_diff":
            # One GAME_WORLD region blob -> tickdiff/<va>_<phase>_<region>.bin
            td_dir = run_dir / "tickdiff"
            td_dir.mkdir(exist_ok=True)
            va = int(p.get("va", 0)) & 0xffffffff
            phase = str(p.get("phase", "?"))
            region = str(p.get("region", "?"))
            out = td_dir / f"{va:06x}_{phase}_{region}.bin"
            if data is not None:
                out.write_bytes(data)
                f_log.write(f"[tick_diff] va=0x{va:06x} {phase} {region} "
                            f"len={len(data)} -> {out.name}\n")
            else:
                f_log.write(f"[tick_diff] va=0x{va:06x} {phase} {region} "
                            f"NO DATA (read fault?)\n")
            return

        if kind == "frame_tick":
            # Per-frame heartbeat from installFrameCounterHook(); fires
            # ~50/sec under normal play and far faster under turbo. We
            # use it only to keep last_engine_frame current; logging
            # every tick would flood agent.log. The pump-counter
            # [pump] line above provides a periodic alive-signal.
            last_engine_frame = max(last_engine_frame,
                                    int(p.get("frame", -1)))
            return

        f_log.write(f"[unhandled] {p}\n")

    # Snapshot the engine's screenshot output dir before launch so the
    # post-run sweep only picks up BMPs we triggered. The engine creates
    # <cwd>/grabs/ on first fire (CreateDirectoryA in fn_end_of_frame);
    # we tolerate it not existing yet.
    grabs_dir = cfg.cwd / "grabs"
    grabs_pre = _snapshot_grabs(grabs_dir)
    f_log.write(f"[grabs] pre-run snapshot: {len(grabs_pre)} existing file(s) "
                f"in {grabs_dir}\n")

    # ── auto-start frida-server if not already up ──
    if cfg.auto_start_server:
        ensure_frida_server(cfg.remote, cfg.server_exe)

    dm = frida.get_device_manager()
    try:
        device = dm.add_remote_device(cfg.remote)
    except frida.InvalidArgumentError:
        device = dm.get_device(cfg.remote)

    try:
        _ = device.enumerate_processes()
    except frida.ServerNotRunningError as e:
        msg = (f"\nfrida-server not reachable at {cfg.remote}.\n"
               f"On the Windows host:\n"
               f"  1. Download frida-server-{frida.__version__}-windows-x86_64.exe\n"
               f"     from https://github.com/frida/frida/releases\n"
               f"  2. Rename → frida-server.exe and run as Administrator.\n"
               f"     (default listen 127.0.0.1:27042; bind 0.0.0.0 for WSL NAT)\n"
               f"Underlying error: {e}\n")
        f_log.write(msg)
        f_log.close(); f_audio.close(); f_trace.close()
        f_input.close(); f_sgl.close(); f_d3d9.close(); f_ddraw.close()
        f_ct.close(); f_arc.close(); f_simwrite.close(); f_simleaf.close()
        f_watch.close()
        f_anchor.close(); f_minimap.close(); f_text.close()
        f_animbtn.close(); f_water.close()
        raise SystemExit(msg) from e

    win_exe = wslpath_w(cfg.exe)
    win_cwd = wslpath_w(cfg.cwd)
    argv = [win_exe, *cfg.exe_args]
    f_log.write(f"[spawn] {argv} (cwd {win_cwd})\n")

    # Pre-declared so the finally block can refer to them even if spawn or
    # attach throws.  device.kill(pid) is the load-bearing one — without
    # it, an unhandled exception (or SIGTERM via `timeout`) leaves the
    # vendor exe alive as an orphan, which then holds locks / surfaces /
    # ports until manually killed.  Burned ~10 min of a prior session on
    # exactly this; see PROGRESS 2026-05-24.
    pid: int | None = None
    session = None
    script = None
    exit_code = 0
    elapsed_ms = 0

    # Convert SIGTERM (and SIGINT, for symmetry) into a normal Python exit
    # so the finally block below actually runs.  Without this, `timeout N`
    # or `kill <pid>` against the driver leaves the vendor exe orphaned.
    # SIGINT already raises KeyboardInterrupt by default — re-installing
    # it keeps behavior consistent if a parent shell has masked it.
    def _signal_exit(signum, _frame):  # noqa: ARG001
        # 128 + signum is the conventional shell exit code for "killed
        # by signal N". sys.exit raises SystemExit which DOES run finally.
        sys.exit(128 + signum)
    prev_term = signal.signal(signal.SIGTERM, _signal_exit)
    prev_int  = signal.signal(signal.SIGINT,  _signal_exit)

    try:
        pid = device.spawn(argv, cwd=win_cwd)
        session = device.attach(pid)

        # Target-exit detector. If the engine quits on its own (e.g. menu
        # Exit → process teardown), Frida detaches with reason
        # 'process-terminated'. Without this the driver just waits out the
        # full duration ceiling, masking a clean self-quit as a "freeze".
        def _on_detached(reason, *_):  # frida passes (reason[, crash])
            nonlocal target_detached_reason
            target_detached_reason = str(reason)
            f_log.write(f"[detached] session detached: {reason} "
                        f"(last engine frame={last_engine_frame})\n")
            done.set()
        session.on("detached", _on_detached)

        script = session.create_script(AGENT_JS.read_text())
        script.on("message", on_message)
        script.load()

        # Input trace: the agent expects a list of {frame, msg, wparam, lparam,
        # msg_name?} records (the lossless input.jsonl recorder format, or the
        # sparse-extract output from `input_summary.py --json --include-ups`).
        # Either file shape works — we pull only those four fields. Entries
        # without a numeric `msg` are skipped (covers the legacy openrecet-style
        # `{frame, buttons}` stub, which carries no WM_* payload to replay).
        # Two replay formats share --input-trace:
        #   * a flat trace (absolute frames) → input_trace, the proven path;
        #   * a segtrace (distill_segtrace.py: {wait NAME} ops interleaved with
        #     rows whose frames are RELATIVE to each segment's anchor) → passed
        #     verbatim as the ordered input_segtrace op stream, which the agent
        #     segments + anchor-gates (mirroring src/input_segtrace.c). Detected
        #     by content (any {"wait": ...} op), so .seg.jsonl or not both work.
        trace_entries: list[dict[str, int | str]] = []
        seg_ops: list[dict[str, int | str]] = []
        if cfg.input_trace_path and cfg.input_trace_path.exists():
            recs: list[dict] = []
            is_segtrace = False
            for raw in cfg.input_trace_path.read_text().splitlines():
                line = raw.strip()
                if not line or line.startswith("#"):
                    continue
                rec = json.loads(line)
                recs.append(rec)
                if isinstance(rec, dict) and isinstance(rec.get("wait"), str):
                    is_segtrace = True
            if is_segtrace:
                # Keep file order (frames are per-segment-relative — never sort).
                # caprange / unknown ops are dropped (retail capture is driven by
                # --capture-at-anchor, not the trace).
                n_rows = 0
                for rec in recs:
                    if isinstance(rec.get("wait"), str):
                        seg_ops.append({"wait": str(rec["wait"])})
                    elif isinstance(rec.get("msg"), int) and rec["msg"] > 0:
                        seg_ops.append({
                            "frame":    int(rec.get("frame", 0)),
                            "msg":      int(rec["msg"]),
                            "wparam":   int(rec.get("wparam", 0)) & 0xffffffff,
                            "lparam":   int(rec.get("lparam", 0)) & 0xffffffff,
                            "msg_name": str(rec.get("msg_name", "")),
                        })
                        n_rows += 1
                n_waits = sum(1 for o in seg_ops if "wait" in o)
                f_log.write(f"[input] loaded SEGTRACE: {n_rows} rows across "
                            f"{n_waits} anchor-gated segments from "
                            f"{cfg.input_trace_path} "
                            f"(force_input={cfg.force_input})\n")
            else:
                skipped = 0
                for rec in recs:
                    msg = rec.get("msg")
                    if not isinstance(msg, int) or msg <= 0:
                        skipped += 1
                        continue
                    trace_entries.append({
                        "frame":    int(rec["frame"]),
                        "msg":      int(msg),
                        "wparam":   int(rec.get("wparam", 0)) & 0xffffffff,
                        "lparam":   int(rec.get("lparam", 0)) & 0xffffffff,
                        "msg_name": str(rec.get("msg_name", "")),
                    })
                trace_entries.sort(key=lambda r: int(r["frame"]))
                f_log.write(f"[input] loaded {len(trace_entries)} replay entries from "
                            f"{cfg.input_trace_path} (force_input={cfg.force_input}, "
                            f"skipped={skipped} non-WM_* lines)\n")

        t0 = time.monotonic()
        init_cfg: dict[str, Any] = {
            "capture_frames":    list(cfg.capture_frames),
            "max_frames":        cfg.max_frames,
            "input_trace":       trace_entries,
            "input_segtrace":    seg_ops,
            "force_input":       bool(cfg.force_input),
            "force_input_async": bool(cfg.force_input_async),
            "input_via_globals": bool(cfg.input_via_globals),
            # Auto-enable real-input suppression for hidden-window replays
            # (the case where a stray real cursor would otherwise perturb the
            # test); explicit True/False overrides.
            "suppress_real_input": (
                bool(cfg.suppress_real_input)
                if cfg.suppress_real_input is not None
                else (cfg.hide_window and cfg.force_input)),
            "call_trace":        bool(cfg.call_trace),
            "call_trace_vas":    list(cfg.call_trace_vas),
            "call_trace_frames": list(cfg.call_trace_frames),
            "screen_input_probe": bool(cfg.screen_input_probe),
            "arc_file_trace":    bool(cfg.arc_file_trace),
            "sim_write_trace":   bool(cfg.sim_write_trace),
            "sim_obj_trace":     bool(cfg.sim_obj_trace),
            "watches":           list(cfg.watches),
            "mem_dumps":         list(cfg.mem_dumps),
            "tick_diff_vas":     list(cfg.tick_diff_vas),
            "tick_diff_nth":     int(cfg.tick_diff_nth),
            "tick_diff_week":    bool(cfg.tick_diff_week),
            "anchor_trace":      bool(cfg.anchor_trace),
            "capture_at_anchor": list(cfg.capture_at_anchor),
            "hide_window":       bool(cfg.hide_window),
            "keep_window_style": bool(cfg.keep_window_style),
            "turbo":             bool(cfg.turbo),
            "turbo_step_ms":     int(cfg.turbo_step_ms),
            "silent_audio":      bool(cfg.silent_audio),
            "force_windowed":    bool(cfg.force_windowed),
            "record_input":      bool(cfg.record_input),
            "sgl_trace":         bool(cfg.sgl_trace),
            "sgl_trace_until_frame": int(cfg.sgl_trace_until_frame),
            "d3d9_trace":        bool(cfg.d3d9_trace),
            "d3d9_trace_until_frame": int(cfg.d3d9_trace_until_frame),
            "ddraw_trace":       bool(cfg.ddraw_trace),
            "ddraw_trace_until_frame": int(cfg.ddraw_trace_until_frame),
            "sgl_init_trace":    bool(cfg.sgl_init_trace),
            "minimap_trace":     bool(cfg.minimap_trace),
            "minimap_from_frame": int(cfg.minimap_from_frame),
            "minimap_watch":     bool(cfg.minimap_watch),
            "text_trace":        bool(cfg.text_trace),
            "animbtn_trace":     bool(cfg.animbtn_trace),
            "water_bake_trace":  bool(cfg.water_bake_trace),
            "text_from_frame":   int(cfg.text_from_frame),
            "minimap_panel_x":   int(cfg.minimap_panel_x),
            "release_cursor_clip": bool(cfg.release_cursor_clip),
            # Module name the agent's RVA table is keyed against. Derived
            # from the spawned exe's basename — matches Frida's
            # Process.findModuleByName() lookup on Windows. When this is
            # the retail "Patrician3.exe" all RVA hooks arm; otherwise
            # the agent skips engine-internal hooks (frame counter,
            # screenshot trigger, input force, sgl_trace) whose addresses
            # only mean anything against retail's .text layout.
            "module_name":       cfg.exe.name,
        }
        if cfg.force_resolution is not None:
            init_cfg["force_resolution"] = [int(cfg.force_resolution[0]),
                                            int(cfg.force_resolution[1])]
        if cfg.rng_seed is not None:
            init_cfg["rng_seed"] = int(cfg.rng_seed) & 0xffffffff
        if cfg.window_rect is not None:
            init_cfg["window_rect"] = [int(v) for v in cfg.window_rect]
        script.exports_sync.init(init_cfg)
        device.resume(pid)

        deadline = t0 + (cfg.duration_ms / 1000.0)
        while not done.is_set() and time.monotonic() < deadline:
            # Early-exit once every requested capture frame has had its trigger
            # fired by the agent. The BMP sweep happens post-loop on the same
            # thread — the engine writes sgl_GrabScreen synchronously inside
            # fn_end_of_frame, so a fired trigger means the BMP is on disk
            # before the next end_of_frame entry.
            #
            # Anchor-relative captures (--capture-at-anchor) count toward the
            # expected total, but an anchor that the trace never reaches (e.g.
            # INGAME on a menu-only run) simply won't fire — the duration
            # deadline ends the run instead, so there's no hang.
            expected_triggers = len(cfg.capture_frames) + len(cfg.capture_at_anchor)
            if (expected_triggers
                    and len(screenshot_triggers) >= expected_triggers):
                # Every requested capture has fired its grab. The BMP is written
                # synchronously inside fn_end_of_frame before the trigger event
                # is sent, so all captures are on disk now — exit immediately.
                # (The old `last_engine_frame >= max_frames` clause made anchor
                # captures that fire mid-run, e.g. INGAME@339 with max_frames
                # 360, stall until the post-trace engine idled up to 360 — which
                # in determinism mode could take the full duration deadline.)
                f_log.write(
                    f"[done] all {len(screenshot_triggers)} triggers fired "
                    f"(last engine frame {last_engine_frame})\n")
                break
            time.sleep(0.05)

        elapsed_ms = int((time.monotonic() - t0) * 1000)
    finally:
        # Cleanup always runs — on normal exit, on exception, or on
        # SIGTERM via the signal_exit handler above.  Each step is
        # individually try/except'd so one failure doesn't skip the rest;
        # in particular device.kill MUST run if pid was assigned.
        if script is not None:
            try: script.unload()
            except Exception as e: f_log.write(f"[shutdown] script unload: {e}\n")
        if session is not None:
            try: session.detach()
            except Exception as e: f_log.write(f"[shutdown] session detach: {e}\n")
        if pid is not None:
            try: device.kill(pid)
            except Exception as e:
                f_log.write(f"[shutdown] kill pid={pid}: {e}\n")
                exit_code = 1

        # Restore the original signal handlers so a long-running parent
        # process (scenario-test.py driving N captures, etc) doesn't
        # inherit our handler.
        signal.signal(signal.SIGTERM, prev_term)
        signal.signal(signal.SIGINT,  prev_int)

    f_log.write(f"[input] recorded {input_event_count} WM_* events to "
                f"{input_jsonl.name}\n")

    # Sweep the engine's screenshot output dir for BMPs we triggered. We
    # do this *after* device.kill so the engine has fully flushed its
    # last sgl_GrabScreen write — sgl_GrabScreen is synchronous, but the
    # OS-side file flush isn't guaranteed visible to a different process
    # until close, and the kill above causes that close.
    swept = _sweep_grabs(grabs_dir, frames_dir, grabs_pre,
                         screenshot_triggers, f_log)
    captured.extend(swept)

    f_audio.close(); f_trace.close(); f_input.close()
    f_sgl.close();   f_d3d9.close(); f_ddraw.close(); f_ct.close(); f_arc.close()
    f_simwrite.close(); f_simleaf.close()
    f_watch.close(); f_anchor.close(); f_minimap.close(); f_text.close()
    f_animbtn.close(); f_water.close()
    f_log.close()

    return CaptureResult(
        exit_code=exit_code,
        elapsed_ms=elapsed_ms,
        captured_frames=sorted(set(captured)),
        last_engine_frame=last_engine_frame,
        engine_shutdown_frame=engine_shutdown_frame,
        detached_reason=target_detached_reason,
    )


def run_capture(scenario: "Any", run_dir: Path, *,
                remote: str = DEFAULT_REMOTE,
                exe: Path = RETAIL_EXE,
                cwd: Path = ASSET_CWD,
                auto_start_server: bool = True,
                server_exe: Path = DEFAULT_FRIDA_SERVER_EXE,
                input_trace_path: Path | None = None,
                force_input: bool = False,
                force_input_async: bool = False,
                input_via_globals: bool = True,
                suppress_real_input: bool | None = None,
                hide_window: bool = False,
                turbo: bool = False,
                turbo_step_ms: int = 17,
                silent_audio: bool = False,
                force_windowed: bool = False,
                record_input: bool = False,
                force_resolution: tuple[int, int] | None = None,
                release_cursor_clip: bool = True,
                window_rect: tuple[int, int, int, int] | None = None,
                keep_window_style: bool = False,
                anchor_trace: bool = False,
                capture_at_anchor: "list[str] | list[dict] | None" = None,
                rng_seed: int | None = None,
                sgl_trace: bool = False,
                sgl_trace_until_frame: int = 30,
                watches: list[dict] | None = None) -> dict:
    cfg = CaptureConfig(
        capture_frames=list(getattr(scenario, "capture_frames", []) or []),
        capture_at_anchor=[parse_anchor_spec(s) for s in (capture_at_anchor or [])],
        anchor_trace=anchor_trace,
        sgl_trace=sgl_trace, sgl_trace_until_frame=sgl_trace_until_frame,
        keep_window_style=keep_window_style,
        rng_seed=rng_seed,
        watches=list(watches or []),
        max_frames=int(getattr(scenario, "max_frames", 600)),
        duration_ms=int(getattr(scenario, "duration_ceiling_ms", 30_000)),
        remote=remote, exe=exe, cwd=cwd,
        auto_start_server=auto_start_server, server_exe=server_exe,
        input_trace_path=input_trace_path, force_input=force_input,
        force_input_async=force_input_async,
        input_via_globals=input_via_globals,
        suppress_real_input=suppress_real_input,
        hide_window=hide_window,
        turbo=turbo, turbo_step_ms=turbo_step_ms,
        silent_audio=silent_audio,
        force_windowed=force_windowed,
        record_input=record_input,
        force_resolution=force_resolution,
        release_cursor_clip=release_cursor_clip,
        window_rect=window_rect,
    )
    result = _run_capture_impl(cfg, run_dir)
    meta = {
        "scenario":         getattr(scenario, "name", "(ad-hoc)"),
        "target":           "retail",
        "exit_code":        result.exit_code,
        "elapsed_ms":       result.elapsed_ms,
        "captured_frames":  result.captured_frames,
        "last_engine_frame": result.last_engine_frame,
        "engine_shutdown_frame": result.engine_shutdown_frame,
        "detached_reason": result.detached_reason,
        "remote":           remote,
        "exe":              str(cfg.exe),
    }
    (run_dir / "run.json").write_text(json.dumps(meta, indent=2))
    return meta


# ─── cli ──────────────────────────────────────────────────────────────────


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(
        description=__doc__,
        formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--remote", default=DEFAULT_REMOTE,
                    help="frida-server host:port (default %(default)s)")
    ap.add_argument("--exe", type=Path, default=RETAIL_EXE,
                    help="target exe path (Linux side; wslpath-w'd at spawn)")
    ap.add_argument("--cwd", type=Path, default=ASSET_CWD,
                    help="target cwd on Windows side (default vendor/original/)")
    ap.add_argument("--run-dir", type=Path, required=True,
                    help="where to write frames/audio.jsonl/trace.jsonl/agent.log")
    ap.add_argument("--capture-frames", default="",
                    help="comma-separated engine-frame indices to capture")
    ap.add_argument("--max-frames", type=int, default=600)
    ap.add_argument("--duration-ms", type=int, default=30_000)
    ap.add_argument("--no-auto-start", action="store_true")
    ap.add_argument("--server-exe", type=Path, default=DEFAULT_FRIDA_SERVER_EXE)
    ap.add_argument("--input-trace", type=Path, default=None,
                    help="JSONL file of recorded WM_* events to replay "
                         "(format: input.jsonl from --record-input, or the "
                         "sparse-extract output from "
                         "tools/analyze/input_summary.py --json --include-ups). "
                         "Each line carries {frame, msg, wparam, lparam}; "
                         "the agent PostMessageA's each one to the engine's "
                         "main window once the engine reaches that frame. "
                         "Implies --force-input.")
    ap.add_argument("--force-input", action="store_true",
                    help="enable input replay (auto-set when --input-trace "
                         "is passed). Default replay path is SendMessageA "
                         "(synchronous, preserves lparam verbatim — required "
                         "for mouse coords); add --force-input-async to use "
                         "PostMessageA instead (queued, but Windows recomputes "
                         "WM_MOUSE_* lparam from cursor position, mangling "
                         "click coords).")
    ap.add_argument("--force-input-async", action="store_true",
                    help="use PostMessageA (queued) instead of SendMessageA "
                         "(synchronous) for input replay. Only useful for "
                         "keyboard-only traces where re-entrant WindowProc "
                         "calls are unwelcome.")
    ap.add_argument("--input-via-messages", dest="input_via_globals",
                    action="store_false", default=True,
                    help="legacy replay: inject WM_MOUSE_* messages instead of "
                         "writing the engine's logical cursor globals directly. "
                         "Default (globals) never touches the OS cursor, so a "
                         "replay can run while you use the machine for other "
                         "things; the message path needs the real cursor and "
                         "is kept only as a fallback.")
    ap.add_argument("--suppress-real-input", dest="suppress_real_input",
                    action="store_true", default=None,
                    help="drop the user's real mouse/keyboard from the engine's "
                         "message pump during replay (rewrite to WM_NULL) so "
                         "live input can't perturb the test. Default: auto-on "
                         "for hidden-window replays. Injected clicks switch to "
                         "SendMessage so they bypass the filtered queue.")
    ap.add_argument("--no-suppress-real-input", dest="suppress_real_input",
                    action="store_false",
                    help="force real-input suppression OFF even for a hidden "
                         "replay (lets your live input reach the engine).")
    ap.add_argument("--hide-window", action="store_true",
                    help="rewrite the engine's first ShowWindow call to "
                         "SW_HIDE (game runs without a visible window)")
    ap.add_argument("--keep-window-style", action="store_true",
                    help="intercept SetWindowPos / SetWindowLong{A,W} on "
                         "owned HWNDs so the wrapper DDRAW.dll can't grow "
                         "our 800×600 titled window into a borderless "
                         "fullscreen overlay. Use for windowed eyeballing.")
    ap.add_argument("--window-rect", default=None, metavar="WxH[+X+Y]",
                    help="run retail in a reliable, movable titled window of "
                         "client size WxH at screen position X,Y (default 0,0). "
                         "Overrides the wrapper's borderless desktop takeover "
                         "(SetWindowLong/SetWindowPos) + force-windowed flip. "
                         "NOTE: the wrapper presents its scene at the desktop's "
                         "fullscreen 4:3 geometry, so content fills the window "
                         "undistorted only when WxH matches the desktop ASPECT "
                         "(e.g. 1280x720 on 16:9); 800x600 squishes it. For "
                         "pixel-exact frames use --capture-frames (headless BMP "
                         "grabs of the pre-wrapper 800x600 surface). e.g. "
                         "1280x720+48+48")
    ap.add_argument("--allow-cursor-clip", dest="release_cursor_clip",
                    action="store_false", default=True,
                    help="keep the engine's native ClipCursor confinement of "
                         "the host cursor. Default is to RELEASE it (the GOG "
                         "wrapper otherwise traps the OS cursor against the "
                         "hidden window's edge until a desktop switch).")
    ap.add_argument("--turbo", action="store_true",
                    help="(stub) bypass the engine's frame limiter once "
                         "the clock address is resolved")
    ap.add_argument("--turbo-step-ms", type=int, default=17)
    ap.add_argument("--silent-audio", action="store_true",
                    help="(stub) clamp Miles master volume to inaudible "
                         "once the AIL_* surface is hooked")
    ap.add_argument("--force-windowed", action="store_true",
                    help="prevent desktop takeover via two layers: stub "
                         "user32!ChangeDisplaySettings* and patch "
                         "IDirect3D9::CreateDevice to force "
                         "d3dpp.Windowed=TRUE. Lets a parallel DX harness "
                         "on the same GPU keep its device")
    ap.add_argument("--record-input", action="store_true",
                    help="hook user32!DispatchMessage* and write every "
                         "keyboard/mouse WM_* message the engine consumes "
                         "to input.jsonl (lossless; pair with "
                         "tools/analyze/input_summary.py to extract a "
                         "sparse press+mouse-at-press trace for replay)")
    ap.add_argument("--watch", action="append", default=[], metavar="NAME=0xVA:type",
                    help="per-frame ground-truth state probe: read engine "
                         "global 0xVA as `type` every frame, emit to "
                         "watch.jsonl ON CHANGE. type in "
                         "{u8,i8,u16,i16,u32,i32,f32,f64,ptr} (default u32). "
                         "Repeatable. e.g. "
                         "--watch world=0x006de4a0:ptr --watch towns=0x006de4b0:u32")
    ap.add_argument("--anchor-trace", action="store_true",
                    help="emit deterministic screen-state anchors "
                         "(MAIN_MENU/SUBSCREEN/INGAME) to anchors.jsonl on each "
                         "transition — the port↔retail alignment pin")
    ap.add_argument("--capture-at-anchor", action="append", default=[],
                    metavar="NAME[+k]",
                    help="grab a BMP at the frame the named anchor "
                         "(MAIN_MENU/SUBSCREEN/INGAME) is ENTERED, plus an "
                         "optional +k frame offset; written frames/anchor_<NAME"
                         "[+k]>.bmp. Robust to the frame-count non-determinism "
                         "--capture-frames suffers (it pins an absolute index). "
                         "Fires once, on first entry. Repeatable. e.g. "
                         "--capture-at-anchor INGAME --capture-at-anchor SUBSCREEN+5")
    ap.add_argument("--mem-dump", action="append", default=[], metavar="ADDR:LEN@FRAME",
                    help="memory-dump oracle: read LEN bytes from ADDR at engine "
                         "FRAME, write memdump_<frame>_<addr>.bin. Repeatable. "
                         "Diff across known states with "
                         "tools/analyze/memdiff_state.py. e.g. "
                         "--mem-dump 0x006d0000:65536@180")
    ap.add_argument("--tick-diff-va", action="append", default=[], metavar="0xVA",
                    help="M3 determinism dumper: Interceptor-hook this case-0 "
                         "daily-tick callee (e.g. 0x5315c0 economy, 0x535450 "
                         "office tracker) and, on its --tick-diff-nth firing, "
                         "dump the GAME_WORLD econ+tracker state at onEnter and "
                         "onLeave to <run-dir>/tickdiff/*.bin. Repeatable. The "
                         "port replays each callee over the 'enter' dump and "
                         "must reproduce 'leave' (tools/analyze/tickdiff_check).")
    ap.add_argument("--tick-diff-nth", type=int, default=1, metavar="N",
                    help="capture the N-th day-boundary firing of each "
                         "--tick-diff-va (default 1; use >=2 so the tracker's "
                         "slots are populated and the aging/saturate path runs).")
    ap.add_argument("--tick-diff-week", action="store_true",
                    help="only count --tick-diff-va firings AT a week boundary "
                         "(tick %% 1792 == 0, i.e. is_new_week=1) so the capture "
                         "reliably hits the weekly office-roll path; robust to "
                         "turbo tick-pacing variance (pairs with --tick-diff-nth).")
    ap.add_argument("--force-resolution", default=None, metavar="WxH",
                    help="(stub) pin back-buffer size")
    ap.add_argument("--rng-seed", type=lambda s: int(s, 0), default=None,
                    metavar="N",
                    help="pin the engine's CRT srand() to a fixed seed so the "
                         "in-game scene (harbor ships / fog / water) replays "
                         "deterministically. Without it the engine seeds from "
                         "timeGetTime() and in-game captures drift run-to-run.")
    ap.add_argument("--call-trace", action="store_true",
                    help="parity-diff call tracer: Interceptor.attach onEnter "
                         "on every Ghidra VA in the VA list (--call-trace-vas-"
                         "file, default tools/calltrace_vas.json) and stream "
                         "per-frame {va,ret_va,frame} into call_trace.jsonl. "
                         "Pair with --call-trace-frames to bound volume. "
                         "Diff vs the port's --call-trace via "
                         "tools/analyze/call_trace_diff.py.")
    ap.add_argument("--call-trace-vas-file", type=Path, default=None,
                    metavar="FILE", help="JSON list of Ghidra VAs to hook for "
                         "--call-trace (a bare [..] list or {\"vas\":[..]}). "
                         "Default: tools/calltrace_vas.json.")
    ap.add_argument("--call-trace-frames", default="", metavar="i,j,k",
                    help="comma-separated engine frames to emit call-trace for "
                         "(default: every frame — saturates fast on hot fns).")
    ap.add_argument("--screen-input-probe", action="store_true",
                    help="resolve the ACTIVE screen's input vtable live via the "
                         "FUN_004b9320 mouse-event forwarder and log the per-screen "
                         "LButtonDown/move handler VAs (rebased to Ghidra image-base) "
                         "to agent.log. Names whatever screen is up — drive a click "
                         "on the menu/subscreen/in-game to capture that screen's "
                         "handler.")
    ap.add_argument("--arc-file-trace", action="store_true",
                    help="hook Archiver.dll (arc_CreateFile/Read/ReleaseFile) and "
                         "log every CArcFile open/close to arc_trace.jsonl with the "
                         "filename, total bytes read, and the EXE-side open-site "
                         "backtrace (Ghidra VAs) — names the binary deserializer that "
                         "read each file. Locates the save/scenario world loader (M2).")
    ap.add_argument("--sim-write-trace", action="store_true",
                    help="hook the scrollmap placement primitives FUN_005934e0 "
                         "(per-cell stamp) + FUN_00559810 (per-object footprint) and "
                         "log every call's args + EXE-side backtrace (Ghidra VAs) to "
                         "sim_write_trace.jsonl, then a de-duped creator-chain summary "
                         "at INGAME. Names the new-game world-build that populates the "
                         "object grid +0xc310 / table +0x3fc (buildings/wall, M3).")
    ap.add_argument("--sim-obj-trace", action="store_true",
                    help="at the first settled INGAME frame, trace the sim-object "
                         "render pass (leaf blit FUN_00559470) fully expanded into "
                         "individual building-sprite blits → sim_obj_leaf.jsonl "
                         "(frame record + blit rect + texture path + plc orient/"
                         "subframe). The ground-truth snapshot for the M3 building "
                         "render (first pixels). See findings/ingame-sim-objects.md.")
    ap.add_argument("--sgl-trace", action="store_true",
                    help="trace every sgl_* DLL call once the engine has "
                         "populated the slot table via FUN_004bad00. Events "
                         "stream into sgl_trace.jsonl. Auto-stops past "
                         "--sgl-trace-until-frame to keep volume bounded")
    ap.add_argument("--sgl-trace-until-frame", type=int, default=30,
                    metavar="N", help="stop emitting sgl_call events once "
                         "the engine's manual frame counter exceeds N "
                         "(default 30 = ~15 main-loop iterations)")
    ap.add_argument("--d3d9-trace", action="store_true",
                    help="hook IDirect3DDevice9::Present + EndScene on the "
                         "wrapper's D3D9 device. Tests hypothesis #1: that "
                         "ddraw.dll wrapper bypasses the SGL thunks for per-"
                         "frame render. Events stream into d3d9_trace.jsonl, "
                         "bounded by --d3d9-trace-until-frame")
    ap.add_argument("--d3d9-trace-until-frame", type=int, default=30,
                    metavar="N", help="stop emitting d3d9_call events once "
                         "the engine's manual frame counter exceeds N "
                         "(default 30)")
    ap.add_argument("--ddraw-trace", action="store_true",
                    help="hook DDRAW.dll's well-known DDraw API exports "
                         "(DirectDrawCreate(Ex), DirectDrawEnumerate*, "
                         "DllGetClassObject, ...). Diagnoses the all-zero-"
                         "grab puzzle: figures out which exports the engine "
                         "calls into the wrapper. Full export inventory goes "
                         "to ddraw_trace.jsonl as the first record. Bounded "
                         "by --ddraw-trace-until-frame")
    ap.add_argument("--ddraw-trace-until-frame", type=int, default=30,
                    metavar="N", help="stop emitting ddraw_call events once "
                         "the engine's manual frame counter exceeds N "
                         "(default 30)")
    ap.add_argument("--exe-args", nargs=argparse.REMAINDER, default=None,
                    help="override default exe argv (retail: ['/nointro']). "
                         "Pass everything after this flag verbatim to the "
                         "spawned EXE. Use for drop-in flags like "
                         "'--exe-args --fullscreen --frames 10000'")
    ap.add_argument("--minimap-trace", action="store_true",
                    help="M2 minimap hunt: log in-game right-panel blits/fills "
                         "(DrawBitmapRect/StretchBitmapRect/FillSolidRect with "
                         "their issuing EXE return address + bound source "
                         "surface) → minimap_blit.jsonl. Pair with "
                         "--input-trace traces/new_game.jsonl to reach in-game.")
    ap.add_argument("--minimap-trace-from-frame", type=int, default=0,
                    metavar="N",
                    help="With --minimap-trace, start logging at engine frame N "
                         "regardless of game_mode (catches the town-load "
                         "minimap-base build before in-game).")
    ap.add_argument("--text-trace", action="store_true",
                    help="M2 top-bar text: log every in-game sgl_DrawText with "
                         "live render state (x, y, str, font slot, color, "
                         "mode, dest, issuing EXE ret) → text_trace.jsonl. "
                         "Pair with --input-trace traces/new_game.jsonl.")
    ap.add_argument("--text-trace-from-frame", type=int, default=-1,
                    metavar="N",
                    help="With --text-trace, start logging at engine frame N "
                         "regardless of game_mode (0 = from the very first "
                         "frame; default: INGAME-gated).")
    ap.add_argument("--animbtn-trace", action="store_true",
                    help="Log every CAnimButton PlayAnim(col, total_ms, "
                         "start, repeat, force) / SetStaticFrame(frame) call "
                         "with the widget ptr, virtual clock + issuing ret → "
                         "animbtn_trace.jsonl (anim periods/phases).")
    ap.add_argument("--water-bake-trace", action="store_true",
                    help="M3 water teal: dump the surface struct (w,h,bpp,"
                         "flags + first 64 palette entries) of any loaded "
                         "texture whose filename matches /wasser/i, plus the "
                         "SetRenderSource/SetConstantColor state at the first "
                         "blits binding it → water_bake_trace.jsonl. Pair "
                         "with --input-trace traces/new_game.seg.jsonl "
                         "--force-input --rng-seed 0xC0FFEE to reach the "
                         "town-load bake. See findings/water-desaturation.md.")
    ap.add_argument("--minimap-panel-x", type=int, default=980, metavar="X",
                    help="Blit-trace dst-x filter (default 980 = right panel "
                         "only). 0 = log every on-screen blit.")
    ap.add_argument("--minimap-watch", action="store_true",
                    help="Arm a hardware write-watchpoint on the live minimap "
                         "widget's +0x94 (display surface) just after the "
                         "placeholder build, to catch the function that swaps in "
                         "the real green live-terrain surface → mmwatch lines in "
                         "minimap_blit.jsonl. Implies --minimap-trace.")
    ap.add_argument("--sgl-init-trace", action="store_true",
                    help="hook ddraw_Dll.dll!sgl_InitHardware entry+exit "
                         "and fcn.05002eb0 (DirectDrawEnumerate probe). "
                         "On each sgl_InitHardware entry, reads the "
                         "[base+0x80f00] gate flag. Diagnoses why the "
                         "drop-in's sgl_InitHardware returns success but "
                         "never triggers the probe rounds. Events go to "
                         "the agent log; volume is low (a handful of "
                         "events per boot).")
    args = ap.parse_args(argv)

    fr_tuple: tuple[int, int] | None = None
    if args.force_resolution:
        try:
            w_s, h_s = args.force_resolution.lower().split("x")
            fr_tuple = (int(w_s), int(h_s))
        except (ValueError, AttributeError):
            ap.error(f"--force-resolution: expected WxH, got "
                     f"{args.force_resolution!r}")

    wr_tuple: tuple[int, int, int, int] | None = None
    if args.window_rect:
        # WxH or WxH+X+Y (X/Y default 0). e.g. "800x600", "1024x768+40+40".
        try:
            import re as _re
            m = _re.fullmatch(
                r"\s*(\d+)x(\d+)(?:\+(-?\d+)\+(-?\d+))?\s*",
                args.window_rect, _re.IGNORECASE)
            if not m:
                raise ValueError
            w, h = int(m.group(1)), int(m.group(2))
            x = int(m.group(3)) if m.group(3) is not None else 0
            y = int(m.group(4)) if m.group(4) is not None else 0
            wr_tuple = (w, h, x, y)
        except ValueError:
            ap.error(f"--window-rect: expected WxH or WxH+X+Y, got "
                     f"{args.window_rect!r}")

    capture_frames = ([int(x) for x in args.capture_frames.split(",") if x]
                      if args.capture_frames else [])

    # --watch NAME=0xVA:type → [{name, va, type}]
    _WATCH_TYPES = {"u8", "i8", "u16", "i16", "u32", "i32", "f32", "f64", "ptr"}
    watches: list[dict] = []
    for spec in args.watch:
        if "=" not in spec:
            ap.error(f"--watch wants NAME=0xVA[:type], got {spec!r}")
        name, rest = spec.split("=", 1)
        va_s, _, typ = rest.partition(":")
        typ = typ or "u32"
        if typ not in _WATCH_TYPES:
            ap.error(f"--watch {spec!r}: bad type {typ!r} "
                     f"(want one of {sorted(_WATCH_TYPES)})")
        try:
            va = int(va_s, 0)
        except ValueError:
            ap.error(f"--watch {spec!r}: bad VA {va_s!r}")
        watches.append({"name": name, "va": va, "type": typ})

    # --mem-dump ADDR:LEN@FRAME → [{addr, len, frame}]
    mem_dumps: list[dict] = []
    for spec in args.mem_dump:
        try:
            addr_len, frame_s = spec.split("@", 1)
            addr_s, len_s = addr_len.split(":", 1)
            mem_dumps.append({"addr": int(addr_s, 0), "len": int(len_s, 0),
                              "frame": int(frame_s, 0)})
        except ValueError:
            ap.error(f"--mem-dump wants ADDR:LEN@FRAME, got {spec!r}")

    # --capture-at-anchor NAME[+k] → [{name, offset}]
    capture_at_anchor: list[dict] = []
    for spec in args.capture_at_anchor:
        try:
            capture_at_anchor.append(parse_anchor_spec(spec))
        except ValueError as e:
            ap.error(f"--capture-at-anchor {spec!r}: {e}")

    call_trace_vas: list[int] = []
    call_trace_frames: list[int] = []
    if args.call_trace:
        ct_path = args.call_trace_vas_file or (ROOT / "tools" / "calltrace_vas.json")
        if not ct_path.exists():
            ap.error(f"--call-trace: VA list not found at {ct_path}; generate "
                     f"it with tools/gen_calltrace_vas.py or pass "
                     f"--call-trace-vas-file")
        raw = json.loads(ct_path.read_text())
        vas = raw["vas"] if isinstance(raw, dict) and "vas" in raw else raw
        call_trace_vas = [int(v) for v in vas]
        call_trace_frames = [int(x) for x in args.call_trace_frames.split(",")
                             if x.strip()]

    cfg = CaptureConfig(
        capture_frames=capture_frames,
        max_frames=args.max_frames,
        duration_ms=args.duration_ms,
        remote=args.remote, exe=args.exe, cwd=args.cwd,
        auto_start_server=not args.no_auto_start,
        server_exe=args.server_exe,
        input_trace_path=args.input_trace,
        force_input=args.force_input or args.input_trace is not None,
        force_input_async=args.force_input_async,
        input_via_globals=args.input_via_globals,
        suppress_real_input=args.suppress_real_input,
        call_trace=args.call_trace,
        call_trace_vas=call_trace_vas,
        call_trace_frames=call_trace_frames,
        screen_input_probe=args.screen_input_probe,
        arc_file_trace=args.arc_file_trace,
        sim_write_trace=args.sim_write_trace,
        sim_obj_trace=args.sim_obj_trace,
        watches=watches,
        mem_dumps=mem_dumps,
        tick_diff_vas=[int(v, 0) for v in args.tick_diff_va],
        tick_diff_nth=args.tick_diff_nth,
        tick_diff_week=args.tick_diff_week,
        anchor_trace=args.anchor_trace,
        capture_at_anchor=capture_at_anchor,
        hide_window=args.hide_window,
        keep_window_style=args.keep_window_style,
        turbo=args.turbo, turbo_step_ms=args.turbo_step_ms,
        silent_audio=args.silent_audio,
        force_windowed=args.force_windowed,
        record_input=args.record_input,
        sgl_trace=args.sgl_trace,
        sgl_trace_until_frame=args.sgl_trace_until_frame,
        d3d9_trace=args.d3d9_trace,
        d3d9_trace_until_frame=args.d3d9_trace_until_frame,
        ddraw_trace=args.ddraw_trace,
        ddraw_trace_until_frame=args.ddraw_trace_until_frame,
        sgl_init_trace=args.sgl_init_trace,
        minimap_trace=args.minimap_trace,
        minimap_from_frame=args.minimap_trace_from_frame,
        minimap_watch=args.minimap_watch,
        text_trace=args.text_trace,
        text_from_frame=args.text_trace_from_frame,
        animbtn_trace=args.animbtn_trace,
        water_bake_trace=args.water_bake_trace,
        minimap_panel_x=args.minimap_panel_x,
        force_resolution=fr_tuple,
        rng_seed=args.rng_seed,
        release_cursor_clip=args.release_cursor_clip,
        window_rect=wr_tuple,
    )
    if args.exe_args is not None:
        cfg.exe_args = list(args.exe_args)
    args.run_dir.mkdir(parents=True, exist_ok=True)
    result = _run_capture_impl(cfg, args.run_dir)
    print(json.dumps({
        "exit_code":         result.exit_code,
        "elapsed_ms":        result.elapsed_ms,
        "captured_frames":   result.captured_frames,
        "last_engine_frame": result.last_engine_frame,
        "engine_shutdown_frame": result.engine_shutdown_frame,
        "detached_reason": result.detached_reason,
    }, indent=2))
    return result.exit_code


if __name__ == "__main__":
    sys.exit(main())
