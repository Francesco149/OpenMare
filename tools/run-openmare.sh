#!/usr/bin/env bash
# tools/run-openmare.sh — canonical OpenMare dev-loop recipe.
#
# Does, in one step, what the PROGRESS.md 2026-05-24 SGL session recipe
# spelled out by hand:
#   1. Build src/ and tools/launcher/.
#   2. Copy openmare-debug.exe to /tmp/openmare-<pid>.exe so each run
#      gets a fresh PE-image mapping (dodges WSL's image-by-path reuse).
#   3. Exec the launcher to supervise it.  Launcher guarantees the child
#      dies if anything kills us — Job Object with KILL_ON_JOB_CLOSE.
#   4. Clean up the /tmp/openmare-*.exe after.
#
# Run inside `nix develop`.  Defaults match a typical smoke run:
# --hide-window, --frames 200, --timeout-ms 8000.  Override the timeout
# via $OPENMARE_TIMEOUT_MS, the frame count via $OPENMARE_FRAMES, or
# pass extra child args on the command line.
#
# Examples:
#   tools/run-openmare.sh
#   tools/run-openmare.sh --frames 500
#   OPENMARE_TIMEOUT_MS=30000 tools/run-openmare.sh
#   tools/run-openmare.sh -- --no-sgl                 # pass-through args
#
# Run without a frame count (interactive) by setting OPENMARE_FRAMES=0
# AND a generous timeout.  Or invoke the launcher directly for full
# control over flags.

set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"

if ! command -v i686-w64-mingw32-gcc >/dev/null 2>&1; then
    echo "error: mingw32 toolchain not on PATH — are you inside \`nix develop\`?" >&2
    exit 125
fi

TIMEOUT_MS=${OPENMARE_TIMEOUT_MS:-8000}
FRAMES=${OPENMARE_FRAMES:-200}

# All args are pass-through to the child by default.  An optional leading
# `--` is accepted (and stripped) for the symmetry-loving.  We don't have
# wrapper-specific flags right now — knobs live in env vars
# (OPENMARE_TIMEOUT_MS, OPENMARE_FRAMES).
if [[ "${1:-}" == "--" ]]; then shift; fi
extra=("$@")

# If the child argv already specifies --frames, skip our default frame
# cap so the user's choice wins.  (Otherwise we'd pass `--frames 200`
# AND `--frames N` and the engine would parse only the first.)
user_set_frames=0
for a in "${extra[@]}"; do
    if [[ "$a" == --frames || "$a" == "--frames="* ]]; then user_set_frames=1; fi
done

echo "[run-openmare] building src/ + tools/launcher/"
make -s -C src
make -s -C tools/launcher

stamp=$$
tmp_exe="/tmp/openmare-${stamp}.exe"
cleanup() { rm -f /tmp/openmare-*.exe; }
trap cleanup EXIT

cp build/openmare-debug.exe "$tmp_exe"

child_args=(--hide-window)
if [[ "$FRAMES" -gt 0 && "$user_set_frames" -eq 0 ]]; then
    child_args+=(--frames "$FRAMES")
fi
child_args+=("${extra[@]}")

if [[ "$user_set_frames" -eq 1 ]]; then
    echo "[run-openmare] launcher → $tmp_exe (timeout=${TIMEOUT_MS}ms, frames=user)"
else
    echo "[run-openmare] launcher → $tmp_exe (timeout=${TIMEOUT_MS}ms, frames=${FRAMES})"
fi

exec ./build/openmare-launcher.exe \
    --timeout-ms "$TIMEOUT_MS" \
    -- \
    "$tmp_exe" "${child_args[@]}"
