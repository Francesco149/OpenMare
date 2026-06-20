#!/usr/bin/env bash
# tools/trace_studio_native/install-studio-shortcut.sh — install/refresh the
# "OpenMare Trace Studio" Desktop + Start-Menu shortcuts so ONE click opens the
# native viewer on the CURRENT working trace.
#
# Same shape as OpenSummoners' osr_view + openrecet's trace_studio_v3 launcher —
# a STABLE shortcut over a MUTABLE trace pointer:
#
#   Desktop / Start-Menu "OpenMare Trace Studio.lnk"
#     -> C:\openmare-studio\open-studio.bat
#         reads C:\openmare-studio\studio-current.txt  (line 1 = the viewer argv:
#           "<container>" --gamedir "<game-dir>" --dll ddraw_Dll_orig.dll)
#         -> start C:\openmare-studio\viewer.exe <those args>
#
# `start` launches the viewer as a first-class Windows process (detached from cmd,
# outlives the click, zero WSL-session dependency). The shortcut + batch NEVER
# change; studio_pointer.py keeps studio-current.txt pointed at the latest capture
# (port_capture.py / retail_capture.py call it; or run it by hand). The container
# is referenced over its \\wsl.localhost UNC path, so nothing big is copied to C:\.
#
# viewer.exe is static (-static-libgcc/-libstdc++), so the lone copy on C:\ runs
# standalone; it SetCurrentDirectory's into the game dir and loads the real SGL
# (ddraw_Dll_orig.dll) + assets from there to reconstruct frames on demand.
#
# NB the native viewer is THE studio. The old browser SPA is archived — never wire
# a shortcut at it.
#
# Run from the repo inside the dev shell:
#   nix develop --command bash tools/trace_studio_native/install-studio-shortcut.sh
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$HERE/../.." && pwd)"
STUDIO_DIR="/mnt/c/openmare-studio"
EXE_SRC="$HERE/viewer/viewer.exe"

[ -f "$EXE_SRC" ] || {
    echo "viewer.exe missing ($EXE_SRC) — build it first:" >&2
    echo "  nix develop --command make -C tools/trace_studio_native/viewer" >&2
    exit 1
}

mkdir -p "$STUDIO_DIR"
cp -f "$EXE_SRC" "$STUDIO_DIR/viewer.exe"
echo "[studio-shortcut] copied viewer.exe -> C:\\openmare-studio\\viewer.exe"

# The launcher batch. %~dp0 = this batch's dir (C:\openmare-studio\), so viewer.exe
# + studio-current.txt sit next to it. `start` detaches the viewer.
cat > "$STUDIO_DIR/open-studio.bat" <<'BAT'
@echo off
REM OpenMare Trace Studio launcher. Opens the native viewer on the CURRENT working
REM trace, read from studio-current.txt (line 1 = the viewer argv:
REM   "<container>" --gamedir "<game-dir>" --dll ddraw_Dll_orig.dll).
REM studio_pointer.py rewrites studio-current.txt on every capture, so this batch +
REM the .lnk never change.
setlocal
set "DIR=%~dp0"
REM Pin our own dir as the cwd (a real C:\ path) so `start` never inherits a
REM \\wsl.localhost UNC cwd (which cmd can't use). The .lnk already sets this, but
REM this keeps the batch robust no matter how it's invoked.
cd /d "%DIR%"
if not exist "%DIR%viewer.exe" (
  echo viewer.exe missing in %DIR% -- re-run install-studio-shortcut.sh & timeout /t 8 & exit /b 1
)
set "ARGS="
if exist "%DIR%studio-current.txt" set /p ARGS=<"%DIR%studio-current.txt"
REM `if not defined` (NOT `if "%ARGS%"==""`) — studio-current.txt carries embedded
REM quotes (the game dir has a space), which would unbalance a quoted comparison.
if not defined ARGS (
  echo No current trace yet. Produce a capture first, e.g.:
  echo   nix develop --command python3 tools/trace_studio_native/port_capture.py --session ingame --args --render-town
  echo then point the shortcut at it:
  echo   nix develop --command python3 tools/trace_studio_native/studio_pointer.py runs/trace-studio-native/ingame
  timeout /t 10 & exit /b 1
)
start "OpenMare Trace Studio" "%DIR%viewer.exe" %ARGS%
BAT
echo "[studio-shortcut] wrote C:\\openmare-studio\\open-studio.bat"

# Seed studio-current.txt only if absent/empty (never clobber a live pointer —
# studio_pointer.py owns it). Seed = the newest session that has a container.
if [ -f "$STUDIO_DIR/studio-current.txt" ] && [ -s "$STUDIO_DIR/studio-current.txt" ]; then
    echo "[studio-shortcut] studio-current.txt exists -> $(cat "$STUDIO_DIR/studio-current.txt")"
else
    NEWEST="$(ls -t "$ROOT"/runs/trace-studio-native/*/sgltrace.bin 2>/dev/null | head -1 || true)"
    if [ -n "$NEWEST" ]; then
        python3 "$HERE/studio_pointer.py" "$(dirname "$NEWEST")" \
            || echo "[studio-shortcut] seed failed (run studio_pointer.py by hand)"
    else
        : > "$STUDIO_DIR/studio-current.txt"
        echo "[studio-shortcut] seeded empty studio-current.txt (no capture yet — produce one + run studio_pointer.py)"
    fi
fi

# Create the .lnk shortcuts (Desktop + Start Menu) via PowerShell (WScript.Shell).
# WindowStyle 7 = minimized, so the cmd window that runs the batch doesn't linger.
powershell.exe -NoProfile -Command '
$ws = New-Object -ComObject WScript.Shell
$targets = @(
  (Join-Path $env:USERPROFILE "Desktop\OpenMare Trace Studio.lnk"),
  (Join-Path $env:APPDATA "Microsoft\Windows\Start Menu\Programs\OpenMare Trace Studio.lnk")
)
foreach ($t in $targets) {
  $lnk = $ws.CreateShortcut($t)
  $lnk.TargetPath       = "C:\openmare-studio\open-studio.bat"
  $lnk.WorkingDirectory = "C:\openmare-studio"
  $lnk.IconLocation     = "C:\openmare-studio\viewer.exe,0"
  $lnk.Description       = "Open the OpenMare native trace studio on the current working capture"
  $lnk.WindowStyle       = 7
  $lnk.Save()
  Write-Host "[studio-shortcut] created $t"
}
'
echo "[studio-shortcut] done — click \"OpenMare Trace Studio\" on the Desktop / Start Menu"
