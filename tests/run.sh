#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build
dir=$(mktemp -d "$PWD/build/test.XXXXXX")
trap 'rm -rf -- "$dir"' EXIT
g++ -std=c++17 -Wall -Wextra -Werror -Isrc tests/machine.cpp src/{Machine,Process}.cpp -o "$dir/test"
"$dir/test" "$dir"
for disk in "$dir"/*/*.qcow2; do
	qemu-img check "$disk"
	qemu-img info "$disk"
	qemu-io -f qcow2 -c 'write -P 0x41 1M 1M' "$disk"
	qemu-io -f qcow2 -c 'read -P 0x41 1M 1M' "$disk"
	qemu-img check "$disk"
done
