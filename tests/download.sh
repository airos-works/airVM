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
echo 'Checksum failure, clean-up, publication and overwrite checks passed.'
