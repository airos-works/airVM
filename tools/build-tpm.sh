#!/usr/bin/env bash
# Invoked by the private copy of linuxvm's build script after staging OpenSSL.
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
out=$root/build/tpm
sys=$LINUXVM_BUILD/qemu-deps/boot/system
src=$out/libtpms
mkdir -p "$out" "$sys/develop/headers/libtpms"
if [[ ! -d $src/.git ]]; then
	git clone --depth=1 -b v0.10.3 https://github.com/stefanberger/libtpms.git "$src"
fi
cd "$src"
[[ $(git rev-parse HEAD) == e09759c53e2184f5a4865f21aa03ef7036e29bbb ]]
if ! git apply --reverse --check "$root/qemu/libtpms-haiku.patch" 2>/dev/null; then
	git apply "$root/qemu/libtpms-haiku.patch"
fi
if [[ ! -f config.status ]]; then
	autoreconf -fi
	./configure --host=x86_64-unknown-haiku --disable-shared --enable-static \
		--without-tpm1 --with-tpm2 --with-openssl CFLAGS="-O2 -fPIC -D_BSD_SOURCE" \
		LIBS="-lbsd -lnetwork"
fi
make -C src -j"${JOBS:-8}"
cp src/.libs/libtpms.a "$sys/develop/lib/"
cp include/libtpms/*.h "$sys/develop/headers/libtpms/"
if ! grep -q 'airVM attaches' "$1/target/i386/nvmm/nvmm-all.c"; then
	patch -s -d "$1" -p1 < "$root/qemu/nvmm-firmware.patch"
fi
# This private QEMU uses libtpms in place of the swtpm socket transport.
backend=$1/backends/tpm
if ! cmp -s "$root/qemu/airvm-tpm.c" "$backend/tpm_emulator.c"; then
	cp "$root/qemu/airvm-tpm.c" "$backend/tpm_emulator.c"
fi
if ! grep -q "'tpms'" "$backend/meson.build"; then
	sed -i "s/files('tpm_emulator.c')/[files('tpm_emulator.c'), cc.find_library('tpms'), cc.find_library('crypto')]/" "$backend/meson.build"
fi
