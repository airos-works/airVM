#!/bin/bash
# Boot the disposable fixture with the installed engine on x86_64 air/OS.
# Run against the unmodified directory produced by tests/media.sh.
set -euo pipefail
src=${1:?Pass the directory containing Boot.iso and the Boot test folder}
engine=/boot/system/lib/airVM/qemu-system-x86_64
firmware=/boot/system/data/airVM/firmware
dir=$(mktemp -d)
pid=
stop() {
	if [[ -n $pid ]]; then
		kill "$pid" 2>/dev/null || true
		wait "$pid" || true
		pid=
	fi
}
trap 'stop; rm -rf -- "$dir"' EXIT
cp "$src/Boot.iso" "$dir/"
cp "$src/Boot test/disk.qcow2" "$dir/test.qcow2"
cd "$dir"
for mode in cd disk; do
	media=()
	expect='booted from the virtual hard disk'
	if [[ $mode == cd ]]; then
		media=(-drive if=ide,index=2,media=cdrom,format=raw,readonly=on,file=Boot.iso -boot order=c,once=d)
		expect='installed from CD'
	fi
	"$engine" -L "$firmware" -machine q35 -accel nvmm -cpu host -smp 2 -m 512 \
		-display none -vga std -monitor none -debugcon "file:$mode.txt" \
		-serial none -parallel none -net none \
		-drive if=ide,index=0,format=qcow2,file=test.qcow2 "${media[@]}" &
	pid=$!
	for ((i=0; i<300; i++)); do
		kill -0 "$pid" || break
		if [[ -s $mode.txt ]] && grep -qF "$expect" "$mode.txt"; then break; fi
		sleep 1
	done
	grep -F "$expect" "$mode.txt"
	stop
done
