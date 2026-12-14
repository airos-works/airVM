#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
source "${AIROS_SDK:-/data1/airos/sdk}/x86_64/env.sh"
stage=$PWD/build/package
rm -rf "$stage"
mkdir -p "$stage"/{apps,lib/airVM,data/airVM/firmware,data/deskbar/menu/Applications} artifacts
"${CROSS}strip" -o "$stage/apps/airVM" build/airVM
(cd resources && "$TOOLS/rc/rc" -o ../build/airVM.rsrc airVM.rdef)
"$TOOLS/xres" -o "$stage/apps/airVM" build/airVM.rsrc
"$TOOLS/resattr/resattr" -O -o "$stage/apps/airVM" build/airVM.rsrc
cp build/engine/qemu-system-x86_64 "$stage/lib/airVM/"
cp build/engine/firmware/{bios-256k.bin,vgabios-stdvga.bin,kvmvapic.bin,uefi.fd,vars.fd,edk2-licenses.txt} "$stage/data/airVM/firmware/"
cat build/engine/firmware/{vars,uefi}.fd > "$stage/data/airVM/firmware/ovmf.bin"
mkdir -p "$stage/documentation/packages/airvm"
cp build/tpm/libtpms/LICENSE "$stage/documentation/packages/airvm/libtpms-license.txt"
cp build/engine/qemu-*/{COPYING,COPYING.LIB,LICENSE} "$stage/documentation/packages/airvm/"
cp README.md "$stage/documentation/packages/airvm/"
cp tools/fetch-iso "$stage/data/airVM/"
ln -s ../../../../apps/airVM "$stage/data/deskbar/menu/Applications/airVM"
cp resources/PackageInfo "$stage/.PackageInfo"
version=$(awk '$1 == "version" {print $2}' resources/PackageInfo)
out="$PWD/artifacts/airvm-$version-x86_64.hpkg"
rm -f "$out"
"$TOOLS/package/package" create -C "$stage" "$out"
