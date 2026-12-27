#!/bin/bash
set -eu
cd "$(dirname "$0")"
sdk=${SDK_ROOT:-$(realpath ../..)}
cc="$sdk/output/k230_canmv_labplus_1956_defconfig/host/bin/riscv64-unknown-linux-gnu-gcc"
inc=$("$cc" -print-sysroot)/usr/include
"$cc" -mcpu=c908v -O2 -Wall -Werror=implicit-function-declaration -shared -fPIC -DLV_CONF_INCLUDE_SIMPLE \
    -I"$inc/lvgl" -I"$inc/libdrm" -I"$sdk/buildroot-overlay/package/audio_demo" \
    ui.c scanout.c audio.c -o deck.so -llvgl -ldisplay -ldrm -lasound -lm
