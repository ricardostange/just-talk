#!/usr/bin/env bash
set -euo pipefail

root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
output=${1:-"$root/out/just-talk-linux.pyz"}
stage=$(mktemp -d)
trap 'rm -rf -- "$stage"' EXIT
for file in __main__.py feedback.py speech.py whisper_local.py x11.py; do
    cp -- "$root/linux/$file" "$stage/"
done
mkdir -p -- "$(dirname -- "$output")"
python3 -m zipapp "$stage" -c -p '/usr/bin/env python3' -o "$output"
printf 'Built %s\n' "$output"
