#!/bin/bash
# Run in the SDK root. No device access.
set -euo pipefail
variant=${1:-sdcard}
case "$variant" in
    sdcard) dev=1 ;;
    emmc) dev=0 ;;
    *) echo "usage: $0 [sdcard|emmc]" >&2; exit 2 ;;
esac
name=k230d-labplus-ai-camera_v4_$variant
o=output/${name}_defconfig
images=$o/images
tmp=$(mktemp -d)
trap 'rm -rf -- "$tmp"' EXIT
img=$images/sysimage-$variant.img
python3 host/labplus-k230/k230.py inspect "$img" >"$tmp/inspect"
grep -F "\"medium\": \"${variant^^}\"" "$tmp/inspect"
grep -F "\"board\": \"$name\"" "$tmp/inspect"
gzip -dc "$img.gz" |cmp - "$img"
tr '\0' '\n' < "$images/uboot/env.env" |grep -Fx "mmc_boot_dev_num=$dev"
for part in boot rootfs; do
    offset=4
    if test "$part" = rootfs; then offset=128; fi
    src="$images/$part.ext4"
    cmp -n "$(stat -Lc %s "$src")" "$src" "$img" 0 "$((offset*1024*1024))"
    e2fsck -fn "$src" >"$tmp/$part.check"
done
grep -Fx 'CONFIG_DDR_SIZE=0x8000000' "$o/build/uboot-2022.10/.config"
grep -Fx "CONFIG_DEFAULT_DEVICE_TREE=\"$name\"" "$o/build/uboot-2022.10/.config"
for offset in 1048576 1572864 2097152; do
    src=$images/uboot/fn_u-boot-spl.bin
    if test "$offset" = 2097152; then src=$images/uboot/fn_ug_u-boot.bin; fi
    cmp -n "$(stat -Lc %s "$src")" "$src" "$img" 0 "$offset"
done
debugfs -R 'stat /k.dtb' "$images/boot.ext4" 2>/dev/null |grep -F "$name.dtb"
debugfs -R "cat /$name.dtb" "$images/boot.ext4" 2>/dev/null |cmp - "$images/$name.dtb"
"$o/host/bin/dtc" -q -I dtb -O dts "$images/$name.dtb" >"$tmp/dts"
for item in "root=/dev/mmcblk${dev}p2" 'i2c0 = "/soc/i2c@91405000"' 'canaan,sensor-candidates = "bf3238"' \
    'canaan,csi-id = <0x02>' 'hactive = <0x170>' 'vactive = <0x228>' 'dr_mode = "peripheral"'; do
    grep -F "$item" "$tmp/dts"
done
readroot() { debugfs -R "cat /$1" "$images/rootfs.ext4" 2>/dev/null; }
readroot etc/version/release_version |grep -Fx "CONF:$name"
readroot etc/init.d/S00resizemmc |grep -F "resize2fs /dev/mmcblk${dev}p2"
readroot etc/init.d/S41adb_mtp |grep -Fx "disk=/dev/mmcblk${dev}p3"
readroot "etc/init.d/S40${name}_defconfig" > "$tmp/start"
readroot etc/init.d/S00resizemmc |grep -F '15269888'
modules=(k230_sensor vvcam_video)
if [[ "$variant" == emmc ]]; then
    grep -Fx 'CONFIG_LABPLUS_AI_CAMERA_EMMC=y' "$o/build/uboot-2022.10/.config"
    grep -F 'io_fixed_1v8;' "$tmp/dts"
    grep -A25 'sdhci1@91581000 {' "$tmp/dts" |sed '/};/q' |grep -F 'status = "disabled"'
    if grep -q '8189fs' "$tmp/start" || compgen -G "$o/target/lib/modules/*/updates/8189fs.ko"; then exit 1; fi
else
    grep -F 'modprobe 8189fs' "$tmp/start"
    modules+=(8189fs)
fi
for m in "${modules[@]}"; do
    path=("$o"/target/lib/modules/*/updates/"$m.ko")
    test -s "$path"
    readroot "${path#"$o/target/"}" |cmp - "$path"
done
readroot etc/inittab |grep -F 'ttyGS0::respawn:'
for file in usr/bin/lp-mqtt usr/sbin/mosquitto usr/bin/adbd; do
    for path in "$o/target"/$file; do
        test -s "$path"
        readroot "${path#"$o/target/"}" |cmp - "$path"
    done
done
cat "$tmp/inspect"
