"""drive/retail.py — drive RETAIL through the same window via frida_capture.

Wraps frida_capture.run_capture (turbo, hidden, silent-audio, force-windowed,
optional input-trace replay + forced resolution) with the window lowered to
repeatable capture_at_anchor specs. The harness sweeps the engine's grabs into
run_dir/frames/anchor_<label>.bmp and writes anchors.jsonl; we rename into the
shared label space (frame_<label:05d>) afterward so both sides pair by name.
"""
from __future__ import annotations

import re
from pathlib import Path

from ..model.spec import Spec


def _log(msg: str) -> None:
    print(f"trace_studio: [retail] {msg}", flush=True)


def _label_of(stem: str, anchor: str) -> int | None:
    m = re.fullmatch(rf"anchor_{re.escape(anchor)}(?:\+(\d+))?", stem)
    if not m:
        return None
    return int(m.group(1) or 0)


def relabel_frames(frames_dir: Path, anchor: str) -> int:
    """anchor_<ANCHOR>+<k>.<ext> → frame_<k:05d>.<ext> (label space). Returns
    the number renamed. Idempotent (already-renamed files don't match)."""
    n = 0
    for p in sorted(Path(frames_dir).glob("anchor_*.*")):
        lb = _label_of(p.stem, anchor)
        if lb is None:
            continue
        p.rename(p.with_name(f"frame_{lb:05d}{p.suffix}"))
        n += 1
    return n


def capture_retail(*, spec: Spec, retail_dir: Path, remote: str,
                   result: dict) -> None:
    import types

    import frida_capture
    retail_dir.mkdir(parents=True, exist_ok=True)
    win = spec.window
    scen = types.SimpleNamespace(
        name="trace-studio",
        capture_frames=[],
        max_frames=int(spec.retail_max_frames),
        duration_ceiling_ms=int(spec.retail_duration_ms),
        rng_seed=spec.rng_seed,
    )
    trace = spec.resolve_trace()
    try:
        meta = frida_capture.run_capture(
            scen, retail_dir,
            remote=remote,
            input_trace_path=trace,
            force_input=trace is not None,
            hide_window=True, turbo=True, silent_audio=True,
            force_windowed=spec.retail_force_windowed,
            force_resolution=spec.retail_resolution,
            anchor_trace=True,                 # → retail_dir/anchors.jsonl
            capture_at_anchor=[
                {"name": c["name"], "offset": c["offset"]}
                for c in win.cap_specs()],
            rng_seed=spec.rng_seed,
        )
        result["retail_meta"] = {k: v for k, v in (meta or {}).items()
                                 if isinstance(v, (str, int, float, bool))}
        n = relabel_frames(retail_dir / "frames", win.anchor)
        result["retail_frames"] = n
        _log(f"collected {n}/{win.count} window frames")
    except Exception as e:                       # noqa: BLE001 — surface, don't crash
        result["retail_error"] = repr(e)
        _log(f"capture FAILED: {e!r}")
