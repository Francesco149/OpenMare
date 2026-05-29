#!/usr/bin/env bash
# tools/ghidra-headless-sgl.sh — batch decompile ddraw.dll (the GOG DirectDraw->D3D9 wrapper).
#
# Sister script to tools/ghidra-headless.sh.  Same workflow, different
# input: the Ascaron-shipped renderer DLL that Patrician3.exe runtime-
# resolves 180 sgl_* exports out of.  We need this fully decompiled to
# port the renderer in src/ and to debug the wrapper-engaged black
# screen — every Frida-side hypothesis has died against the SGL DLL's
# opaque state machine.
#
# Output lives under docs/decompiled-ddraw/ (gitignored).  Project name
# `openmare-ddraw` keeps it isolated from the main Patrician3 project.

set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"

INPUT="$ROOT/vendor/original/ddraw.dll"
PROJ_DIR="$ROOT/ghidra/projects"
PROJ_NAME="openmare-ddraw"
OUT_DIR="$ROOT/docs/decompiled-ddraw"
SCRIPT_DIR="$ROOT/tools/ghidra-scripts"

bold()   { printf "\033[1m%s\033[0m\n" "$*"; }
green()  { printf "\033[32m%s\033[0m\n" "$*"; }
red()    { printf "\033[31m%s\033[0m\n" "$*" >&2; }
yellow() { printf "\033[33m%s\033[0m\n" "$*"; }

# ─── pre-flight ────────────────────────────────────────────────────────────
if [[ ! -f "$INPUT" ]]; then
    red "Missing $INPUT — run ./tools/setup.sh first."
    exit 1
fi

if ! command -v ghidra-analyzeHeadless >/dev/null 2>&1; then
    red "ghidra-analyzeHeadless not on PATH. Are you in the nix dev shell? (nix develop)"
    exit 1
fi

mkdir -p "$PROJ_DIR" "$OUT_DIR" "$SCRIPT_DIR"

bold "[1/3] Pre-flight"
green "  ✓ ghidra-analyzeHeadless: $(command -v ghidra-analyzeHeadless)"
green "  ✓ input binary:    $INPUT"
green "  ✓ project dir:     $PROJ_DIR/$PROJ_NAME"
green "  ✓ output dir:      $OUT_DIR"

if [[ ! -f "$SCRIPT_DIR/ExportDecompiledC.java" ]]; then
    red "Missing $SCRIPT_DIR/ExportDecompiledC.java (should be tracked in git)"
    exit 1
fi
green "  ✓ uses $SCRIPT_DIR/ExportDecompiledC.java"

# ─── run headless analysis ────────────────────────────────────────────────
bold "[2/3] Importing + analyzing"

GPR="$PROJ_DIR/$PROJ_NAME.gpr"

if [[ ! -f "$GPR" ]]; then
    yellow "  first run — importing + analyzing + exporting (single-digit minutes)..."
    ghidra-analyzeHeadless "$PROJ_DIR" "$PROJ_NAME" \
        -import "$INPUT" \
        -scriptPath "$SCRIPT_DIR" \
        -postScript ExportDecompiledC.java "$OUT_DIR" 2>&1 | tail -40 \
        || { red "ghidra-analyzeHeadless failed"; exit 1; }
else
    yellow "  project exists — skipping import/analysis, re-running export..."
    ghidra-analyzeHeadless "$PROJ_DIR" "$PROJ_NAME" \
        -process "$(basename "$INPUT")" \
        -noanalysis \
        -scriptPath "$SCRIPT_DIR" \
        -postScript ExportDecompiledC.java "$OUT_DIR" 2>&1 | tail -20 \
        || { red "ghidra-analyzeHeadless failed"; exit 1; }
fi

# ─── summary ──────────────────────────────────────────────────────────────
bold "[3/3] Summary"

FUNC_COUNT="$(wc -l < "$OUT_DIR/functions.csv" 2>/dev/null || echo 0)"
ALLSZ="$(wc -c < "$OUT_DIR/all.c" 2>/dev/null || echo 0)"
green "  ✓ $((FUNC_COUNT - 1)) functions decompiled"
green "  ✓ docs/decompiled-ddraw/all.c                ($ALLSZ bytes)"
green "  ✓ docs/decompiled-ddraw/by-address/*.c"
green "  ✓ docs/decompiled-ddraw/by-name/*.c"
green "  ✓ docs/decompiled-ddraw/functions.csv"

cat <<'EOF'

Next:
  • Read docs/decompiled-ddraw/functions.csv to find named functions.
  • Look up exports: grep -n '^sgl_' docs/decompiled-ddraw/by-name/ | head
  • Open Ghidra GUI on the same project for interactive analysis:
      ghidraRun &  # then File > Open Project > ghidra/projects/openmare-ddraw.gpr
EOF
