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
cp "$demo"/k230_bin/object_detect_yolov8n/{yolov8n_320.kmodel,bus.jpg} .
mkdir -p .obj
tts=${TTS_BUILD:-$PWD/../tts_ai_camera/.build}
if [[ ! -f "$tts/say/espeak-ng-data/cmn_dict" ]]; then
    SDK_ROOT="$sdk" bash ../tts_ai_camera/build.sh "$variant"
fi
cmake -S "$tts/espeak-ng-1.52.0+dfsg" -B .obj/native -DCMAKE_BUILD_TYPE=Release \
  -DUSE_LIBSONIC=OFF -DUSE_LIBPCAUDIO=OFF -DUSE_SPEECHPLAYER=OFF -DUSE_ASYNC=OFF \
  -DUSE_MBROLA=OFF -DFETCHCONTENT_FULLY_DISCONNECTED=ON
cmake --build .obj/native -j4 --target espeak-ng-bin
python3 assets.py "$demo/object_detect_yolov8n/ob_det.h" "$PWD/.obj/native/src/espeak-ng" "$tts/say"
flags=(-mcpu=c908v -O2 -ffunction-sections -fdata-sections -I"$inc/lvgl" -I"$inc/libdrm" -I"$inc/nncase/include" -I"$inc/opencv4" -I"$inc/freetype2" -I"$demo/common" -I.obj)
for file in ui.c ../face_ai_camera/scanout.c; do
    "$cc" "${flags[@]}" -Wall -Werror=implicit-function-declaration -DLV_CONF_INCLUDE_SIMPLE -c "$file" -o ".obj/$(basename "$file").o"
done
for file in "$demo"/common/ai_base.cc; do
    "$cxx" -std=c++17 "${flags[@]}" -c "$file" -o ".obj/$(basename "$file").o" &
    jobs_list+=("$!")
done
for pid in "${jobs_list[@]}"; do wait "$pid"; done
"$cxx" -std=c++17 "${flags[@]}" main.cc .obj/*.o -Wl,--gc-sections -s -o yolo_v4 \
   -Wl,--start-group -lNncase.Runtime.Native -lnncase.rt_modules.k230 -lfunctional_k230 \
   -lopencv_videoio -lopencv_imgcodecs -lopencv_imgproc -lopencv_core -llvgl -ldisplay \
   -ldrm -lmmz -lpthread -Wl,--end-group
