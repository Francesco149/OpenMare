#!/usr/bin/env python3
"""
tools/bisect_call_trace_vas.py — find the maximum subset of engine-proper VAs
that can be Frida-hooked without destabilising the retail engine.

Some engine-proper addresses overlap with MSVC CRT / MFC42 / STL internals
that Frida cannot safely trampoline (allocator re-entry, exception-unwind
paths, TLS thunks, ...). Hooking all ~4k of them at once can kill the engine
on boot, which is why `--call-trace` defaults to a narrow address band
(tools/gen_calltrace_vas.py). This script vets the FULL engine-proper set so
the call-trace diff can cover the whole engine:

  1. Seed = engine-proper non-thunk functions (entry < 0x630000, size >= 5)
     from docs/decompiled/functions.csv — the same set as `gen_calltrace_vas.py
     --all`.
  2. Try to boot retail with the whole active set hooked.
  3. On failure (engine never reaches Present), binary-search to isolate one
     offending VA.
  4. Add it to the exclusion list, retry.
  5. Loop until a boot succeeds with the remaining set.

Progress is written incrementally to
    tools/calltrace_vas_frida_safe.json
so a kill mid-run loses at most one bisection's worth of work (resume with
--resume).

Each test spawns frida_capture.py and waits for the engine to reach Present > 0
(last_engine_frame >= 1). ~15-25s per test; ~12 tests per bad VA. Plan for
~20-30 min on a few-bad-VA case. Needs frida-server reachable (default
cutestation.soy:27042 — see memory reference_frida_remote; WSL2 loopback is
firewalled).
"""

from __future__ import annotations

import argparse
import csv
import json
import os
import re
import subprocess
import sys
import time
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
RUN_BASE = Path("/tmp/openmare-bisect")
OUT_PATH = REPO / "tools" / "calltrace_vas_frida_safe.json"
PROGRESS_PATH = RUN_BASE / "progress.json"
FUNCTIONS_CSV = REPO / "docs" / "decompiled" / "functions.csv"

ENGINE_TAIL_BOUNDARY = 0x630000   # below = engine-proper, above = CRT/MFC/STL tail
MIN_FN_SIZE = 5                    # Frida needs >=5 bytes to place a trampoline
RETAIL_IMAGE = "Patrician3.exe"
DEFAULT_REMOTE = os.environ.get(
    "OPENMARE_FRIDA_REMOTE",
    os.environ.get("OPENRECET_FRIDA_REMOTE", "cutestation.soy:27042"))

DURATION_MS = 8000
SUBPROC_TIMEOUT = 45
MAX_FRAMES = 3


def build_seed() -> list[int]:
    """Engine-proper non-thunk function entry VAs (mirrors gen_calltrace_vas
    --all, plus the >=5-byte size filter Frida needs for a trampoline)."""
    keep: list[int] = []
    with FUNCTIONS_CSV.open() as f:
        for row in csv.DictReader(f):
            try:
                va = int(row["entry"], 16)
                size = int(row["size"])
            except (KeyError, ValueError):
                continue
            if (0x401000 <= va < ENGINE_TAIL_BOUNDARY
                    and size >= MIN_FN_SIZE
                    and row.get("is_thunk", "").strip().lower() != "true"):
                keep.append(va)
    return sorted(set(keep))


_RUN_SEQ = [0]
_FRIDA_DEV = [None]
_REMOTE = [DEFAULT_REMOTE]


def _frida_device():
    """Cached Frida device handle for cleanup kills."""
    if _FRIDA_DEV[0] is None:
        import frida
        dm = frida.get_device_manager()
        try:
            _FRIDA_DEV[0] = dm.add_remote_device(_REMOTE[0])
        except frida.InvalidArgumentError:
            _FRIDA_DEV[0] = dm.get_device(_REMOTE[0])
    return _FRIDA_DEV[0]


def _list_retail_pids() -> set[int]:
    """PIDs of any running Patrician3.exe on the host."""
    try:
        r = subprocess.run(
            ["/mnt/c/Windows/system32/tasklist.exe",
             "/fi", f"imagename eq {RETAIL_IMAGE}",
             "/fo", "csv", "/nh"],
            capture_output=True, text=True, timeout=10)
    except Exception:
        return set()
    pids: set[int] = set()
    for line in r.stdout.splitlines():
        parts = [p.strip('"') for p in line.split(",")]
        if len(parts) >= 2:
            try:
                pids.add(int(parts[1]))
            except ValueError:
                pass
    return pids


def cleanup_stale_retail(label: str = "") -> int:
    """Kill any retail processes left over from prior runs."""
    pids = _list_retail_pids()
    if not pids:
        return 0
    dev = _frida_device()
    n = 0
    for pid in pids:
        try:
            dev.kill(pid)
            n += 1
        except Exception:
            pass
    if n:
        print(f"      cleanup{(' ' + label) if label else ''}: "
              f"killed {n} stale {RETAIL_IMAGE}(s) {sorted(pids)}", flush=True)
    return n


def test_subset(vas: list[int]) -> tuple[bool, str]:
    """True iff retail reached Present > 0 with `vas` hooked."""
    cleanup_stale_retail("pre")

    _RUN_SEQ[0] += 1
    run_id = _RUN_SEQ[0]
    run_dir = RUN_BASE / f"r{run_id:04d}"
    run_dir.mkdir(parents=True, exist_ok=True)
    vas_file = run_dir / "vas.json"
    vas_file.write_text(json.dumps({"count": len(vas), "vas": vas}))

    env = dict(os.environ)
    env["OPENMARE_FRIDA_REMOTE"] = _REMOTE[0]
    cmd = [
        "python3", str(REPO / "tools" / "frida_capture.py"),
        "--run-dir", str(run_dir / "run"),
        "--max-frames", str(MAX_FRAMES),
        "--duration-ms", str(DURATION_MS),
        "--hide-window", "--turbo", "--silent-audio",
        "--call-trace",
        "--call-trace-vas-file", str(vas_file),
        # frame index the run never reaches — keeps onEnter cheap (boot-only test)
        "--call-trace-frames", "99999",
    ]
    try:
        r = subprocess.run(cmd, capture_output=True, text=True,
                           timeout=SUBPROC_TIMEOUT, env=env)
    except subprocess.TimeoutExpired:
        return False, "subprocess_timeout"

    m = re.search(r'"last_engine_frame":\s*(-?\d+)', r.stdout)
    lef = int(m.group(1)) if m else -1
    return lef >= 1, f"last_engine_frame={lef}"


def find_one_bad(vas: list[int]) -> int:
    """Bisect `vas` (known to fail) to one offending VA."""
    lo, hi = 0, len(vas)
    while hi - lo > 1:
        mid = (lo + hi) // 2
        # if the lower half ALONE passes, the bad VA is in the upper half
        ok, info = test_subset(vas[lo:mid])
        print(f"      bisect[{lo}:{mid}] n={mid-lo}: "
              f"{'PASS' if ok else 'FAIL'} ({info})", flush=True)
        if ok:
            lo = mid
        else:
            hi = mid
    return vas[lo]


def save_progress(excluded: list[int], current_active: int,
                  status: str, elapsed_s: float) -> None:
    PROGRESS_PATH.write_text(json.dumps({
        "status":     status,
        "elapsed_s":  round(elapsed_s, 1),
        "excluded":   excluded,
        "n_excluded": len(excluded),
        "n_active":   current_active,
    }, indent=2))


def save_result(seed: list[int], excluded: list[int],
                elapsed_min: float) -> None:
    safe = [v for v in seed if v not in set(excluded)]
    OUT_PATH.write_text(json.dumps({
        "description": ("engine-proper VAs vetted Frida-safe via "
                        "tools/bisect_call_trace_vas.py; feed to "
                        "--call-trace-vas-file for whole-engine call-trace diff"),
        "count":       len(safe),
        "n_excluded":  len(excluded),
        "elapsed_min": round(elapsed_min, 1),
        "vas":         safe,
        "excluded":    sorted(excluded),
    }, indent=2))


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(
        description=__doc__,
        formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--resume", action="store_true",
        help="resume from progress.json (carry forward known-bad VAs)")
    ap.add_argument("--max-bad", type=int, default=30,
        help="give up after isolating this many bad VAs (default 30)")
    ap.add_argument("--remote", default=DEFAULT_REMOTE,
        help=f"frida-server address (default {DEFAULT_REMOTE})")
    args = ap.parse_args(argv)

    _REMOTE[0] = args.remote
    RUN_BASE.mkdir(parents=True, exist_ok=True)
    seed = build_seed()
    print(f"seed engine-proper set: {len(seed)} VAs "
          f"[{seed[0]:#x}..{seed[-1]:#x}] via {args.remote}", flush=True)

    excluded: list[int] = []
    if args.resume and PROGRESS_PATH.exists():
        prev = json.loads(PROGRESS_PATH.read_text())
        excluded = list(prev.get("excluded", []))
        print(f"resume: {len(excluded)} previously-known-bad VAs", flush=True)

    t0 = time.monotonic()

    for round_i in range(args.max_bad + 1):
        active = [v for v in seed if v not in set(excluded)]
        elapsed = time.monotonic() - t0
        save_progress(excluded, len(active), "testing_full", elapsed)
        print(f"\n=== round {round_i}: testing {len(active)} VAs "
              f"(elapsed {elapsed/60:.1f} min) ===", flush=True)

        ok, info = test_subset(active)
        print(f"  full set: {'PASS' if ok else 'FAIL'} ({info})", flush=True)

        if ok:
            elapsed_min = (time.monotonic() - t0) / 60
            save_progress(excluded, len(active), "complete", elapsed)
            save_result(seed, excluded, elapsed_min)
            print(f"\nDONE in {elapsed_min:.1f} min. "
                  f"safe={len(active)} excluded={len(excluded)}", flush=True)
            print(f"wrote {OUT_PATH}", flush=True)
            return 0

        save_progress(excluded, len(active), "bisecting", elapsed)
        bad = find_one_bad(active)
        excluded.append(bad)
        save_progress(excluded, len(active) - 1, "found_bad", elapsed)
        save_result(seed, excluded, (time.monotonic() - t0) / 60)
        print(f"  bad VA isolated: 0x{bad:x} (excluded total: {len(excluded)})",
              flush=True)

    print(f"\nGAVE UP after {args.max_bad} bad VAs identified", flush=True)
    save_result(seed, excluded, (time.monotonic() - t0) / 60)
    return 2


if __name__ == "__main__":
    sys.exit(main())
