#!/bin/sh
# Keep storage and USB board-specific. Share the Labplus differential speaker
# routing, initial DAC level and opt-in Mosquitto service with the 1956.
set -eu
here=$(dirname "$0")
shared="$here/../k230-canmv-labplus-1956/rootfs_overlay"
sectors=10813440
case "$2" in
    sdcard) device=mmcblk1 label=AI_CAM_V4 prefix=A1C4 ;;
    emmc)
        device=mmcblk0 label=AI_V4_EMMC prefix=A1E4
        sed -i '/^iface wlan0 /,/^$/d' "$1/etc/network/interfaces"
        ;;
    *) exit 1 ;;
esac
for name in S00resizemmc S41adb_mtp; do
    sed -e "s/@DEVICE@/$device/g" -e "s/@SECTORS@/$sectors/g" \
        -e "s/@END@/$((4456448 + sectors))/g" -e "s/@LABEL@/$label/g" \
        -e "s/@PREFIX@/$prefix/g" "$here/$name.in" > "$1/etc/init.d/$name"
    chmod 755 "$1/etc/init.d/$name"
done

mkdir -p "$1/root/share"
sed -i 's|^storage .*|storage "/root/share/" "Share" "rw"|' "$1/etc/umtprd/umtprd.conf"
entry='ttyGS0::respawn:/sbin/getty -L ttyGS0 115200 vt100'
if ! grep -Fqx "$entry" "$1/etc/inittab"; then
    printf '\n%s\n' "$entry" >> "$1/etc/inittab"
fi

sed -e 's/1956 U28/AI Camera V4 U4/' -e 's/lp1956_speaker/ai_camera_speaker/g' \
    "$shared/etc/asound.conf" > "$1/etc/asound.conf"
install -m755 "$shared/etc/init.d/S39audio1956" "$1/etc/init.d/S39audio_camera"
install -D -m755 "$shared/etc/init.d/S50mosquitto" "$1/etc/init.d/S50mosquitto"
install -D -m644 "$shared/etc/mosquitto/mosquitto.conf" "$1/etc/mosquitto/mosquitto.conf"
install -D -m755 "$shared/usr/bin/lp-mqtt" "$1/usr/bin/lp-mqtt"
