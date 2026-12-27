#!/bin/bash
# Run from a restored SDK root, pass the release directory.
set -euo pipefail
export PATH=/usr/local/bin:/usr/bin:/bin
release=$(realpath "$1")
test -f "$release/downloads.tar"
test -f "$release/firmware-compiler.tar.gz"
tc=Xuantie-900-gcc-linux-6.6.0-glibc-x86_64-V3.0.2
test ! -e dl || { echo 'Existing dl directory, skip bootstrap. Use fw doctor.'; exit 1; }
test -f tools/1956/fw
sudo apt-get update
sudo apt-get install -y git sed make binutils build-essential diffutils gcc g++ bash patch gzip bzip2 perl tar \
    cpio unzip rsync file bc findutils wget libncurses-dev python3 python3-venv python3-pcpp libssl-dev \
    gawk cmake bison flex bash-completion parted curl xz-utils mtd-utils e2fsprogs dosfstools \
    pkg-config libusb-1.0-0 adb
if ! test -e "/opt/toolchain/$tc"; then
    sudo mkdir -p /opt/toolchain
    sudo tar --no-same-owner -xzf "$release/firmware-compiler.tar.gz" -C /opt/toolchain
fi
tar -xf "$release/downloads.tar"
tools/1956/fw doctor
tools/1956/fw configure
