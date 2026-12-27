#!/bin/bash
set -euo pipefail
src=$(cd "$(dirname "$0")" && pwd)
dst=$1
mkdir "$dst"
cd "$dst"
git init -q
git fetch --tags "$src/sdk.bundle" HEAD
git checkout -qb dev_1956 FETCH_HEAD
if test -s "$src/board.patch"; then git apply --binary "$src/board.patch"; fi
tar -xf "$src/extra.tar"
git status --short
