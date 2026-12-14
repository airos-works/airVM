#!/usr/bin/env bash
# Make a tiny El Torito CD and a marked, disposable VM in a new directory.
set -eu
cd "$(dirname "$0")/.."
dir=$(mktemp -d "$PWD/build/media.XXXXXX")
mkdir "$dir/cd" "$dir/Boot test"
nasm -f bin tests/boot.asm -o "$dir/cd/boot.bin"
xorriso -as mkisofs -quiet -b boot.bin -no-emul-boot -boot-load-size 4 \
	-o "$dir/Boot.iso" "$dir/cd"
printf 'airVM disposable installation test' > "$dir/marker"
truncate -s 512 "$dir/marker"
qemu-img create -f qcow2 "$dir/Boot test/disk.qcow2" 1G
qemu-io -f qcow2 -c "write -s $dir/marker 512 512" "$dir/Boot test/disk.qcow2"
echo 'airVM1 5 512 1 1 "/boot/home/airVM/Boot.iso"' > "$dir/Boot test/settings"
echo "$dir"
