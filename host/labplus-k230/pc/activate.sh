# Source from bash.
export K230_SDK="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
export PATH="$K230_SDK/bin:$PATH"
export CC="$K230_SDK/bin/k230-cc" CXX="$K230_SDK/bin/k230-c++"
export PKG_CONFIG_SYSROOT_DIR="$K230_SDK/sysroot"
export PKG_CONFIG_LIBDIR="$K230_SDK/sysroot/usr/lib/pkgconfig:$K230_SDK/sysroot/usr/share/pkgconfig"
unset PKG_CONFIG_PATH
