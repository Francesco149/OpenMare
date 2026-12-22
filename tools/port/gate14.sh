#!/bin/bash
# gate14.sh [SPEC]: the wider gate for new trees / emitter merges: of this checkout, after `rhost.py build`; prints one line per scenario
cd "$(dirname "$0")/../.." && python3 tools/rhost/rhost.py corpus --check --port "${1:-replace:all}" --target bunker -j 4 --only '^(rh-boot|rh-newgame|rd-loan|rd-save-load|rd-council-meeting|rd-marriage|rd-plague|rd-mission-lock|rd-price-guarantee|rd-winter-ice|rd-grant-loan|rd-battle-won|rd-buildings-tour|rd-town-hall)$' | grep -E "plays like|PLAYS|CORPUS|Traceback" | cut -c1-150
