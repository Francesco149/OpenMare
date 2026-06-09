#!/usr/bin/env python3
"""tools/trace_studio.py — launcher for the trace_studio package.

The user-facing entry point (so the documented `python3 tools/trace_studio.py …`
command and the server's subprocess spawn have a stable argv shape); all logic
lives in the tools/trace_studio/ package. Mirrors openrecet's launcher.

Run inside `nix develop` (python deps + ffmpeg + frida come from the flake).
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from trace_studio.cli import main  # noqa: E402  (path bootstrap first)

if __name__ == "__main__":
    sys.exit(main())
