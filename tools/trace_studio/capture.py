"""capture.py — the capture orchestrator.

Resolve spec → drive port(+retail) serially → relabel/convert frames → diff per
label → encode scrub videos → anchor-parity verdict → v2 segmented session.json.

Keeps openrecet's v2 manifest schema (and so its SPA contract) verbatim:
frame FILES on both sides + the diff are named by the anchor-relative LABEL
(= window.start + k*stride for viewer ordinal k); diff.per_frame[].frame is the
label; the timeline carries cadence per gameplay segment. OpenMare deltas: the
capture window comes from the session's spec.json (no working trace until S3),
the port side may be a FORCED STATE (spec port.args), drives are serial (shared
<gamedir>/grabs/), and the verdict is anchor parity (call-trace verdict = S4).
"""
from __future__ import annotations

import datetime as dt
import json
import shutil
from dataclasses import dataclass
from pathlib import Path

from .analysis import pixeldiff, verdict as verdict_mod
from .drive import caps as caps_mod, runner
from .model import ops, session as sess_mod, spec as spec_mod, timeline as tl_mod
from .paths import DEFAULT_REMOTE, SESS_ROOT
from .transport import convert, encode


def _log(msg: str) -> None:
    print(f"trace_studio: {msg}", flush=True)


@dataclass
class CaptureConfig:
    spec: str                            # spec path / tests/studio name / session dir
    session: str | None = None
    target: str = "both"                 # both | openmare
    caprange: str | None = None          # "START,COUNT" window override (drill)
    capstride: int | None = None         # stride override (drill passes 1)
    remote: str = DEFAULT_REMOTE
    only: str = "both"                   # both | port | retail
    amp: float | None = None


def _looks_like_recording(path: Path) -> bool:
    """A raw message trace (recorder output): first JSON row has frame+msg."""
    try:
        for ln in path.read_text().splitlines()[:5]:
            s = ln.strip()
            if not s or s.startswith("#"):
                continue
            o = json.loads(s)
            return isinstance(o, dict) and "frame" in o and "msg" in o
    except (OSError, json.JSONDecodeError):
        pass
    return False


def run_capture(cfg: CaptureConfig) -> int:
    spec_path = spec_mod.resolve_spec(cfg.spec)
    if _looks_like_recording(spec_path):
        # The record→view flow hands us a raw recording, not a spec: synthesize
        # one (window at the recording's last-entered anchor; see model/spec).
        spec = spec_mod.spec_from_recording(spec_path)
        _log(f"raw recording → auto spec: window {spec.window.anchor}"
             f"+[0..{spec.window.last_label}] (edit the session's spec.json "
             f"to adjust)")
    else:
        spec = spec_mod.load_spec(spec_path)

    # Window overrides (the drill path): a sub-window at dense cadence.
    if cfg.caprange:
        s, c = cfg.caprange.split(",")
        spec.window.start, spec.window.count = int(s), int(c)
    if cfg.capstride is not None:
        spec.window.stride = max(1, int(cfg.capstride))

    sess = cfg.session or (
        spec_path.name.removesuffix(".spec.json").removesuffix(".json")
        + f"-{dt.datetime.now():%Y%m%d-%H%M%S}")
    sess_dir = SESS_ROOT / sess
    port_dir = sess_dir / "port"
    retail_dir = sess_dir / "retail"
    sess_dir.mkdir(parents=True, exist_ok=True)

    # The session's own spec (what recapture re-reads; the SPA edits it).
    own_spec = sess_dir / "spec.json"
    if spec_path.resolve() != own_spec.resolve():
        spec_mod.write_spec(spec, own_spec)

    old_manifest: dict = {}
    if (sess_dir / "session.json").exists():
        try:
            old_manifest = json.loads((sess_dir / "session.json").read_text())
        except Exception:                            # noqa: BLE001
            old_manifest = {}

    # Sidedness: target=="both" wants retail; a session with a cached retail
    # side KEEPS it (a port-only re-run must never silently drop the retail
    # comparison — openrecet's 2026-06-10 lesson, inherited).
    has_cached_retail = any((retail_dir / "frames").glob("frame_*.png"))
    want_retail = cfg.target == "both" or has_cached_retail
    session_target = "both" if want_retail else cfg.target

    run_port = cfg.only in ("both", "port")
    run_retail = want_retail and cfg.only in ("both", "retail")
    keep_retail = want_retail and not run_retail
    if keep_retail:
        _log("--only port: preserving the session's cached retail capture")

    caps = caps_mod.probe(spec_mod.ROOT)
    _log(caps.summary())
    win = spec.window
    if win.count > caps.anchor_slots:
        _log(f"window count {win.count} > exe anchor slots "
             f"{caps.anchor_slots} — clamping (bump ANCHOR_CAP_MAX)")
        win.count = caps.anchor_slots

    # Clear only the side(s) being re-run (+ diff, always rebuilt). Keep marks.
    clear = ((["port"] if run_port else []) +
             (["retail"] if run_retail else []) + ["diff"])
    for sub in clear:
        if (sess_dir / sub).exists():
            shutil.rmtree(sess_dir / sub)
    for stale in ((["port.mp4"] if run_port else []) +
                  (["retail.mp4"] if run_retail else []) +
                  ["diff.mp4", "session.json"]):
        (sess_dir / stale).unlink(missing_ok=True)

    _log(f"session {sess}  window {win.anchor}+[{win.start}"
         f"..{win.last_label}] stride {win.stride} ({win.count} frames)  "
         f"target={cfg.target} only={cfg.only}"
         + ("  [port FORCED STATE]" if spec.port_forced_state else ""))

    result = runner.drive_both(
        spec=spec, port_dir=port_dir, retail_dir=retail_dir,
        run_port=run_port, run_retail=run_retail, remote=cfg.remote)

    # BMP→PNG (both sides; idempotent).
    for sd in (port_dir, retail_dir):
        n_conv = convert.convert_to_png(sd / "frames")
        if n_conv:
            _log(f"converted {n_conv} BMP→PNG in {sd.name}/frames")

    # ── anchor bases (absolute frame the window anchor fired on each side) ───
    port_firings = ops.read_anchor_stream(port_dir / "anchors.jsonl")
    retail_firings = ops.read_anchor_stream(retail_dir / "anchors.jsonl")
    port_anchor_abs = ops.first_firing(port_firings, win.anchor)
    retail_anchor_abs = ops.first_firing(retail_firings, win.anchor)

    amp = cfg.amp if cfg.amp is not None else spec.amp
    manifest: dict = {
        "schema": "trace-studio-v2",
        "session": sess,
        "spec": "spec.json",
        "trace": spec.trace,
        "window": {"anchor": win.anchor, "start": win.start,
                   "count": win.count, "stride": win.stride},
        # openrecet-compat aliases the SPA + drill math read:
        "caprange": [win.start, win.count],
        "stride": win.stride,
        "fps": encode.VIDEO_FPS,
        "amp": amp,
        "target": session_target,
        "port": {"anchor_abs": port_anchor_abs,
                 "base_abs": (None if port_anchor_abs is None
                              else port_anchor_abs + win.start),
                 "forced_state": spec.port_forced_state,
                 "args": spec.port_args,
                 "error": result.get("port_error")},
        "retail": {"anchor_abs": retail_anchor_abs,
                   "base_abs": (None if retail_anchor_abs is None
                                else retail_anchor_abs + win.start),
                   "error": result.get("retail_error")},
        "coords": {"naming": "label", "window_start": win.start,
                   "stride": win.stride, "diff_keyed_by": "label"},
        "videos": {},
        "anchors": {},
        "diff": None,
        "verdict": None,
        "call_trace": False,
    }

    have_retail_frames = ((run_retail or keep_retail)
                          and any((retail_dir / "frames").glob("frame_*.png")))
    if have_retail_frames:
        manifest["diff"] = pixeldiff.build_diff(
            port_dir, retail_dir, sess_dir / "diff" / "frames", amp)

    # encode videos: (re)encode the side(s) we ran; keep the cached otherwise
    if run_port and encode.ffmpeg_encode(port_dir / "frames",
                                         sess_dir / "port.mp4"):
        manifest["videos"]["port"] = "port.mp4"
    elif (sess_dir / "port.mp4").exists():
        manifest["videos"]["port"] = "port.mp4"
    if have_retail_frames:
        if run_retail:
            if encode.ffmpeg_encode(retail_dir / "frames",
                                    sess_dir / "retail.mp4"):
                manifest["videos"]["retail"] = "retail.mp4"
        elif (sess_dir / "retail.mp4").exists():
            manifest["videos"]["retail"] = "retail.mp4"
        if encode.ffmpeg_encode(sess_dir / "diff" / "frames",
                                sess_dir / "diff.mp4"):
            manifest["videos"]["diff"] = "diff.mp4"

    # anchor tracks (rebased to anchor-relative) + raw stream copies.
    if retail_anchor_abs is not None:
        manifest["anchors"]["retail"] = ops.read_anchors(
            retail_dir / "anchors.jsonl", retail_anchor_abs)
    if port_anchor_abs is not None:
        manifest["anchors"]["port"] = ops.read_anchors(
            port_dir / "anchors.jsonl", port_anchor_abs)
    for side, sd in (("port", port_dir), ("retail", retail_dir)):
        a = sd / "anchors.jsonl"
        if a.exists():
            shutil.copy2(a, sess_dir / f"anchors.{side}.jsonl")
            manifest.setdefault("anchor_files", {})[side] = f"anchors.{side}.jsonl"

    # frame counts + range (label space, from the port side)
    def _nums(d: Path) -> list[int]:
        return sorted(int("".join(c for c in p.stem if c.isdigit()))
                      for p in d.glob("frame_*.png"))

    port_nums = _nums(port_dir / "frames")
    n_port = len(port_nums)
    n_retail = len(_nums(retail_dir / "frames"))
    manifest["n_frames"] = n_port
    manifest["n_frames_retail"] = n_retail
    manifest["frame_range"] = ([port_nums[0], port_nums[-1]]
                               if port_nums else [0, 0])

    # Ordinal-pairing guard: both sides must keep the same count.
    if have_retail_frames and n_retail != n_port:
        manifest["kept_count_mismatch"] = {"port": n_port, "retail": n_retail}
        _log(f"WARNING kept-count MISMATCH port={n_port} retail={n_retail} — "
             f"ordinal pairing unreliable (a side missed window frames; check "
             f"max_frames vs the anchor firing + last label)")
    elif have_retail_frames:
        _log(f"kept-count parity OK: port == retail == {n_port}"
             + (f" (stride {win.stride})" if win.stride > 1 else ""))

    # anchor-parity verdict (v1's stand-in for the call-trace verdict)
    manifest["verdict"] = verdict_mod.run_verdict(
        port_dir, retail_dir, window_anchor=win.anchor,
        n_port=n_port, n_retail=n_retail,
        forced_state=spec.port_forced_state)

    errs: list[str] = []
    if run_port and n_port == 0:
        errs.append("port captured 0 frames (anchor never fired or window "
                    "past the run's --frames)")
    if want_retail and not have_retail_frames:
        errs.append("retail captured 0 frames"
                    + (f" ({result['retail_error']})"
                       if result.get("retail_error") else ""))
    if errs:
        manifest["capture_error"] = "; ".join(errs)
        _log("CAPTURE ERROR: " + manifest["capture_error"])

    # ── v2 timeline (no LOADING anchors yet → zero seams, one gameplay) ──────
    timeline = tl_mod.build_timeline(
        port_firings=port_firings, retail_firings=retail_firings,
        n_frames=manifest["n_frames"], frame_range=manifest["frame_range"],
        videos=manifest["videos"], verdict=manifest.get("verdict"),
        state=None, call_trace=False, stride=win.stride)
    manifest = sess_mod.make_v2_manifest(manifest, timeline)

    sess_mod.write_session(sess_dir, manifest)
    _log(f"session.json written → {sess_dir}")
    _log(f"DONE: {n_port} port / {n_retail} retail frames"
         + (f" @ stride {win.stride} (OVERVIEW)" if win.stride > 1 else "")
         + f", videos={list(manifest['videos'])}"
         + (f", verdict exit={manifest['verdict'].get('exit_code')}"
            if manifest.get("verdict", {}).get("available") else ""))
    print(f"\nview it:  nix develop --command python3 tools/trace_studio.py "
          f"serve --session {sess}\n", flush=True)
    return 0
