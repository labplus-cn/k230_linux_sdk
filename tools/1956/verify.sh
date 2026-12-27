#!/bin/bash
set -euo pipefail
export PATH=/usr/bin:/usr/sbin:/bin
o=output/k230_canmv_labplus_1956_defconfig
b=buildroot-overlay/board/canaan/k230-canmv-labplus-1956
images=$o/images
img=$images/sysimage-sdcard.img
python3 host/labplus-k230/k230.py inspect "$img"
tmp=$(mktemp -d)
trap 'rm -rf -- "$tmp"' EXIT
# Compare generated partitions byte for byte against the raw image.
for part in boot rootfs; do
    offset=4
    if test "$part" = rootfs; then offset=128; fi
    src="$images/$part.ext4"
    cmp -n "$(stat -Lc %s "$src")" "$src" "$img" 0 "$((offset*1024*1024))"
done
dump() {
    debugfs -R "dump /$2 $tmp/file" "$images/$1.ext4" 2>"$tmp/debug"
    cmp "$tmp/file" "$3"
    rm "$tmp/file"
}
dump boot logo.yuv "$b/logo/1956-logo.yuv"
dtb=k230-canmv-labplus-1956-lcd.dtb
dump boot "$dtb" "$images/$dtb"
"$o/host/bin/dtc" -q -I dtb -O dts "$images/$dtb" > "$tmp/dts"
grep -F 'canaan,sensor-candidates = "bf3238"' "$tmp/dts"
for f in S00resizemmc S41adb_mtp S39audio1956 S50mosquitto; do
    dump rootfs "etc/init.d/$f" "$b/rootfs_overlay/etc/init.d/$f"
done
for f in etc/asound.conf etc/mosquitto/mosquitto.conf usr/bin/lp-mqtt; do
    dump rootfs "$f" "$b/rootfs_overlay/$f"
done
dump rootfs usr/sbin/mosquitto "$o/target/usr/sbin/mosquitto"
debugfs -R 'cat /etc/passwd' "$images/rootfs.ext4" 2>/dev/null |grep '^mosquitto:'
debugfs -R 'cat /etc/inittab' "$images/rootfs.ext4" 2>/dev/null |grep '^ttyGS0::respawn:'
debugfs -R 'cat /etc/umtprd/umtprd.conf' "$images/rootfs.ext4" 2>/dev/null |grep '/root/share/'
sha256sum "$images/$dtb"
