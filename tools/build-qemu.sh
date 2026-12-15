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
cp qemu/nvmm-display.patch "$out/source/qemu/patches/0005-airvm-nvmm-display.patch"
# linuxvm applies its patch directory only when unpacking QEMU. Also
# upgrade an engine tree cached by an earlier airVM build.
for src in "$out"/qemu-*/.patched; do
	[[ -f $src ]] || continue
	if ! grep -q 'scon->last_frame' "${src%/*}/ui/sdl2-2d.c"; then
		patch -d "${src%/*}" -p1 < qemu/nvmm-display.patch
	fi
done
cp -p sdl/haiku-framebuffer.patch tools/build-sdl.sh "$out/source/"
script=$out/source/tools/build-qemu.sh
sed -i 's/libslirp_devel zlib_devel/& pixman_devel/; s/--enable-slirp /&--enable-sdl --enable-pixman /; s/ >\/dev\/null$//' "$script"
sed -i '/^src=\$BUILD\/qemu-/i source "$ROOT/build-sdl.sh"' "$script"
grep -q 'source "$ROOT/build-sdl.sh"' "$script"
grep -q -- '--enable-sdl' "$script"
"$script"
if readelf -d "$out/qemu-system-x86_64" | grep -F "libSDL2"; then
	echo "Stale dynamic SDL link. Rebuild with a fresh build/engine directory." >&2
	exit 1
fi
bios=$(dirname "$out"/qemu-*/pc-bios/vgabios-stdvga.bin)
cp "$bios"/{vgabios-stdvga.bin,edk2-licenses.txt} "$out/firmware/"
# NVMM boots a combined ROM with volatile variables. Flash writes can stall.
bunzip2 -c "$bios"/{edk2-i386-vars,edk2-x86_64-code}.fd.bz2 > "$out/firmware/ovmf.bin"
