#!/bin/sh
set -eu

board_dir=$(dirname "$0")

for name in S00resizemmc S41adb_mtp; do
    install -m 755 "$board_dir/rootfs_overlay/etc/init.d/$name" "$1/etc/init.d/$name"
done

# Keep the MTP share separate from both the login home and the USB disk.
mkdir -p "$1/root/share"
sed -i 's|^storage .*|storage "/root/share/" "Share" "rw"|' "$1/etc/umtprd/umtprd.conf"

# BusyBox init restarts the console after logout or USB disconnect.
entry='ttyGS0::respawn:/sbin/getty -L ttyGS0 115200 vt100'
if ! grep -Fqx "$entry" "$1/etc/inittab"; then
    printf '\n%s\n' "$entry" >> "$1/etc/inittab"
fi

# Install the 1956 speaker routing and initialize the INNO output level.
install -m 644 "$board_dir/rootfs_overlay/etc/asound.conf" "$1/etc/asound.conf"
install -m 755 "$board_dir/rootfs_overlay/etc/init.d/S39audio1956" "$1/etc/init.d/S39audio1956"

# Replace Buildroot's unconditional broker startup with opt-in service control.
install -D -m 755 "$board_dir/rootfs_overlay/etc/init.d/S50mosquitto" "$1/etc/init.d/S50mosquitto"
install -D -m 644 "$board_dir/rootfs_overlay/etc/mosquitto/mosquitto.conf" "$1/etc/mosquitto/mosquitto.conf"
install -D -m 755 "$board_dir/rootfs_overlay/usr/bin/lp-mqtt" "$1/usr/bin/lp-mqtt"
