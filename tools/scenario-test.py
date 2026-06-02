#!/usr/bin/env python3
"""
tools/scenario-test.py — OpenMare scenario regression harness + ground-truth
gallery.

Mirrors openrecet's `tools/scenario-test.py` (the canonical reference) but
adapted to OpenMare's *earlier* stage: the port renders only the title +
main-menu, while new-game / in-game are still retail-only ground truth. So the
default — and only fully-wired — target here is **retail**: the unpacked
`Patrician3.exe` driven through a deterministic input trace via Frida
(`tools/frida_capture.run_capture`), captured at named screen-state **anchors**.

Where openrecet embeds `{capture}` ops in a SEGTRACE and keys goldens by
capture *order* (`cap_NN`), OpenMare's capture primitive is the standalone
`--capture-at-anchor NAME[+k]` (landed 2026-06-02): a BMP grabbed at the frame
a named anchor (`MAIN_MENU`/`SUBSCREEN`/`INGAME`) is *entered*, plus an optional
`+k`. The scenario lists those specs in `scenario.yaml`; goldens are keyed by
the capture's **artifact name** (`anchor_<LABEL>` / `frame_<NNNNN>`), which is
*robust to the run-to-run absolute-frame jitter* that openrecet's cap-index
works around — the anchor label is a stable key by construction.

Layout:

    tests/scenarios/<name>/
        scenario.yaml          # description, trace, captures, max_frames, ...
        golden-retail/         # retail ground-truth, populated by --bless
            anchor_INGAME.bmp
            anchor_SUBSCREEN.bmp
            frame_00120.bmp
            anchors.jsonl       # the resolved anchor transitions (debug)

    runs/scenarios/<name>-retail-<ts>/
        frames/                # captured BMPs (anchor_*/frame_*)
        anchors.jsonl  agent.log  run.json  diff/

scenario.yaml schema (all keys optional except where noted):

    description: "new-game flow: title → Single Player → confirm → in-game"
    trace: new_game.jsonl        # name under traces/ (or a path); omit → idle
    max_frames: 360
    duration_ceiling_ms: 30000
    force_windowed: true         # retail windowed capture (default true)
    captures:
        anchors: [SUBSCREEN, INGAME, "INGAME+5"]   # → --capture-at-anchor
        frames:  [120]                              # → --capture-frames
    targets: [retail]            # default [retail]; "port" reserved (see below)

Usage:
    scenario-test.py                       # run all scenarios, diff vs golden
    scenario-test.py new-game              # one scenario
    scenario-test.py new-game --bless      # (re)generate its retail goldens
    scenario-test.py --gallery             # push every scenario's latest run
                                           #   to the llm-feed as a montage

Exit code: 0 on all-pass (or --bless / --gallery), 1 on any capture mismatch.

Pixel diff (within the retail target) is **bit-exact**, per the harness-roadmap
Phase A decision: same target, same trace, pinned clock → identical bytes. A
mismatched capture additionally emits a red-tinted overlay PNG so the
regression is one Read away. Cross-target (port↔retail) parity is NOT bit-exact
and is deliberately out of scope here until the port grows its own anchorTick
(TAS plan P4 / PROGRESS "next picks"); the `port` target is accepted in the
schema and warned-through so scenarios can declare their eventual shape now.

Run inside `nix develop` (needs frida + PIL/numpy). Frida defaults to the
standing server `cutestation.soy:27042` (WSL2 loopback is firewalled).
"""

from __future__ import annotations

import argparse
import datetime as dt
import hashlib
import json
import subprocess
import sys
import urllib.request
from dataclasses import dataclass, field
from pathlib import Path

import yaml

sys.path.insert(0, str(Path(__file__).resolve().parent))
import frame_io   # noqa: E402 — png-or-bmp frame discovery
import frida_capture  # noqa: E402 — run_capture + parse_anchor_spec

ROOT      = Path(__file__).resolve().parent.parent
SCENARIOS = ROOT / "tests" / "scenarios"
TRACES    = ROOT / "traces"
RUNS_ROOT = ROOT / "runs" / "scenarios"
FEED_PY   = Path("/opt/src/llm-feed/feed.py")
FEED_URL  = "http://localhost:8777"

TARGETS = ("retail", "port", "both")


# ─── helpers ──────────────────────────────────────────────────────────────


def sha256(p: Path) -> str:
    h = hashlib.sha256()
    with p.open("rb") as f:
        for chunk in iter(lambda: f.read(1 << 16), b""):
            h.update(chunk)
    return h.hexdigest()


def golden_subdir(target: str) -> str:
    return f"golden-{target}"


def anchor_label(spec: dict) -> str:
    """Artifact label the agent writes for one anchor spec — must match
    openmare-agent.js's `anchor_<label>.bmp` naming (NAME or NAME+k)."""
    off = int(spec.get("offset", 0))
    return spec["name"] if off == 0 else f"{spec['name']}+{off}"


# ─── scenario spec ──────────────────────────────────────────────────────────


@dataclass
class Scenario:
    name: str
    path: Path
    description: str = ""
    trace: Path | None = None
    max_frames: int = 360
    duration_ceiling_ms: int = 30_000
    force_windowed: bool = True
    rng_seed: int | None = None     # pin engine CRT srand → deterministic in-game
    anchors: list[dict] = field(default_factory=list)   # [{name, offset}]
    frames: list[int] = field(default_factory=list)      # absolute capture frames
    targets: list[str] = field(default_factory=lambda: ["retail"])
    # Capture labels (anchor label or `frame_NNNNN`) that are VISUAL-REFERENCE
    # only: blessed + montaged as ground truth, but NOT bit-exact-gated. For
    # animated states (the in-game harbor scene drifts ~88k px run-to-run — the
    # engine RNG/scene clock isn't pinned by the current Frida harness), a
    # bit-exact diff is noise. Static screens (title, the new-game setup page)
    # stay gated. See PROGRESS / engine-quirks: "in-game scenes non-deterministic
    # under the harness".
    reference: list[str] = field(default_factory=list)

    @classmethod
    def load(cls, scen_path: Path) -> "Scenario":
        if not scen_path.is_dir():
            raise SystemExit(f"scenario dir missing: {scen_path}")
        yaml_path = scen_path / "scenario.yaml"
        if not yaml_path.exists():
            raise SystemExit(f"scenario.yaml missing in {scen_path}")
        data = yaml.safe_load(yaml_path.read_text()) or {}

        trace = None
        if data.get("trace"):
            t = Path(str(data["trace"]))
            # Bare name → resolve under traces/; an explicit path is used as-is.
            trace = t if t.is_absolute() or t.parent != Path(".") else TRACES / t
            if not trace.exists():
                raise SystemExit(
                    f"scenario '{scen_path.name}': trace not found: {trace}")

        cap = data.get("captures", {}) or {}
        anchors: list[dict] = []
        for spec in cap.get("anchors", []) or []:
            try:
                anchors.append(frida_capture.parse_anchor_spec(spec))
            except ValueError as e:
                raise SystemExit(
                    f"scenario '{scen_path.name}': bad anchor {spec!r}: {e}")
        frames = [int(x) for x in (cap.get("frames", []) or [])]
        reference = [str(x) for x in (cap.get("reference", []) or [])]
        rng_seed = data.get("rng_seed")
        rng_seed = int(rng_seed) if rng_seed is not None else None

        targets = [str(t).lower() for t in (data.get("targets") or ["retail"])]
        for t in targets:
            if t not in ("retail", "port"):
                raise SystemExit(
                    f"scenario '{scen_path.name}': unknown target {t!r} "
                    f"(want retail / port)")

        return cls(
            name=scen_path.name,
            path=scen_path,
            description=str(data.get("description", "")),
            trace=trace,
            max_frames=int(data.get("max_frames", 360)),
            duration_ceiling_ms=int(data.get("duration_ceiling_ms", 30_000)),
            force_windowed=bool(data.get("force_windowed", True)),
            rng_seed=rng_seed,
            anchors=anchors,
            frames=frames,
            targets=targets,
            reference=reference,
        )

    def expected_stems(self) -> list[str]:
        """Artifact stems this scenario should produce, in spec order:
        `anchor_<LABEL>` for each anchor, `frame_<NNNNN>` for each frame."""
        stems = [f"anchor_{anchor_label(a)}" for a in self.anchors]
        stems += [f"frame_{f:05d}" for f in self.frames]
        return stems

    def is_reference(self, stem: str) -> bool:
        """True if `stem` (anchor_<LABEL> / frame_<NNNNN>) is visual-reference
        only (not bit-exact-gated). Matches a reference entry against either the
        bare label (`INGAME`, `INGAME+5`), the full stem, or a frame number."""
        label = stem[len("anchor_"):] if stem.startswith("anchor_") else stem
        for r in self.reference:
            if r in (stem, label) or f"frame_{r}" == stem or \
               (r.isdigit() and stem == f"frame_{int(r):05d}"):
                return True
        return False


def discover_all() -> list[Path]:
    if not SCENARIOS.is_dir():
        return []
    return sorted(p for p in SCENARIOS.iterdir()
                  if p.is_dir() and (p / "scenario.yaml").exists())


# ─── runner ─────────────────────────────────────────────────────────────────


def run_retail(scen: Scenario, run_dir: Path, remote: str, *,
               turbo: bool, silent_audio: bool) -> dict:
    """Drive the retail exe through this scenario via Frida; capture the
    declared anchors + absolute frames into run_dir/frames/."""
    run_dir.mkdir(parents=True, exist_ok=True)
    return frida_capture.run_capture(
        scen, run_dir,
        remote=remote,
        input_trace_path=scen.trace,
        force_input=scen.trace is not None,
        hide_window=True,
        force_windowed=scen.force_windowed,
        turbo=turbo,
        silent_audio=silent_audio,
        # anchor_trace=True so anchors.jsonl is always written next to the
        # captures — the alignment/debug record, and what bless persists.
        anchor_trace=True,
        capture_at_anchor=scen.anchors,
        # Pin the engine RNG when the scenario asks for it → deterministic
        # in-game captures (else srand(timeGetTime()) drifts them run-to-run).
        rng_seed=scen.rng_seed,
    )


# ─── diff / bless ────────────────────────────────────────────────────────────


def _red_tint_overlay(golden_rgb, new_rgb, threshold: int = 1):
    """(overlay_rgb, mask): pixels with |new-golden| >= threshold tinted red."""
    import numpy as np
    diff = new_rgb.astype("int16") - golden_rgb.astype("int16")
    mask = np.abs(diff).max(axis=2) >= threshold
    out = new_rgb.copy()
    if mask.any():
        red = np.array([255, 0, 0], dtype="int16")
        out[mask] = ((out[mask].astype("int16") + red) // 2).astype("uint8")
    return out, mask


def diff_against_golden(scen: Scenario, run_dir: Path, target: str) -> tuple[int, int]:
    """Bit-exact per-capture diff vs golden-<target>/. Returns (pass, fail).

    Each expected capture is matched to its golden by artifact name (anchor
    label / absolute frame), NOT by position — so a missing capture on a flaky
    run is flagged as that specific anchor, not silently shifted. Mismatches
    emit a red-tint overlay under run_dir/diff/."""
    import numpy as np
    from PIL import Image

    golden_dir = scen.path / golden_subdir(target)
    expected = scen.expected_stems()
    if not golden_dir.is_dir():
        print(f"  [{target}] no golden dir at {golden_dir.relative_to(ROOT)} "
              f"— re-run with --bless to create one.")
        return 0, len(expected)

    diff_dir = run_dir / "diff"
    diff_dir.mkdir(exist_ok=True)
    frames_dir = run_dir / "frames"

    passed = failed = 0
    for stem in expected:
        ref = scen.is_reference(stem)
        tag = "ref " if ref else ""        # reference captures never gate pass/fail
        new_p = frame_io.frame_path(frames_dir, stem)
        gld_p = frame_io.frame_path(golden_dir, stem)

        if new_p is None:
            # A missing capture is a real failure even for reference states —
            # it means the trace didn't reach that anchor this run.
            print(f"  {'MISS' if ref else 'FAIL'} {stem}: not captured "
                  f"({'golden present' if gld_p else 'no golden either'})")
            failed += 1
            continue
        if gld_p is None:
            if ref:
                print(f"  ref  {stem}: captured, no golden yet — bless to record")
                continue
            print(f"  FAIL {stem}: captured ({new_p.name}) but no golden — bless it")
            failed += 1
            continue
        if sha256(new_p) == sha256(gld_p):
            print(f"  {tag}pass {stem}" if not ref else f"  ref  {stem}: bit-identical")
            passed += not ref
            continue

        new_img = Image.open(new_p).convert("RGB")
        gld_img = Image.open(gld_p).convert("RGB")
        if new_img.size != gld_img.size:
            print(f"  {'MISS' if ref else 'FAIL'} {stem}: size {new_img.size} "
                  f"vs golden {gld_img.size}")
            failed += 1
            continue
        overlay, mask = _red_tint_overlay(np.asarray(gld_img), np.asarray(new_img))
        diff_px = int(mask.sum())
        if diff_px == 0:
            # sha differed only via re-encode; pixels identical.
            print(f"  ref  {stem}: identical pixels" if ref
                  else f"  pass {stem} (identical pixels, re-encoded)")
            passed += not ref
            continue
        out = diff_dir / f"{stem}.png"
        Image.fromarray(overlay).save(out)
        if ref:
            # Animated / unpinned-RNG state: drift is expected. Report the
            # magnitude (it's a useful determinism signal) but don't fail.
            print(f"  ref  {stem}: {diff_px} px drift vs golden "
                  f"→ {out.relative_to(ROOT)}")
            continue
        print(f"  FAIL {stem}: {diff_px} px differ → {out.relative_to(ROOT)}")
        failed += 1
    return passed, failed


def bless(scen: Scenario, run_dir: Path, target: str) -> int:
    """Copy this run's expected captures (+ anchors.jsonl) into golden-<target>/,
    wiping stale captures first so a thinner run doesn't leave orphans."""
    import shutil
    golden_dir = scen.path / golden_subdir(target)
    golden_dir.mkdir(parents=True, exist_ok=True)
    for stale in list(golden_dir.glob("anchor_*")) + list(golden_dir.glob("frame_*")):
        stale.unlink()

    frames_dir = run_dir / "frames"
    copied = missing = 0
    for stem in scen.expected_stems():
        src = frame_io.frame_path(frames_dir, stem)
        if src is None:
            print(f"  bless: WARNING — capture missing, skipped: {stem}")
            missing += 1
            continue
        shutil.copyfile(src, golden_dir / src.name)
        copied += 1

    anchors_src = run_dir / "anchors.jsonl"
    if anchors_src.exists():
        shutil.copyfile(anchors_src, golden_dir / "anchors.jsonl")

    note = f" ({missing} missing)" if missing else ""
    print(f"  blessed: {copied} capture(s) → {golden_dir.relative_to(ROOT)}{note}")
    return copied


# ─── feed gallery ────────────────────────────────────────────────────────────


def _feed_up() -> bool:
    try:
        with urllib.request.urlopen(f"{FEED_URL}/healthz", timeout=2) as r:
            return r.status == 200
    except Exception:
        return False


def push_gallery(scen: Scenario, run_dir: Path, target: str) -> None:
    """Push this scenario run's captured states to the llm-feed as a labelled
    montage — the OpenMare-stage 'comparison gallery': a browsable atlas of the
    ground-truth screen states the trace walked through, into which port frames
    drop once the port grows its own anchorTick. Best-effort; silent no-op if
    the feed is down or feed.py is missing."""
    if not FEED_PY.is_file() or not _feed_up():
        return
    frames_dir = run_dir / "frames"
    if not frame_io.frame_glob(frames_dir, "anchor_") and \
       not frame_io.frame_glob(frames_dir, "frame_"):
        return
    title = f"{scen.name} · {target} ground truth"
    note = scen.description or f"{len(scen.expected_stems())} captured state(s)"
    try:
        subprocess.run(
            [sys.executable, str(FEED_PY), "montage",
             "--frames-dir", str(frames_dir),
             "--glob", "*.bmp",
             "--title", title, "--note", note],
            timeout=120, check=False,
        )
    except Exception as e:  # noqa: BLE001
        print(f"  feed push skipped: {e}")


def push_reference_diffs(scen: Scenario, run_dir: Path, target: str) -> None:
    """Push golden-vs-run click-to-reveal diff atlases for this scenario's
    REFERENCE captures (the in-game states that aren't bit-gated) to the feed.

    Even though the tree-sway drift is expected noise (see new-game's
    scenario.yaml / findings/determinism.md), the diff is the cheapest way to
    catch the discrepancies that AREN'T trees — a missing building, a wrong HUD
    value, a shifted camera. So every diff run still surfaces the in-game delta
    on the feed; you just read past the trees. Best-effort; no-op if the feed is
    down, comparison_page is unavailable, or there's no golden to compare to."""
    if not FEED_PY.is_file() or not _feed_up():
        return
    ref_stems = [s for s in scen.expected_stems() if scen.is_reference(s)]
    if not ref_stems:
        return
    try:
        import tempfile
        import comparison_page as cp
    except Exception:
        return
    golden_dir = scen.path / golden_subdir(target)
    frames_dir = run_dir / "frames"
    dest = Path(tempfile.mkdtemp(prefix="scenref_"))
    panels = []
    for stem in ref_stems:
        gld = frame_io.frame_path(golden_dir, stem)
        new = frame_io.frame_path(frames_dir, stem)
        if gld is None or new is None:
            continue
        label = stem[len("anchor_"):] if stem.startswith("anchor_") else stem
        atlas = dest / f"atlas_{label}.png"
        meta = cp.build_capture_atlas(gld, new, atlas, label)
        if meta is None:
            continue
        panels.append({"atlas": str(atlas), "label": meta["label"],
                       "row0_pct": meta["row0_pct"], "total_pct": meta["total_pct"],
                       "differ_px": meta["differ_px"], "meanabs": meta["meanabs"]})
    if not panels:
        return
    spec = {
        "title": f"{scen.name} · {target} in-game diff (golden | run)",
        "note": "trees drift per-launch (expected, ignore); scan for OTHER "
                "discrepancies — buildings, HUD, camera.",
        "left_label": "golden", "right_label": "run", "panels": panels,
    }
    spec_path = dest / "spec.json"
    spec_path.write_text(json.dumps(spec))
    try:
        subprocess.run(
            [sys.executable, str(FEED_PY), "comparison", "--spec", str(spec_path),
             "--title", spec["title"], "--note", spec["note"]],
            timeout=120, check=False,
        )
    except Exception as e:  # noqa: BLE001
        print(f"  reference-diff push skipped: {e}")


# ─── cli ─────────────────────────────────────────────────────────────────────


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(
        description=__doc__,
        formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("scenario", nargs="?",
                    help="scenario name under tests/scenarios/; omit to run all")
    ap.add_argument("--target", choices=TARGETS, default="retail",
                    help="which target to drive (default retail). 'port' is "
                         "schema-accepted but not yet wired — see module docs.")
    ap.add_argument("--bless", action="store_true",
                    help="regenerate golden-<target>/ from this run instead of diffing")
    ap.add_argument("--frida-remote", default=frida_capture.DEFAULT_REMOTE,
                    help="frida-server host:port (default %(default)s)")
    ap.add_argument("--run-dir-root", type=Path, default=RUNS_ROOT,
                    help="where per-scenario run artifacts land (default runs/scenarios/)")
    ap.add_argument("--turbo", action=argparse.BooleanOptionalAction, default=True,
                    help="bypass the 60 FPS limiter for fast capture (default on)")
    ap.add_argument("--silent-audio", action=argparse.BooleanOptionalAction,
                    default=True, help="clamp audio to silent (default on)")
    ap.add_argument("--no-feed", action="store_true",
                    help="don't push the captured states to the llm-feed gallery")
    ap.add_argument("--gallery", action="store_true",
                    help="don't run anything — just (re)push each scenario's "
                         "LATEST run-dir captures to the feed and exit")
    args = ap.parse_args(argv)

    if args.scenario:
        sp = SCENARIOS / args.scenario
        if not sp.is_dir():
            raise SystemExit(f"unknown scenario: {args.scenario}")
        scen_paths = [sp]
    else:
        scen_paths = discover_all()
        if not scen_paths:
            print("no scenarios under tests/scenarios/")
            return 0

    if args.gallery:
        return _gallery_only(scen_paths, args.run_dir_root, args.target)

    targets = ("retail", "port") if args.target == "both" else (args.target,)
    if "port" in targets:
        print("warning: --target port is not yet wired (port lacks anchorTick / "
              "input replay); skipping its captures. See module docstring.")
        targets = tuple(t for t in targets if t != "port")
        if not targets:
            return 0

    rid = dt.datetime.now(dt.timezone.utc).strftime("%Y%m%dT%H%M%SZ")
    total_pass = total_fail = 0
    for sp in scen_paths:
        scen = Scenario.load(sp)
        print(f"\n# scenario: {scen.name}")
        if scen.description:
            print(f"  desc: {scen.description}")
        if scen.trace:
            print(f"  trace: {scen.trace.relative_to(ROOT) if scen.trace.is_relative_to(ROOT) else scen.trace}")
        print(f"  captures: {', '.join(scen.expected_stems()) or '(none)'}")

        for target in targets:
            if target not in scen.targets:
                print(f"  [{target}] scenario does not declare this target — skipped")
                continue
            run_dir = args.run_dir_root / f"{scen.name}-{target}-{rid}"
            if target == "retail":
                meta = run_retail(scen, run_dir, args.frida_remote,
                                  turbo=args.turbo, silent_audio=args.silent_audio)
            else:
                continue  # unreachable: port filtered above
            got = len(frame_io.frame_glob(run_dir / "frames", "anchor_")) + \
                  len(frame_io.frame_glob(run_dir / "frames", "frame_"))
            print(f"  [{target}] exit={meta.get('exit_code')} "
                  f"elapsed_ms={meta.get('elapsed_ms')} "
                  f"captured={got}/{len(scen.expected_stems())} "
                  f"→ {run_dir.relative_to(ROOT)}")

            if not args.no_feed:
                push_gallery(scen, run_dir, target)

            if args.bless:
                bless(scen, run_dir, target)
                continue
            p, f = diff_against_golden(scen, run_dir, target)
            total_pass += p
            total_fail += f
            # Always surface the in-game (reference) diff on the feed so
            # non-tree discrepancies are spottable, even though the tree drift
            # itself isn't gated.
            if not args.no_feed:
                push_reference_diffs(scen, run_dir, target)

    if args.bless:
        return 0
    print(f"\n{total_pass} passed, {total_fail} failed")
    return 0 if total_fail == 0 else 1


def _latest_run(scen_name: str, target: str, runs_root: Path) -> Path | None:
    if not runs_root.is_dir():
        return None
    cands = sorted(runs_root.glob(f"{scen_name}-{target}-*"))
    return cands[-1] if cands else None


def _gallery_only(scen_paths: list[Path], runs_root: Path, target: str) -> int:
    target = "retail" if target == "both" else target
    if not _feed_up():
        print("gallery: llm-feed is down (no /healthz) — nothing pushed.")
        return 0
    pushed = 0
    for sp in scen_paths:
        scen = Scenario.load(sp)
        run_dir = _latest_run(scen.name, target, runs_root)
        if run_dir is None:
            print(f"  {scen.name}: no {target} run under {runs_root.relative_to(ROOT)} — skipped")
            continue
        push_gallery(scen, run_dir, target)
        print(f"  {scen.name}: pushed {run_dir.relative_to(ROOT)}")
        pushed += 1
    print(f"gallery: {pushed} scenario(s) pushed to {FEED_URL}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
