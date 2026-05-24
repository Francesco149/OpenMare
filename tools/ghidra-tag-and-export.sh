#!/usr/bin/env bash
# tools/ghidra-tag-and-export.sh — apply thiscall tags + re-export decomp.
#
# Convenience wrapper.  Two stages:
#   1. Run TagThiscallFunctions.java to apply the (address, class, sig)
#      table baked into the script.
#   2. Re-run the corresponding ghidra-headless-*.sh to re-export the
#      C dump so the new this->field accesses show up.
#
# Target selects which binary/project to operate on:
#   main  → vendor/original/Patrician3.exe  (project: openmare)
#   sgl   → vendor/original/ddraw_Dll.dll   (project: openmare-sgl)
#
# Workflow:
#   1. Edit the relevant TAGS_* table in
#      tools/ghidra-scripts/TagThiscallFunctions.java — add rows for the
#      newly identified thiscalls.
#   2. Close any Ghidra GUI instance that holds the project's write lock.
#   3. Run this script with the appropriate target.
#   4. The updated decomps land in docs/decompiled[-sgl]/*.c.
#
# Re-runs are idempotent: tag step skips already-applied tags; export
# rewrites from scratch.
#
# See docs/findings/cpp-recovery-workflow.md.

set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"

TARGET="${1:-main}"
case "$TARGET" in
    main)
        INPUT="$ROOT/vendor/original/Patrician3.exe"
        PROJ_NAME="openmare"
        EXPORT_SCRIPT="$ROOT/tools/ghidra-headless.sh"
        ;;
    sgl)
        INPUT="$ROOT/vendor/original/ddraw_Dll.dll"
        PROJ_NAME="openmare-sgl"
        EXPORT_SCRIPT="$ROOT/tools/ghidra-headless-sgl.sh"
        ;;
    *)
        printf "\033[31mUnknown target '%s'. Usage: %s {main|sgl}\033[0m\n" \
               "$TARGET" "$0" >&2
        exit 1
        ;;
esac

PROJ_DIR="$ROOT/ghidra/projects"
SCRIPT_DIR="$ROOT/tools/ghidra-scripts"

bold()   { printf "\033[1m%s\033[0m\n" "$*"; }
green()  { printf "\033[32m%s\033[0m\n" "$*"; }
red()    { printf "\033[31m%s\033[0m\n" "$*" >&2; }
yellow() { printf "\033[33m%s\033[0m\n" "$*"; }

# ─── pre-flight ────────────────────────────────────────────────────────────
if [[ ! -f "$PROJ_DIR/$PROJ_NAME.gpr" ]]; then
    red "No Ghidra project at $PROJ_DIR/$PROJ_NAME.gpr."
    red "Run $EXPORT_SCRIPT first to import + analyze the binary."
    exit 1
fi

if ! command -v ghidra-analyzeHeadless >/dev/null 2>&1; then
    red "ghidra-analyzeHeadless not on PATH.  Are you in the nix dev shell? (nix develop)"
    exit 1
fi

if [[ ! -f "$SCRIPT_DIR/TagThiscallFunctions.java" ]]; then
    red "Missing $SCRIPT_DIR/TagThiscallFunctions.java (should be tracked in git)"
    exit 1
fi

bold "[1/2] Applying thiscall tags ($TARGET → $PROJ_NAME)"
yellow "  via TagThiscallFunctions.java — typically a few seconds"

ghidra-analyzeHeadless "$PROJ_DIR" "$PROJ_NAME" \
    -process "$(basename "$INPUT")" \
    -noanalysis \
    -scriptPath "$SCRIPT_DIR" \
    -postScript TagThiscallFunctions.java 2>&1 \
    | grep -E 'TagThiscallFunctions|Result:|ERROR|REPORT.*Save' \
    || { red "tag step failed (see full output above)"; exit 1; }

echo
bold "[2/2] Re-exporting C decomp"
yellow "  via $EXPORT_SCRIPT — typically a few minutes"

"$EXPORT_SCRIPT"
