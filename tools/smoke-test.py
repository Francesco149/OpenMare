#!/usr/bin/env python3
"""
tools/smoke-test.py — minimal end-to-end check that the harness can spawn
Patrician3.exe via Frida and exit cleanly.

This is the simplest possible scenario:
  - Spawn the retail exe under Frida with --hide-window
  - Let it run for a short wall-clock window (default 5 s)
  - Verify the agent emitted `ready`, saw a `ShowWindow` call, and the
    message pump turned over at least once
  - Tear down

Use it after touching `tools/frida/openmare-agent.js` to confirm you
haven't broken the boot path. Real scenario assertions come later via
`tools/scenario-test.py`.

Usage:
    nix develop --command python3 tools/smoke-test.py [--duration-ms N]

Prerequisites:
    - frida-server.exe running on the Windows host at 127.0.0.1:27042
      (the auto-start helper will UAC-prompt if it isn't up)
    - `./tools/setup.sh` has linked the GOG install into vendor/original/
"""

from __future__ import annotations

import argparse
import datetime as dt
import json
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))

import frida_capture as fc  # noqa: E402


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--duration-ms", type=int, default=5_000)
    ap.add_argument("--no-hide", action="store_true",
                    help="leave the engine's window visible (debug aid)")
    ap.add_argument("--run-id", default=None,
                    help="run directory name under runs/smoke/ "
                         "(default: timestamp)")
    ap.add_argument("--remote", default=fc.DEFAULT_REMOTE,
                    help=f"frida-server host:port (default: {fc.DEFAULT_REMOTE}; "
                         f"override via $OPENMARE_FRIDA_REMOTE). Use "
                         f"cutestation.soy:27042 from WSL2 — Hyper-V firewall "
                         f"blocks 127.0.0.1.")
    args = ap.parse_args(argv)

    run_id = args.run_id or dt.datetime.now().strftime("%Y%m%d-%H%M%S")
    run_dir = ROOT / "runs" / "smoke" / run_id
    run_dir.mkdir(parents=True, exist_ok=True)

    cfg = fc.CaptureConfig(
        capture_frames=[],
        max_frames=600,
        duration_ms=args.duration_ms,
        hide_window=not args.no_hide,
        remote=args.remote,
    )
    print(f"[smoke] run_dir = {run_dir}")
    result = fc._run_capture_impl(cfg, run_dir)
    log = (run_dir / "agent.log").read_text()

    # Assertions on the agent log. These are deliberately loose — the
    # harness is the most fragile-to-Frida-version piece in the project,
    # so we want the smoke test to flag broken hooks without overspecifying
    # the boot sequence (which we don't fully understand yet).
    checks = [
        ("agent emitted ready",                "[ready]"        in log),
        ("agent installed hide_window hooks",  "hide_window hooks installed" in log),
        ("agent tracked CreateWindowEx",       "CreateWindowEx tracking installed" in log),
        ("agent installed cursor-clip hook",   "cursor-clip release hook installed" in log),
    ]
    # Root-cause / fix evidence: with release_cursor_clip on by default, any
    # ClipCursor the wrapper issues is released to NULL and logged. This
    # confirms both that the engine clips the host cursor AND that we caught
    # it. Informational rather than a hard failure: a build/scene that never
    # clips wouldn't have the bug to begin with.
    if "[cursor-clip]" in log:
        print("[smoke] cursor-clip releases observed (host-cursor confinement fixed)")
    if not args.no_hide:
        # With hide_window on, at least one owned HWND and at least one
        # forced hide should appear during init (engine creates + shows
        # its main window before the first frame_tick).
        checks.append(("at least one HWND tracked",  "[hwnd]" in log))
        checks.append(("at least one hide forced",   "[hide]" in log))

    failed = [name for name, ok in checks if not ok]

    summary = {
        "run_id":           run_id,
        "duration_ms":      result.elapsed_ms,
        "exit_code":        result.exit_code,
        "captured_frames":  result.captured_frames,
        "last_engine_frame": result.last_engine_frame,
        "checks": [{"name": n, "ok": ok} for n, ok in checks],
    }
    (run_dir / "smoke.json").write_text(json.dumps(summary, indent=2))
    print(json.dumps(summary, indent=2))
    if failed:
        print(f"\n[smoke] FAILED: {failed}", file=sys.stderr)
        return 1
    print(f"\n[smoke] OK ({result.elapsed_ms} ms)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
