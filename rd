#!/bin/sh
# rd — drive retail Patrician 3 live (tools/drive/drive.py; card: tools/drive/DRIVER.md)
exec python3 "$(dirname "$0")/tools/drive/drive.py" "$@"
