#!/usr/bin/env bash
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
out=${1:-$root/build/skrif-linux-x64.tar.gz}
stage=$(mktemp -d)
trap 'rm -rf "$stage"' EXIT
mkdir -p "$stage/skrif/linux"
cp -r "$root/fonts" "$root/content" "$root/res" "$stage/skrif/"
cp "$root/linux/install.sh" "$stage/skrif/linux/"
cp "$root/README.md" "$root/linux/THIRD-PARTY-NOTICES.txt" "$stage/skrif/"
cp "$root/skrif" "$stage/skrif/skrif"
strip "$stage/skrif/skrif"
chmod 755 "$stage/skrif/skrif" "$stage/skrif/linux/install.sh"
tar -C "$stage" -czf "$out" skrif
echo "$out"
