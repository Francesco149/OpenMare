#!/usr/bin/env bash
# Build build/rhost/rhost.exe: see build.py (incremental, parallel).
exec python3 "$(dirname "$0")/build.py" "$@"
