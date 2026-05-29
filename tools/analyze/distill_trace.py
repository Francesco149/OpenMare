#!/usr/bin/env python3
"""
distill_trace.py — reduce a recorded WM_* input trace to the bare-minimum
events that still reproduce the same observable run, verified by turbo
replays.

⚠ DEPENDS ON two infra fixes not yet landed (see docs/findings/main-menu.md
  §"Replay-fidelity blocker"):
    1. Replay must move the physical cursor (SetCursorPos + synthesized
       clicks), not just PostMessage — otherwise MOUSE traces replay as a
       no-op and this tool would "minimise" them to nothing. Keyboard
       traces already work.
    2. --turbo + --capture-frames must capture (currently returns no BMPs).
  The ddmin + signature/oracle logic below is complete and reusable; it
  becomes correct for mouse scenarios once (1) lands. The signature oracle
  can be swapped for a scenario-assertion oracle (the planned check harness)
  by replacing `golden`-equality with "all assertions pass".

Why: `--record-input` traces are dominated by `WM_MOUSEMOVE` (hundreds per
hover sweep). For a scenario-test suite you want the *smallest* trace that
still produces the same on-screen result, so replays are fast and the
fixture documents intent ("click Exit") instead of noise ("317 mouse
moves"). This is delta-debugging: keep deleting events as long as the run's
*signature* is unchanged.

Signature (the definition of "the same things"):
    for each --checkpoint engine-frame F:  md5(the BMP the engine grabbed
        at F)  — or the sentinel ABSENT if the run never reached F
    plus  last_engine_frame  (bucketed)
So a distilled trace that drops the Exit click runs longer and renders the
menu at a late checkpoint the golden run never reached → signature differs
→ the Exit click is kept. Pick checkpoints that straddle every effect you
care about (one before, one after each action; include one past the last
action to pin early-exit).

Every candidate is replayed with --turbo --force-windowed --hide-window
(headless, fast). Replays reuse the already-running frida-server
(`--remote`, no auto-start). Deletion never re-times events, so checkpoint
frame indices stay aligned with the golden run.

Algorithm:
  1. golden = signature(full trace)               (1 replay)
  2. pre-pass seed = all non-move events + the move immediately preceding
     each non-move event + the first/last move.  If its signature == golden,
     start ddmin from this (tiny) seed; else start from the full trace.
  3. ddmin (Zeller) the seed to a 1-minimal subset preserving golden.

Usage:
    nix develop --command python3 tools/analyze/distill_trace.py \\
        tests/traces/mainmenu_hover_exit.jsonl \\
        --out tests/traces/mainmenu_exit.min.jsonl \\
        --checkpoints 300,1640 \\
        --remote cutestation.soy:27042

Output: the minimal JSONL (event lines, original order) + a stderr report of
the reduction ratio and replay count.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import shutil
import sys
import tempfile
from pathlib import Path
from types import SimpleNamespace

ROOT = Path(__file__).resolve().parent.parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import frida_capture as fc  # noqa: E402

WM_MOUSEMOVE = 0x0200
NONMOVE_IS_ANCHOR = True   # clicks / keys / wheel are always candidate-kept first


def load_events(path: Path) -> list[dict]:
    return [json.loads(l) for l in path.read_text().splitlines() if l.strip()]


def write_events(events: list[dict], path: Path) -> None:
    path.write_text("".join(json.dumps(e) + "\n" for e in events))


def _md5(p: Path) -> str:
    return hashlib.md5(p.read_bytes()).hexdigest()[:12]


class Replayer:
    """Replays a candidate event list under turbo and returns its signature.
    Caches signatures by frozenset of kept original-indices so ddmin never
    pays for the same subset twice."""

    def __init__(self, args, checkpoints: list[int]):
        self.args = args
        self.checkpoints = checkpoints
        self.cache: dict[frozenset, tuple] = {}
        self.replays = 0
        self._workdir = Path(tempfile.mkdtemp(prefix="distill-"))

    def cleanup(self):
        shutil.rmtree(self._workdir, ignore_errors=True)

    def signature(self, events: list[dict], keys: frozenset) -> tuple:
        if keys in self.cache:
            return self.cache[keys]
        run_dir = self._workdir / "run"
        if run_dir.exists():
            shutil.rmtree(run_dir)
        run_dir.mkdir(parents=True)
        trace_path = run_dir / "candidate.jsonl"
        write_events(events, trace_path)

        scen = SimpleNamespace(
            name="distill",
            capture_frames=list(self.checkpoints),
            max_frames=self.args.max_frames,
            duration_ceiling_ms=self.args.duration_ms,
        )
        meta = fc.run_capture(
            scen, run_dir,
            remote=self.args.remote,
            auto_start_server=False,
            input_trace_path=trace_path,
            force_input=True,
            hide_window=True,
            turbo=True,
            turbo_step_ms=self.args.turbo_step_ms,
            force_windowed=True,
        )
        self.replays += 1

        frames_dir = run_dir / "frames"
        sig_frames = []
        for cp in self.checkpoints:
            bmp = frames_dir / f"frame_{cp:05d}.bmp"
            sig_frames.append(_md5(bmp) if bmp.exists() else "ABSENT")
        # Bucket last_engine_frame so tiny timing jitter near the ceiling
        # doesn't read as a behavior change.
        lef = int(meta.get("last_engine_frame") or 0)
        sig = (tuple(sig_frames), lef // self.args.frame_bucket)
        self.cache[keys] = sig
        return sig


def ddmin(events_all, idx_subset, replayer, golden):
    """Zeller ddmin over a list of original indices (idx_subset, sorted).
    Predicate: replaying events_all restricted to a subset still yields
    `golden`. Returns a 1-minimal sorted index list."""
    def test(sub_idx):
        sub_idx = sorted(sub_idx)
        keys = frozenset(sub_idx)
        evs = [events_all[i] for i in sub_idx]
        return replayer.signature(evs, keys) == golden

    subset = list(idx_subset)
    n = 2
    while len(subset) >= 2:
        chunk = max(1, len(subset) // n)
        parts = [subset[i:i + chunk] for i in range(0, len(subset), chunk)]
        reduced = False
        # try removing each complement (subset minus one part)
        for i, part in enumerate(parts):
            complement = [x for j, p in enumerate(parts) if j != i for x in p]
            if complement and test(complement):
                subset = complement
                n = max(n - 1, 2)
                reduced = True
                break
        if not reduced:
            if n >= len(subset):
                break
            n = min(len(subset), n * 2)
    return subset


def prepass_seed(events: list[dict]) -> list[int]:
    """Indices of all non-move events + the move immediately preceding each,
    plus the first and last move. A cheap superset of 'what matters'."""
    keep = set()
    n = len(events)
    move_idx = [i for i, e in enumerate(events) if e.get("msg") == WM_MOUSEMOVE]
    if move_idx:
        keep.add(move_idx[0]); keep.add(move_idx[-1])
    for i, e in enumerate(events):
        if e.get("msg") != WM_MOUSEMOVE:
            keep.add(i)
            # nearest preceding move (positions the cursor for this event)
            j = i - 1
            while j >= 0:
                if events[j].get("msg") == WM_MOUSEMOVE:
                    keep.add(j); break
                j -= 1
    return sorted(keep)


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(
        description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("input_jsonl", type=Path)
    ap.add_argument("--out", type=Path, required=True)
    ap.add_argument("--checkpoints", default="",
                    help="comma-separated engine frames to hash; default: a "
                         "spread across the trace + one past the last event")
    ap.add_argument("--remote", default="cutestation.soy:27042")
    ap.add_argument("--max-frames", type=int, default=0,
                    help="0 = auto (last event frame + 200)")
    ap.add_argument("--duration-ms", type=int, default=25000)
    ap.add_argument("--turbo-step-ms", type=int, default=17)
    ap.add_argument("--frame-bucket", type=int, default=50,
                    help="last_engine_frame bucket for the signature")
    ap.add_argument("--no-prepass", action="store_true",
                    help="skip the heuristic seed; ddmin the full trace")
    args = ap.parse_args(argv)

    events = load_events(args.input_jsonl)
    last_frame = max((e.get("frame", 0) for e in events), default=0)
    if args.max_frames == 0:
        args.max_frames = last_frame + 200

    if args.checkpoints:
        checkpoints = [int(x) for x in args.checkpoints.split(",") if x.strip()]
    else:
        # spread of 3 across the trace + one well past the last event (pins
        # early-exit: an effect that quits the app makes this go ABSENT)
        checkpoints = sorted({
            max(1, last_frame // 4),
            max(1, last_frame // 2),
            max(1, (3 * last_frame) // 4),
            last_frame + 100,
        })
    print(f"[distill] {len(events)} events, last frame {last_frame}, "
          f"checkpoints {checkpoints}", file=sys.stderr)

    rep = Replayer(args, checkpoints)
    try:
        golden = rep.signature(events, frozenset(range(len(events))))
        print(f"[distill] golden signature: {golden}", file=sys.stderr)

        all_idx = list(range(len(events)))
        if args.no_prepass:
            seed = all_idx
        else:
            seed = prepass_seed(events)
            ok = rep.signature([events[i] for i in seed], frozenset(seed)) == golden
            print(f"[distill] pre-pass seed = {len(seed)} events, "
                  f"reproduces={ok}", file=sys.stderr)
            if not ok:
                print("[distill] pre-pass insufficient → ddmin full trace "
                      "(slower)", file=sys.stderr)
                seed = all_idx

        minimal = ddmin(events, seed, rep, golden)
        # sanity: confirm the final subset still reproduces
        final_ok = rep.signature(
            [events[i] for i in minimal], frozenset(minimal)) == golden

        write_events([events[i] for i in minimal], args.out)
        kept = [events[i] for i in minimal]
        from collections import Counter
        hist = Counter(e.get("msg_name", e.get("msg")) for e in kept)
        print(f"\n[distill] {len(events)} → {len(minimal)} events "
              f"({100*len(minimal)/max(1,len(events)):.1f}%), "
              f"{rep.replays} replays, reproduces={final_ok}", file=sys.stderr)
        print(f"[distill] kept: {dict(hist)}", file=sys.stderr)
        print(f"[distill] wrote {args.out}", file=sys.stderr)
        return 0 if final_ok else 1
    finally:
        rep.cleanup()


if __name__ == "__main__":
    sys.exit(main())
