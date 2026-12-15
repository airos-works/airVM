#!/usr/bin/env bash
# Build after tools/build-qemu.sh, using the same private SDL archive.
set -euo pipefail
cd "$(dirname "$0")/.."
cross=$PWD/build/engine/qemu-bin/x86_64-unknown-haiku
"$cross-g++" -std=c++17 -O2 tests/resize.cpp -o build/resize-test \
	$("$cross-pkg-config" --cflags --libs sdl2)
