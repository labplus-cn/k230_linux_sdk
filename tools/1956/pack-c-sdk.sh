#!/bin/bash
# Run in the SDK root after a successful firmware build.
set -euo pipefail
tc=${K230_TOOLCHAIN:-/opt/toolchain/Xuantie-900-gcc-linux-6.6.0-glibc-x86_64-V3.0.2}
o=output/k230_canmv_labplus_1956_defconfig
sysroot="$o/host/riscv64-buildroot-linux-gnu/sysroot"
test -x "$tc/bin/riscv64-unknown-linux-gnu-gcc"
test -e "$sysroot/usr/include/stdio.h"
out=${1:-output/1956-development}
mkdir -p "$out"
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
sdk=$work/k230-pc
mkdir "$sdk"
rsync -a --no-owner --no-group --exclude=/sysroot "$tc/" "$sdk/"
rsync -a --no-owner --no-group "$sysroot/" "$sdk/sysroot/"
pc=$(dirname "$0")/../../host/labplus-k230/pc
install -m 755 "$pc/compiler" "$sdk/bin/k230-cc"
install -m 755 "$pc/compiler" "$sdk/bin/k230-c++"
cp "$pc/activate.sh" "$pc/toolchain.cmake" "$sdk/"
# CMake and pkg-config must resolve against the new location.
for lang in cc c++; do
    echo 'int main(void){return 0;}' | "$sdk/bin/k230-$lang" -x c - -o "$work/probe"
    readelf -l "$work/probe" | grep 'ld-linux-riscv64-lp64d.so.1'
done
tar -C "$work" -cf - k230-pc | gzip -1 > "$out/k230-pc-linux-x86_64.tar.gz.part"
mv "$out/k230-pc-linux-x86_64.tar.gz.part" "$out/k230-pc-linux-x86_64.tar.gz"
