#!/usr/bin/env bash
# Make a data CD from selected build files for the guest's CD drive.
set -euo pipefail
if (( $# < 2 )); then
	echo "Usage: $0 OUTPUT.iso BUILD_FILE [BUILD_FILE ...]" >&2
	exit 2
fi
out=$1
shift
if [[ -e $out || -L $out ]]; then
	echo "Choose a new output path. $out already exists." >&2
	exit 1
fi
work=$(mktemp -d -- "$(dirname -- "$out")/.airvm.XXXXXX")
trap 'rm -rf -- "$work"' EXIT
mkdir "$work/files"
for file in "$@"; do
	if [[ ! -f $file || -e $work/files/${file##*/} ]]; then
		echo "Choose regular files with distinct names. Check $file." >&2
		exit 1
	fi
	cp -- "$file" "$work/files/"
done
xorriso -as mkisofs -quiet -J -R -V airVM -o "$work/build.iso" "$work/files"
mv -n -- "$work/build.iso" "$out"
[[ ! -e $work/build.iso ]]
