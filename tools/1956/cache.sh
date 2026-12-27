#!/bin/bash
set -euo pipefail
out=${1:-output/1956-development}
mkdir -p "$out"
wheel=dl/pcpp/pcpp-1.30-py2.py3-none-any.whl
if ! test -f "$wheel"; then
    python3 -m pip download --only-binary=:all: --dest dl/pcpp pcpp==1.30
fi
echo "05fe08292b6da57f385001c891a87f40d6aa7f46787b03e8ba326d20a3297c6e  $wheel" | sha256sum -c -
tar -cf "$out/downloads.tar" --exclude=git --exclude=.lock --exclude=git.readme dl
tar -C /opt/toolchain -cf - Xuantie-900-gcc-linux-6.6.0-glibc-x86_64-V3.0.2 | gzip -1 > "$out/firmware-compiler.tar.gz"
