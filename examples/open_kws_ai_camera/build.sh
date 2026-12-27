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
src="$sdk/buildroot-overlay/package/open_kws_demo/src"
test -f "$inc/open_kws/open_kws_config.h" || { echo "Build open_kws_demo first"; exit 1; }
cp -r "$src/res/zh" .
cp -L "$o/staging/usr/lib/libopen_kws.so.1" .
python3 - "$demo/k230_bin/kws/reply_wav/wozai.wav" <<'PY'
import array,sys,wave
with wave.open(sys.argv[1]) as src, wave.open("reply.wav","wb") as dst:
    dst.setparams(src.getparams())
    data=array.array("h",src.readframes(src.getnframes()))
    gain=24000/max(map(abs,data))
    dst.writeframes(array.array("h",(round(x*gain) for x in data)).tobytes())
PY
mkdir -p .obj
flags=(-mcpu=c908v -O2 -ffunction-sections -fdata-sections -I"$inc/lvgl" -I"$inc/libdrm" -I"$inc/opencv4" -I"$inc/freetype2" -I"$inc/open_kws" -I"$src")
for file in ui.c ../face_ai_camera/scanout.c; do
    "$cc" "${flags[@]}" -Wall -Werror=implicit-function-declaration -DLV_CONF_INCLUDE_SIMPLE -c "$file" -o ".obj/$(basename "$file").o"
done
"$cxx" -std=c++17 "${flags[@]}" main.cc .obj/*.o "$o"/build/open_kws_demo-*/buildroot-build/libkws_engine.a \
    -Wl,--gc-sections -Wl,-rpath,'$ORIGIN' -s -o open_v4 -lopen_kws \
    -Wl,--start-group -lopencv_videoio -lopencv_imgcodecs -lopencv_imgproc -lopencv_core -llvgl -ldisplay -ldrm -lasound -lmmz -lpthread -Wl,--end-group
