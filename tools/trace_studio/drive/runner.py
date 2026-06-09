"""drive/runner.py — drive the selected side(s), SERIALLY.

openrecet drives port+retail concurrently; OpenMare CANNOT yet: both targets
capture via sgl_GrabScreen into the SAME <gamedir>/grabs/ (the port collects
labelled copies from it; the retail harness sweeps "new BMPs since snapshot"
out of it), so concurrent runs would cross-contaminate the sweep. Port first
(it's seconds — run-openmare rebuilds + runs a few hundred frames), then
retail (the long pole). Revisit if a per-target grab dir lands (engine flag).
"""
from __future__ import annotations

from pathlib import Path

from ..model.spec import Spec
from . import port as port_drive
from . import retail as retail_drive


def drive_both(*, spec: Spec, port_dir: Path, retail_dir: Path,
               run_port: bool, run_retail: bool, remote: str) -> dict:
    result: dict = {}
    if run_port:
        port_drive.capture_port(spec=spec, port_dir=port_dir, result=result)
    if run_retail:
        retail_drive.capture_retail(spec=spec, retail_dir=retail_dir,
                                    remote=remote, result=result)
    return result
