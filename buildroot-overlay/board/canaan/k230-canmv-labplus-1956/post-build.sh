#!/bin/sh
set -eu

inittab="$1/etc/inittab"
entry='ttyGS0::respawn:/sbin/getty -L ttyGS0 115200 vt100'
board_dir=$(dirname "$0")

install -m 755 "$board_dir/rootfs_overlay/etc/init.d/S41adb_mtp" "$1/etc/init.d/S41adb_mtp"

if ! grep -Fqx "$entry" "$inittab"; then
    printf '\n# USB0 CDC ACM login\n%s\n' "$entry" >> "$inittab"
fi
