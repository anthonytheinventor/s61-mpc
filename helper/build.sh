#!/bin/bash
# Build s61helper and libs61launch.so for both MPC generations, in WSL or Ubuntu:
#   Gen 1 (32-bit ARMv7 hard-float): out/s61helper, out/libs61launch.so
#   Gen 2 (64-bit ARMv8):            out/s61helper64, out/libs61launch64.so
# Uses Ubuntu's arm-linux-gnueabihf-gcc and aarch64-linux-gnu-gcc with the host's ALSA headers, and
# links against each MPC's own libasound, copied from /usr/lib/libasound.so.2 on that MPC.
#   usage: build.sh GEN1_LIBDIR GEN2_LIBDIR
# Each argument is a folder holding that generation's libasound.so.2; pass - to skip one.
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
OUT=$HERE/out
INC=$(mktemp -d)
trap 'rm -rf "$INC"' EXIT
cp -r /usr/include/alsa "$INC/alsa"
mkdir -p "$OUT"

# build PREFIX LIBDIR SUFFIX CFLAGS...
build() {
    local cc=$1 libdir=$2 suffix=$3
    shift 3
    local cflags="-O2 -Wall -Wextra $* -isystem $INC -D_GNU_SOURCE= -include $HERE/older_glibc.h"
    libdir=$(cd "$libdir" && pwd)
    $cc-gcc $cflags -O3 -c -o "$INC/screens.o" "$HERE/screens.c"        # it draws up to 25 pictures a second
    $cc-gcc $cflags -o "$OUT/s61helper$suffix" "$HERE/s61helper.c" "$HERE/usb.c" "$HERE/display.c" "$INC/screens.o" "$HERE/levels.c" "$HERE/meters.c" "$HERE/window.c" "$HERE/wave.c" "$HERE/sequences.c" "$HERE/scale.c" "$HERE/effects.c" "$HERE/instruments.c" "$HERE/notes.c" "$HERE/library.c" -pthread \
        "$libdir/libasound.so.2" -Wl,-rpath-link,"$libdir" -Wl,--allow-shlib-undefined -lm -ldl
    $cc-gcc $cflags -shared -fPIC -o "$OUT/libs61launch$suffix.so" "$HERE/s61launch.c"
    $cc-strip "$OUT/s61helper$suffix" "$OUT/libs61launch$suffix.so"
    for f in "$OUT/s61helper$suffix" "$OUT/libs61launch$suffix.so"; do
        file "$f"
        $cc-readelf -d "$f" | grep NEEDED
        $cc-objdump -T "$f" | grep -oE 'GLIBC_[0-9.]+' | sort -Vu | tail -1
    done
}

GEN1=${1:?usage: build.sh GEN1_LIBDIR GEN2_LIBDIR (- skips one)}
GEN2=${2:?usage: build.sh GEN1_LIBDIR GEN2_LIBDIR (- skips one)}
[ "$GEN1" = - ] || build arm-linux-gnueabihf "$GEN1" "" -march=armv7-a -mfpu=neon-vfpv4 -mfloat-abi=hard
[ "$GEN2" = - ] || build aarch64-linux-gnu "$GEN2" 64 -march=armv8-a
