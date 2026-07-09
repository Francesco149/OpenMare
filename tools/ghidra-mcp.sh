#!/usr/bin/env bash
# tools/ghidra-mcp.sh — launch the pyghidra-mcp server (stdio) against the
# EXISTING, already-analyzed OpenMare Ghidra project (Patrician3.exe).
#
# The RE-query companion to the live-probe MCP: serves Ghidra's live analysis
# (decompile-any-function, precise xrefs incl. indexed/computed struct
# accesses grep misses, data types, disassembly, call-graphs) over MCP so an
# agent can query on demand. REUSES the analysis in
# ghidra/projects/openmare.rep — does NOT re-analyze (seconds to start).
#
# Run as a SHARED HTTP daemon, NOT stdio: a `.gpr` is single-writer, so a
# stdio registration makes every Claude session spawn its own server that
# fights over the project lock (the 2nd session gets zero ghidra tools). One
# persistent `systemd --user` unit (ghidra-openmare.service, :8201) owns the
# lock; all sessions connect over http://127.0.0.1:8201/mcp (registered in
# .mcp.json). See slopstudio docs/INFRA.md "Ghidra MCP servers".
#   systemctl --user {status,restart} ghidra-openmare
#   journalctl --user -u ghidra-openmare
# The systemd unit appends the transport flags: `... ghidra-mcp.sh
# -t streamable-http -p 8201`. Run standalone for a quick smoke test:
#     nix develop --command bash tools/ghidra-mcp.sh --help
#
# pyghidra-mcp (Apache-2.0, github.com/clearbluejar/pyghidra-mcp) lives in a
# dedicated venv; we reuse openrecet's if present (it's project-independent):
#     python -m venv ~/.local/state/openmare/ghidra-mcp-venv
#     ~/.local/state/openmare/ghidra-mcp-venv/bin/pip install pyghidra-mcp
# Requires the nix dev shell's Ghidra + JDK (mirror of openrecet's
# tools/ghidra-mcp.sh — same venv layout, same flags).
#
# NOTE: the SGL renderer + wrapper live in SEPARATE projects
# (openmare-sgl.rep / openmare-ddraw.rep) — pass a different project with
#     OPENMARE_GHIDRA_PROJECT=ghidra/projects/openmare-sgl.gpr
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"

# --- nix-provided Ghidra (bundles pyghidra) + its JDK ------------------------
GHIDRA_BIN="$(command -v ghidra-analyzeHeadless 2>/dev/null || true)"
if [[ -z "$GHIDRA_BIN" ]]; then
    echo "ghidra-analyzeHeadless not on PATH — run inside 'nix develop $ROOT'." >&2
    exit 1
fi
export GHIDRA_INSTALL_DIR="$(dirname "$(dirname "$(readlink -f "$GHIDRA_BIN")")")"

# JDK that Ghidra ships with (a reference in the ghidra store path).
_GHIDRA_STORE="$(readlink -f "$GHIDRA_BIN")"; _GHIDRA_STORE="${_GHIDRA_STORE%%/lib/*}"
JDK="$(nix-store -q --references "$_GHIDRA_STORE" 2>/dev/null | grep -m1 -i openjdk || true)"
if [[ -n "$JDK" && -x "$JDK/bin/java" ]]; then
    export JAVA_HOME="$JDK"
    export PATH="$JDK/bin:$PATH"
fi

# jpype's native _jpype.so needs a real libstdc++.so.6 (absent from the pure
# nix shell's default loader path). Pull one from the gcc-lib in the closure.
GCCLIB="$(dirname "$(find /nix/store -maxdepth 3 -name libstdc++.so.6 -path '*gcc-*-lib*' 2>/dev/null | head -1)")"
[[ -n "$GCCLIB" ]] && export LD_LIBRARY_PATH="$GCCLIB${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"

# Venv: OpenMare's own if present, else reuse openrecet's (identical tool).
VENV="$HOME/.local/state/openmare/ghidra-mcp-venv"
if [[ ! -x "$VENV/bin/pyghidra-mcp" ]]; then
    VENV="$HOME/.local/state/openrecet/ghidra-mcp-venv"
fi
if [[ ! -x "$VENV/bin/pyghidra-mcp" ]]; then
    echo "pyghidra-mcp venv missing — create one:" >&2
    echo "  python -m venv ~/.local/state/openmare/ghidra-mcp-venv" >&2
    echo "  ~/.local/state/openmare/ghidra-mcp-venv/bin/pip install pyghidra-mcp" >&2
    exit 1
fi

PROJECT="${OPENMARE_GHIDRA_PROJECT:-$ROOT/ghidra/projects/openmare.gpr}"

# --wait-for-analysis: reuse the existing .rep analysis and flip pyghidra-mcp's
#   own analysis-complete flag (it detects "already analyzed" and just indexes).
exec "$VENV/bin/pyghidra-mcp" \
    --project-path "$PROJECT" \
    --wait-for-analysis \
    "$@"
