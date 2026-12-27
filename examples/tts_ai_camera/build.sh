#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
sdk=${SDK_ROOT:-$(realpath ../..)}
prefix="$sdk/output/k230d-labplus-ai-camera_v4_${1:-emmc}_defconfig/host/bin/riscv64-unknown-linux-gnu-"
mkdir -p .build
cd .build
base=https://deb.debian.org/debian/pool/main/e/espeak-ng
test -f src.tar.gz || curl --retry 2 -fSL "$base/espeak-ng_1.52.0+dfsg.orig.tar.gz" -o src.tar.gz
test -f espeak-ng-data.deb || curl --retry 2 -fSL "$base/espeak-ng-data_1.52.0+dfsg-5_riscv64.deb" -o espeak-ng-data.deb
sha256sum -c <<'SUM'
d2a886bae3547a15c52801cb37e415230834a7ee7f9a57352b98d60454d97cea  src.tar.gz
d6c0cc66767d7a6db70c40e8a7fa4712d912f42da9fd4972c22d9c58eba14dca  espeak-ng-data.deb
SUM
tar xf src.tar.gz
dpkg-deb -x espeak-ng-data.deb data
src=espeak-ng-1.52.0+dfsg
# Avoid the upstream automatic Sonic download when the feature is disabled.
sed -i '18s/else()/elseif(USE_LIBSONIC)/' "$src/cmake/deps.cmake"
cmake -S "$src" -B cross -DCMAKE_SYSTEM_NAME=Linux -DCMAKE_C_COMPILER="${prefix}gcc" \
  -DCMAKE_CXX_COMPILER="${prefix}g++" -DCMAKE_BUILD_TYPE=Release -DUSE_LIBSONIC=OFF \
  -DUSE_LIBPCAUDIO=OFF -DUSE_SPEECHPLAYER=OFF -DUSE_ASYNC=OFF -DUSE_MBROLA=OFF \
  -DFETCHCONTENT_FULLY_DISCONNECTED=ON
cmake --build cross -j4 --target espeak-ng-bin
mkdir -p say/espeak-ng-data
cp cross/src/espeak-ng say/speak-v4
cp ../speak.sh "$src"/COPYING* data/usr/share/doc/espeak-ng-data/copyright say/
cp -r data/usr/lib/riscv64-linux-gnu/espeak-ng-data/{intonations,lang,phon*,voices,cmn_dict,en_dict} say/espeak-ng-data/
tar cf speech.tar say
cp -r say ..
