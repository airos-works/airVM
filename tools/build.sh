#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
source "${AIROS_SDK:-/data1/airos/sdk}/x86_64/env.sh"
mkdir -p build
"${CROSS}g++" --sysroot="$SYSROOT" -specs="$UNWIND_SPECS" -std=c++17 -Wall -Wextra \
	-O2 -g src/*.cpp -o build/airVM -ltracker -lbe
