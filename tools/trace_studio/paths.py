"""trace_studio.paths — shared locations + defaults."""
from __future__ import annotations

import os
import sys
from pathlib import Path

# tools/trace_studio/paths.py → parents[2] = repo root
ROOT = Path(__file__).resolve().parents[2]
TOOLS = ROOT / "tools"
SESS_ROOT = ROOT / "runs" / "trace-studio"
SPEC_ROOT = ROOT / "tests" / "studio"          # canonical session specs (versioned)
WEB_DIR = ROOT / "tools" / "trace_studio_web"
DEFAULT_REMOTE = os.environ.get("OPENMARE_FRIDA_REMOTE", "cutestation.soy:27042")

# The studio wraps sibling tools (frida_capture / pixel_diff / frame_io) as
# libraries — ensure tools/ is importable whenever the package is loaded.
if str(TOOLS) not in sys.path:
    sys.path.insert(0, str(TOOLS))
