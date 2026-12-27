#!/bin/bash
# Run in the SDK root. Only the listed extra files are exported.
set -euo pipefail
dest=$(realpath -m "${1:-output/1956-development}")
mkdir -p "$dest"
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
git bundle create "$work/sdk.bundle" HEAD --tags
git diff --binary HEAD > "$work/board.patch"
b=buildroot-overlay/board/canaan/k230-canmv-labplus-1956
git ls-files --others --exclude-standard -z -- "$b"/genimage.cfg "$b"/logo/1956-logo{,-source}.png \
    "$b"/logo/1956-logo.yuv "$b"/rootfs_overlay/etc/init.d/S00resizemmc \
    buildroot-overlay/linux/0006-k230-dts-add-labplus-1956-lcd.patch \
    "$b"/rootfs_overlay/etc/{asound.conf,init.d/S39audio1956,init.d/S50mosquitto,mosquitto/mosquitto.conf} \
    "$b"/rootfs_overlay/usr/bin/lp-mqtt buildroot-overlay/package/mosquitto \
    tools/1956 host/labplus-k230 | tar --null -T - -cf "$work/extra.tar"
cp "$(dirname "$0")/restore.sh" "$work/"
tar -C "$work" -czf "$dest/firmware-source.tar.gz" .
