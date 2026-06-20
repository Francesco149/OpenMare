#!/usr/bin/env python3
"""studio_pointer.py — keep the "OpenMare Trace Studio" shortcut pointed at the
CURRENT native trace.

The desktop / Start-Menu shortcut (install-studio-shortcut.sh) is STABLE: it runs
C:\\openmare-studio\\open-studio.bat, which reads the viewer args from
C:\\openmare-studio\\studio-current.txt and launches the native viewer.exe on them.
This module rewrites that one-line pointer so the shortcut always opens the latest
working capture — the OpenMare analog of openrecet's orv3 write_current_pointer.

The pointer is the viewer's argv for a session's container:
    "<container-UNC>" --gamedir "<gamedir-win>" --dll ddraw_Dll_orig.dll

NB this is the NATIVE viewer (tools/trace_studio_native/viewer/viewer.exe). The old
browser SPA is archived — do not reference it.

Usage (and from port_capture.py / retail_capture.py after a capture):
    nix develop --command python3 tools/trace_studio_native/studio_pointer.py \
        runs/trace-studio-native/<session>
"""
import os
import subprocess
import sys
from pathlib import Path

STUDIO_DIR = Path("/mnt/c/openmare-studio")
DEFAULT_DLL = "ddraw_Dll_orig.dll"   # the pristine SGL kept beside the staged proxy


def _winpath(p) -> str:
    return subprocess.run(["wslpath", "-w", str(p)], capture_output=True,
                          text=True, check=True).stdout.strip()


def gamedir_win() -> str:
    gd = os.environ.get("OPENMARE_GAME_DIR") or "/mnt/c/GOG Games/Patrician 3"
    return _winpath(gd)


def viewer_args(session_dir, dll: str = DEFAULT_DLL) -> str | None:
    """The one-line viewer argv for <session_dir>/sgltrace.bin, or None if absent."""
    cont = Path(session_dir) / "sgltrace.bin"
    if not cont.exists():
        return None
    return f'"{_winpath(cont)}" --gamedir "{gamedir_win()}" --dll {dll}'


def write_pointer(session_dir, dll: str = DEFAULT_DLL) -> bool:
    """Point the studio shortcut at <session_dir>. Best-effort: returns False (no
    raise) if the container is missing or C:\\ is unavailable, so callers can fire
    it unconditionally at the end of a capture."""
    args = viewer_args(session_dir, dll)
    if args is None:
        return False
    try:
        STUDIO_DIR.mkdir(parents=True, exist_ok=True)
        # No trailing newline — cmd's `set /p` reads line 1 verbatim.
        (STUDIO_DIR / "studio-current.txt").write_text(args, encoding="utf-8")
    except OSError:
        return False
    return True


def main(argv=None) -> int:
    argv = argv if argv is not None else sys.argv[1:]
    if not argv:
        print("usage: studio_pointer.py <session-dir-with-sgltrace.bin>", file=sys.stderr)
        return 2
    if write_pointer(argv[0]):
        print(f"[studio-pointer] {STUDIO_DIR}/studio-current.txt -> "
              f"{(STUDIO_DIR / 'studio-current.txt').read_text()}")
        return 0
    print(f"[studio-pointer] no sgltrace.bin under {argv[0]} (or C:\\ unavailable)",
          file=sys.stderr)
    return 1


if __name__ == "__main__":
    sys.exit(main())
