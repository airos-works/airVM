#!/usr/bin/env bash
# Reuse the same NVMM port as airDroid, adding a display for unmodified guests.
set -euo pipefail
cd "$(dirname "$0")/.."
root=$PWD
linuxvm=${LINUXVM:-$root/../linuxvm}
out=$root/build/engine
export ARCH=x86_64 LINUXVM_BUILD=$out
export LINUXVM_CACHE=${LINUXVM_CACHE:-/data2/airos/cache/linuxvm}
mkdir -p "$out/source"
cp -R "$linuxvm"/{tools,qemu} "$out/source/"
cp qemu/nvmm-errors.patch "$out/source/qemu/patches/0004-airvm-nvmm-errors.patch"
script=$out/source/tools/build-qemu.sh
sed -i 's/libslirp_devel zlib_devel/& pixman_devel libsdl2_devel/; s/--enable-slirp /&--enable-sdl --enable-pixman /; s/ >\/dev\/null$//' "$script"
grep -q -- '--enable-sdl' "$script"
"$script"
cp "$out"/qemu-*/pc-bios/vgabios-stdvga.bin "$out/firmware/"
