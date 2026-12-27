#!/bin/bash
set -eu
cd "$(dirname "$0")"
sdk=${SDK_ROOT:-$(realpath ../..)}
o="$sdk/output/k230_canmv_labplus_1956_defconfig"
if command -v k230-cc >/dev/null; then
    cc=k230-cc
else
    cc="$o/host/bin/riscv64-unknown-linux-gnu-gcc"
fi
if [ ! -f face_recognition.kmodel ]; then
    cp "$o/build/common/kmodel/ai_poc/kmodel/face_recognition.kmodel" .
fi
echo '4ba4fc4af6536b8b426a3ecb62d1bf2774c1d3a358167a33d06ab1a206eff469  face_recognition.kmodel' | sha256sum -c -
"$cc" -mcpu=c908v -O2 -Wall -Werror=implicit-function-declaration -shared -fPIC -DLV_CONF_INCLUDE_SIMPLE -I"$("$cc" -print-sysroot)/usr/include/lvgl" -I"$("$cc" -print-sysroot)/usr/include/libdrm" ui.c scanout.c -o ui.so -llvgl -ldisplay -ldrm
