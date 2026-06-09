"""model/spec.py — the session SPEC (OpenMare v1's working-trace stand-in).

openrecet's studio embeds the capture window as ops in an editable working
trace; OpenMare's raw window-message traces can't carry ops (plan §"v1 trick"),
so each session keeps a spec.json describing the scenario:

    {
      "trace": "traces/new_game.jsonl",   // retail input replay (null = idle boot)
      "window": {"anchor": "INGAME", "start": 0, "count": 24, "stride": 4},
      "port":   {"args": ["--render-town"], "forced_state": true,
                  "frames": null, "timeout_ms": null},
      "retail": {"resolution": [1280, 1024], "max_frames": 1200,
                  "duration_ceiling_ms": 180000, "force_windowed": true},
      "rng_seed": null,
      "amp": 6.0
    }

The window expands to one `--capture-at-anchor ANCHOR+label` spec per kept
frame (labels = start + i*stride), which both targets already implement — the
anchor-relative LABEL is the shared coordinate (openrecet's frames[0] +
k*cadence contract, verbatim). `port.forced_state` marks the port side as
*jumped* to the state via args (e.g. --render-town) rather than having
replayed there — surfaced in the manifest, never silent.

When the port gains native trace replay (plan S3) the spec migrates into trace
ops and this module shrinks to the window math.
"""
from __future__ import annotations

import json
from dataclasses import dataclass, field
from pathlib import Path

from ..paths import ROOT, SPEC_ROOT

ANCHORS = ("MAIN_MENU", "SUBSCREEN", "INGAME")   # the port-side anchor vocabulary


@dataclass
class Window:
    anchor: str = "MAIN_MENU"
    start: int = 0          # first label (frames after the anchor firing)
    count: int = 24         # kept frames
    stride: int = 1         # 1 = dense (DRILL), >1 = coarse OVERVIEW

    @property
    def labels(self) -> list[int]:
        return [self.start + i * self.stride for i in range(self.count)]

    @property
    def last_label(self) -> int:
        return self.start + (self.count - 1) * self.stride

    def cap_specs(self) -> list[dict]:
        """One {name, offset} per kept frame — the repeatable
        --capture-at-anchor lowering both targets consume."""
        return [{"name": self.anchor, "offset": lb} for lb in self.labels]


@dataclass
class Spec:
    path: Path | None = None
    trace: str | None = None             # repo-relative or absolute
    window: Window = field(default_factory=Window)
    port_args: list[str] = field(default_factory=list)
    port_forced_state: bool = False
    port_frames: int | None = None       # None = auto (last_label + margin)
    port_timeout_ms: int | None = None
    # [x, y, w, h] crop applied to the port's captures at collection. The
    # port's secondary is a fixed 1280x1024 today, so menu-phase content sits
    # top-left in an oversized surface (retail's menu surface is a true
    # 800x600) — a REAL drop-in gap (src/ should mode-set per scene phase like
    # retail); the crop makes the comparison usable until that lands.
    port_crop: tuple[int, int, int, int] | None = None
    retail_resolution: tuple[int, int] | None = None
    retail_max_frames: int = 1200
    retail_duration_ms: int = 180_000
    retail_force_windowed: bool = True
    rng_seed: int | None = None
    amp: float = 6.0
    notes: str = ""

    @classmethod
    def from_dict(cls, d: dict, path: Path | None = None) -> "Spec":
        w = d.get("window") or {}
        win = Window(anchor=str(w.get("anchor", "MAIN_MENU")),
                     start=int(w.get("start", 0)),
                     count=int(w.get("count", 24)),
                     stride=max(1, int(w.get("stride", 1))))
        if win.anchor not in ANCHORS:
            raise ValueError(f"spec window.anchor {win.anchor!r} not in {ANCHORS}")
        p = d.get("port") or {}
        r = d.get("retail") or {}
        res = r.get("resolution")
        crop = p.get("crop")
        return cls(
            path=path,
            trace=d.get("trace"),
            window=win,
            port_args=[str(a) for a in (p.get("args") or [])],
            port_forced_state=bool(p.get("forced_state", False)),
            port_frames=(int(p["frames"]) if p.get("frames") else None),
            port_timeout_ms=(int(p["timeout_ms"]) if p.get("timeout_ms") else None),
            port_crop=(tuple(int(v) for v in crop) if crop else None),
            retail_resolution=(int(res[0]), int(res[1])) if res else None,
            retail_max_frames=int(r.get("max_frames", 1200)),
            retail_duration_ms=int(r.get("duration_ceiling_ms", 180_000)),
            retail_force_windowed=bool(r.get("force_windowed", True)),
            rng_seed=(int(d["rng_seed"]) if d.get("rng_seed") is not None else None),
            amp=float(d.get("amp", 6.0)),
            notes=str(d.get("notes", "")),
        )

    def to_dict(self) -> dict:
        return {
            "trace": self.trace,
            "window": {"anchor": self.window.anchor, "start": self.window.start,
                       "count": self.window.count, "stride": self.window.stride},
            "port": {"args": self.port_args, "forced_state": self.port_forced_state,
                     "frames": self.port_frames, "timeout_ms": self.port_timeout_ms,
                     "crop": (list(self.port_crop) if self.port_crop else None)},
            "retail": {"resolution": (list(self.retail_resolution)
                                      if self.retail_resolution else None),
                       "max_frames": self.retail_max_frames,
                       "duration_ceiling_ms": self.retail_duration_ms,
                       "force_windowed": self.retail_force_windowed},
            "rng_seed": self.rng_seed,
            "amp": self.amp,
            "notes": self.notes,
        }

    def resolve_trace(self) -> Path | None:
        """The retail input trace as an absolute path (None = idle boot)."""
        if not self.trace:
            return None
        p = Path(self.trace)
        if not p.is_absolute():
            p = ROOT / p
        if not p.exists():
            raise SystemExit(f"trace_studio: spec trace not found: {p}")
        return p


def spec_from_recording(trace_path: Path) -> Spec:
    """Synthesize a default spec for a RAW RECORDING (the studio's record→view
    flow): replay the recording on retail, window at the LAST anchor the
    recording entered (the scene the user ended in — what they recorded to look
    at), dense 24 frames. The port gets NO forced args: if it can't reach the
    anchor it captures 0 and the verdict says so honestly; edit the session's
    spec.json (e.g. add --render-town + forced_state for INGAME) to force."""
    from . import ops as ops_mod
    anchor = "MAIN_MENU"
    sidecar = trace_path.with_name(f"{trace_path.stem}.anchors.jsonl")
    firings = ops_mod.read_anchor_stream(sidecar)
    if firings:
        anchor = firings[-1]["anchor"]
    extent = ops_mod.trace_extent(trace_path) or 600
    return Spec(
        trace=str(trace_path),
        window=Window(anchor=anchor, start=0, count=24, stride=1),
        retail_max_frames=extent + 400,
        notes=f"auto spec from recording {trace_path.name} (last anchor {anchor})",
    )


def resolve_spec(arg: str) -> Path:
    """A spec file path, or a name → tests/studio/<name>.spec.json."""
    p = Path(arg)
    if p.exists():
        return p.resolve()
    cand = SPEC_ROOT / f"{arg}.spec.json"
    if cand.exists():
        return cand.resolve()
    raise SystemExit(f"trace_studio: no spec file or tests/studio name {arg!r} "
                     f"(want a spec.json path or tests/studio/<name>.spec.json)")


def load_spec(path: Path) -> Spec:
    try:
        d = json.loads(Path(path).read_text())
    except json.JSONDecodeError as e:
        raise SystemExit(f"trace_studio: bad spec {path}: {e}")
    return Spec.from_dict(d, path=Path(path))


def write_spec(spec: Spec, path: Path) -> None:
    Path(path).write_text(json.dumps(spec.to_dict(), indent=2) + "\n")
