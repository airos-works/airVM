#!/bin/bash
# Run on air/OS after installing the HPKG. Check the backend in isolation.
set -euo pipefail
dir=$(mktemp -d)
trap 'rm -rf -- "$dir"' EXIT
cd "$dir"
mkdir first second
firmware=/boot/system/data/airVM/firmware
engine=/boot/system/lib/airVM/qemu-system-x86_64
for vm in first second first; do
	if [[ ! -e $vm/vars.fd ]]; then
		cat "$firmware/vars.fd" >"$vm/vars.fd"
	fi
	printf 'info tpm\nquit\n' | "$engine" -L "$firmware" -display none -nodefaults \
		-machine q35 -m 512 -accel tcg -cpu max -serial none -monitor stdio \
		-drive "if=pflash,unit=0,format=raw,readonly=on,file=$firmware/uefi.fd" \
		-drive "if=pflash,unit=1,format=raw,file=$PWD/$vm/vars.fd" \
		-tpmdev "emulator,id=tpm0,path=$PWD/$vm" -device tpm-tis,tpmdev=tpm0 >log
	grep 'model=tpm-tis' log
	[[ -s $vm/NVChip && ! -e NVChip ]]
done
[[ ! first/NVChip -ef second/NVChip ]]
echo 'Two TPMs created in separate machine folders and first reopened.'
