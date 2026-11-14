#!/usr/bin/env bash
# Back up the save blobs (tests/scenarios/_saves: gitignored user data — the corpus's start disks; nothing else keeps
# a copy) to cold, copy + verify only, nothing deleted locally. Restore: `offload fetch tests/scenarios/_saves`.
# Run after filing / endsaving new scenarios (drive README "Accept"). Lost blobs can also be rebuilt by replay
# (`rhost.py endsave SCEN`, chained in dependency order) — slow; this is the cheap insurance.
set -euo pipefail
cd "$(git -C "$(dirname "$0")" rev-parse --path-format=absolute --git-common-dir)/.."
exec offload park --keep --note "OpenMare save blobs (user data)" tests/scenarios/_saves
