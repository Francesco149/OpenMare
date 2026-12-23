#!/usr/bin/env bash
# tools/setup.sh — optional setup of a clone for development. Building the game port does not need it
# (docs/plans/mass-port.md "Commands").
#
#   1. Symlinks the game folder ($OPENMARE_GAME_DIR: a GOG install of Patrician 3) to vendor/original/,
#      which the older tools and host tests read.
#   2. Prints the SHA-256 of the main files.
#   3. Sets git hooks (tools/git-hooks: status pages, host tests, optional co-author trailer) and merge drivers.
#
# Safe to run again.

set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"

GAME_DIR="${OPENMARE_GAME_DIR:-${OPENMARE_GAME:-/mnt/ephemeral/gog/Patrician 3}}"

VENDOR="$ROOT/vendor"
ORIGINAL="$VENDOR/original"

bold()  { printf "\033[1m%s\033[0m\n" "$*"; }
green() { printf "\033[32m%s\033[0m\n" "$*"; }
red()   { printf "\033[31m%s\033[0m\n" "$*" >&2; }
yellow(){ printf "\033[33m%s\033[0m\n" "$*"; }

# ─── pre-flight ────────────────────────────────────────────────────────────
bold "[1/4] Pre-flight"

if [[ ! -d "$GAME_DIR" ]]; then
    red "Game directory not found: $GAME_DIR"
    red "Set OPENMARE_GAME_DIR to the absolute path of your Patrician 3 install."
    exit 1
fi
if [[ ! -f "$GAME_DIR/Patrician3.exe" ]]; then
    red "Patrician3.exe not found inside $GAME_DIR"
    red "Looked at: $GAME_DIR/Patrician3.exe"
    exit 1
fi
green "  ✓ game dir:    $GAME_DIR"

# ─── symlink game files ────────────────────────────────────────────────────
bold "[2/4] Linking game files into vendor/original/"

mkdir -p "$VENDOR"
# Replace the symlink each run so a moved game install doesn't go stale.
if [[ -L "$ORIGINAL" || -e "$ORIGINAL" ]]; then
    rm -f "$ORIGINAL"
fi
ln -s "$GAME_DIR" "$ORIGINAL"
green "  ✓ vendor/original -> $GAME_DIR"

# ─── hash key files ────────────────────────────────────────────────────────
bold "[3/4] Hashing key files"

# Important binaries — track these so we notice if the user upgraded /
# repatched the game.
KEY_FILES=(
    "Patrician3.exe"
    "Mapeditor.exe"
    "ddraw.dll"
    "ddraw_Dll.dll"
    "mss32.dll"
    "ijl11.dll"
    "AIM.dll"
    "archiver.dll"
    "Schnelltransfer.dll"
    "Vto.dll"
    "WalType.dll"
    "p2arch0_eng.cpr"
    "p2arch1_eng.cpr"
    "strings.dat"
    "P2.cfg"
)

for f in "${KEY_FILES[@]}"; do
    p="$GAME_DIR/$f"
    if [[ -f "$p" ]]; then
        sha="$(sha256sum "$p" | awk '{print $1}')"
        sz="$(stat -c %s "$p" 2>/dev/null || stat -f %z "$p" 2>/dev/null || echo '?')"
        printf "  %-30s %s  %12s B\n" "$f" "${sha:0:16}…" "$sz"
    else
        yellow "  (missing) $f"
    fi
done

# ─── wire git hooks ─────────────────────────────────────────────────────────
bold "[4/4] Wiring git hooks (core.hooksPath → tools/git-hooks)"

git -C "$ROOT" config core.hooksPath tools/git-hooks
git -C "$ROOT" config merge.derived.driver true   # .gitattributes: derived pages keep ours in a merge, the hook rewrites them
git -C "$ROOT" config merge.evidence.driver "python3 tools/port/evidence.py merge %A %B"   # port-evidence.tsv: the newer verdict per function and check
green "  ✓ commit-msg:  adds the co-author trailer from \$OPENMARE_AI_COAUTHOR (unset: untouched)"
green "  ✓ pre-commit:  regens the status pages, runs the host suite on C changes"

cat <<EOF

Inputs:
  vendor/original/  → $GAME_DIR

Next: docs/plans/mass-port.md "Commands" (export from IDA, generate the C, build).

Reminder: every command needs the dev shell. Either run
  nix develop
once at the top of a session, or prefix individual commands with
  nix develop --command <cmd>
EOF
