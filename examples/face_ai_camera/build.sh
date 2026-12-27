#!/bin/bash
set -eu
cd "$(dirname "$0")"
sdk=${SDK_ROOT:-$(realpath ../..)}
variant=${1:-emmc}
o="$sdk/output/k230d-labplus-ai-camera_v4_${variant}_defconfig"
cc="${CC:-$o/host/bin/riscv64-unknown-linux-gnu-gcc}"
inc=$("$cc" -print-sysroot)/usr/include
cp "$sdk/buildroot-overlay/package/ai_demo/kmodel/door_lock/mbface.kmodel" .
cxx=${CXX:-$o/host/bin/riscv64-unknown-linux-gnu-g++}
src="$sdk/buildroot-overlay/package/face_detect/src"
mkdir -p .obj
flags=(-mcpu=c908v -O2 -ffunction-sections -fdata-sections -I"$inc/lvgl" -I"$inc/libdrm" -I"$inc/nncase/include" -I"$inc/opencv4" -I"$src")
for file in ui scanout; do
    "$cc" "${flags[@]}" -Wall -Werror=implicit-function-declaration -DLV_CONF_INCLUDE_SIMPLE -c "$file.c" -o ".obj/$file.o"
done
for file in ai_base utils anchors_320 anchors_640 face_detection; do
    "$cxx" -std=c++17 "${flags[@]}" -c "$src/$file.cc" -o ".obj/$file.o" &
    jobs_list+=("$!")
done
for pid in "${jobs_list[@]}"; do wait "$pid"; done
"$cxx" -std=c++17 "${flags[@]}" main.cc .obj/*.o -Wl,--gc-sections -s -o face_v4 \
   -Wl,--start-group -lNncase.Runtime.Native -lnncase.rt_modules.k230 -lfunctional_k230 \
   -lopencv_videoio -lopencv_imgcodecs -lopencv_imgproc -lopencv_core -llvgl -ldisplay \
   -ldrm -lmmz -lpthread -Wl,--end-group
