#!/usr/bin/env bash
# Reuse the same NVMM port as airDroid, adding a display for unmodified guests.
set -euo pipefail
cd "$(dirname "$0")/.."
root=$PWD
linuxvm=${LINUXVM:-$root/../linuxvm}
out=$root/build/engine
export ARCH=x86_64 LINUXVM_BUILD=$out
export LINUXVM_CACHE=${LINUXVM_CACHE:-/data2/airos/cache/linuxvm}
export AIRVM_ROOT=$root
mkdir -p "$out/source"
cp -R "$linuxvm"/{tools,qemu} "$out/source/"
cp qemu/nvmm-errors.patch "$out/source/qemu/patches/0004-airvm-nvmm-errors.patch"
script=$out/source/tools/build-qemu.sh
sed -i 's/libslirp_devel zlib_devel/& pixman_devel libsdl2_devel openssl3_devel/; s/--enable-slirp /&--enable-sdl --enable-pixman --enable-tpm /; s/ >\/dev\/null$//' "$script"
sed -i '/^accel=(--enable-tcg)/i "$AIRVM_ROOT/tools/build-tpm.sh" "$src"' "$script"
grep -q 'build-tpm.sh' "$script"
grep -q -- '--enable-sdl' "$script"
"$script"
cp "$out"/qemu-*/pc-bios/vgabios-stdvga.bin "$out/firmware/"
bios=$(dirname "$out"/qemu-*/pc-bios/vgabios-stdvga.bin)
bunzip2 -c "$bios/edk2-x86_64-code.fd.bz2" > "$out/firmware/uefi.fd"
bunzip2 -c "$bios/edk2-i386-vars.fd.bz2" > "$out/firmware/vars.fd"
cp "$bios/edk2-licenses.txt" "$out/firmware/"
