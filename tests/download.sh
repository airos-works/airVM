#!/usr/bin/env bash
# Exercise the helper offline with one valid and one corrupt download.
set -euo pipefail
cd "$(dirname "$0")/.."
dir=$(mktemp -d)
trap 'rm -rf -- "$dir"' EXIT
mkdir "$dir/ISO images"
dest="$dir/ISO images/Haiku-beta6.iso"
cat >"$dir/curl" <<'MOCK'
#!/bin/bash
while [[ $1 != -o ]]; do shift; done
printf '%s' "$TEST_CONTENT" > "$2"
MOCK
chmod +x "$dir/curl"
export PATH=$dir:$PATH TEST_CONTENT=fixture
digest=$(printf fixture | sha256sum | cut -d' ' -f1)
sed -E "s/sha=[0-9a-f]{64}/sha=$digest/" tools/fetch-iso >"$dir/fetch"
if TEST_CONTENT=corrupt bash "$dir/fetch" "$dest"; then exit 1; fi
[[ ! -e $dest ]]
bash "$dir/fetch" "$dest"
if bash "$dir/fetch" "$dest"; then exit 1; fi
[[ $(cat "$dest") == fixture ]]
[[ $(find "$dir/ISO images" -mindepth 1 | wc -l) == 1 ]]
TEST_CONTENT=corrupt bash "$dir/fetch" "$dest" --reuse
printf corrupt >"$dest"
if bash "$dir/fetch" "$dest" --reuse; then exit 1; fi
[[ $(cat "$dest") == corrupt ]]
# The air/OS cache contains the ISO, not its compressed download.
air="$dir/ISO images/airOS-a1b3d0a.iso"
printf fixture >"$air"
sed -E "s/image_sha=[0-9a-f]{64}/image_sha=$digest/" tools/fetch-iso >"$dir/check"
bash "$dir/check" "$air" --reuse
echo 'Download, cache verification, clean-up and overwrite checks passed.'
