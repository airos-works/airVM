#!/usr/bin/env bash
# Offline checks. Optionally pass a directory of verified ISOs for full installs.
set -euo pipefail
cd "$(dirname "$0")/.."
dir=$(mktemp -d)
trap 'rm -rf -- "$dir"' EXIT
dest="$dir/Summit test"
echo 'bad ISO' > "$dir/invalid.iso"
reject() {
	if tools/install-guest "$@" >"$dir/log" 2>&1; then
		echo "Unexpected success for $*" >&2
		exit 1
	fi
}
reject haiku "$dest" --iso "$dir/invalid.iso"
grep -q 'SHA-256 verification failed' "$dir/log"
reject airos "$dest" --disk 7
reject haiku "$dest" --disk 257
[[ ! -e $dest ]]
if compgen -G "$dir/.airvm-*" >/dev/null; then exit 1; fi
mkdir "$dest"
echo 'do not replace' >"$dest/disk.qcow2"
reject airos "$dest" --iso "$dir/invalid.iso"
grep -qx 'do not replace' "$dest/disk.qcow2"
echo 'Invalid images, capacity limits and existing destination checks passed.'
if (( $# == 0 )); then exit 0; fi
for os in haiku airos; do
	if [[ $os == haiku ]]; then
		image=Haiku-beta6.iso
		expected='airVM1 1 2048 16 1 ""'
	else
		image=airOS-a1b3d0a.iso
		expected='airVM1 0 4096 16 1 ""'
	fi
	tools/install-guest "$os" "$dir/$os test" --iso "$1/$image" --disk 16
	grep -Fx "$expected" "$dir/$os test/settings"
	qemu-img info --output=json "$dir/$os test/disk.qcow2" | python3 -c '
import json, sys
info = json.load(sys.stdin)
assert info["virtual-size"] == 16 << 30 and info["format"] == "qcow2"
assert "backing-filename" not in info'
done
