#!/usr/bin/env bash
# Exercise the entire CD -> hard disk transition on a disposable PC.
set -euo pipefail
cd "$(dirname "$0")/.."
dir=$(tests/media.sh | tail -1)
cd "$dir"
pid=
stop() {
	if [[ -n $pid ]]; then
		kill "$pid" 2>/dev/null || true
		wait "$pid" || true
		pid=
	fi
}
trap 'stop; rm -rf -- "$dir"' EXIT
for board in pc q35 pc-ahci; do
	machine=${board%-ahci}
	disk=(-drive "if=ide,index=0,format=qcow2,file=Boot test/disk.qcow2")
	cdrom=(-drive if=ide,index=2,media=cdrom,format=raw,readonly=on,file=Boot.iso)
	if [[ $board == pc-ahci ]]; then
		disk=(-device ich9-ahci,id=sata -drive "if=none,id=hd,format=qcow2,file=Boot test/disk.qcow2"
			-device ide-hd,bus=sata.0,drive=hd)
		cdrom=(-drive if=none,id=cd,media=cdrom,format=raw,readonly=on,file=Boot.iso
			-device ide-cd,bus=sata.2,drive=cd)
	fi
	for mode in cd disk; do
		media=()
		expect='booted from the virtual hard disk'
		if [[ $mode == cd ]]; then
			media=("${cdrom[@]}" -boot order=c,once=d)
			expect='installed from CD'
		fi
		rm -f "$mode.txt"
		qemu-system-x86_64 -machine "$machine" -accel kvm -cpu host -smp 2 -m 512 -display none \
			-monitor none -debugcon "file:$mode.txt" -serial none -parallel none \
			"${disk[@]}" "${media[@]}" &
		pid=$!
		for ((i=0; i<450; i++)); do
			kill -0 "$pid" || break
			if [[ -s $mode.txt ]] && grep -qF "$expect" "$mode.txt"; then break; fi
			sleep 0.2
		done
		grep -F "$expect" "$mode.txt"
		stop
	done
	qemu-img check 'Boot test/disk.qcow2'
done
