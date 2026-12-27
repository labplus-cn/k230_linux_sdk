#!/bin/bash
set -eu
cd "$(dirname "$0")"
sdk=${SDK_ROOT:-$(realpath ../..)}
variant=${1:-emmc}
o="$sdk/output/k230d-labplus-ai-camera_v4_${variant}_defconfig"
cc="${CC:-$o/host/bin/riscv64-unknown-linux-gnu-gcc}"
cxx="${CXX:-$o/host/bin/riscv64-unknown-linux-gnu-g++}"
inc=$("$cc" -print-sysroot)/usr/include
demo="$sdk/buildroot-overlay/package/ai_demo"
cp "$demo"/kmodel/ai_poc/kmodel/{LPD_640,licence_reco}.kmodel "$demo/kmodel/ai_poc/images/licence.jpg" .
mkdir -p .obj
flags=(-mcpu=c908v -O2 -ffunction-sections -fdata-sections -I"$inc/lvgl" -I"$inc/libdrm" -I"$inc/nncase/include" -I"$inc/opencv4" -I"$inc/freetype2" -I"$demo/common" -I"$demo/licence_det_rec")
for file in ui.c ../face_ai_camera/scanout.c; do
    "$cc" "${flags[@]}" -Wall -Werror=implicit-function-declaration -DLV_CONF_INCLUDE_SIMPLE -c "$file" -o ".obj/$(basename "$file").o"
done
for file in "$demo"/common/{ai_base,utils}.cc "$demo"/licence_det_rec/{anchors_320.cpp,anchors_640.cpp,licence_det.cc,licence_reco.cc}; do
    "$cxx" -std=c++17 "${flags[@]}" -c "$file" -o ".obj/$(basename "$file").o" &
    jobs_list+=("$!")
done
for pid in "${jobs_list[@]}"; do wait "$pid"; done
"$cxx" -std=c++17 "${flags[@]}" main.cc .obj/*.o -Wl,--gc-sections -s -o plate_v4 \
   -Wl,--start-group -lNncase.Runtime.Native -lnncase.rt_modules.k230 -lfunctional_k230 \
   -lopencv_videoio -lopencv_imgcodecs -lopencv_imgproc -lopencv_core -llvgl -ldisplay \
   -ldrm -lmmz -lpthread -Wl,--end-group
