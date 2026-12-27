#!/bin/bash
set -euo pipefail
# Use an x86-64 Linux PC running Python 3.11+.
dest=output/1956-development/wheels
mkdir -p "$dest"
python3 -m pip download --only-binary=:all: --dest "$dest" -r host/labplus-k230/requirements.txt
python3 -m pip download --platform win_amd64 --only-binary=:all: --dest "$dest" \
    -r host/labplus-k230/requirements.txt colorama win32-setctime
