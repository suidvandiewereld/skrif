#!/usr/bin/env bash
set -euo pipefail
release=m144-e2e6623374-4
name=Skia-$release-linux-Release-x64.zip
sum=895628ecaf8f60dee5b4c3b04574a290335408049110a008d79ad4668382a79b
dest=${SKIA_DIR:-$HOME/.local/share/skrif/skia-$release}
if [ -e "$dest/.complete" ]; then
    echo "$dest"
    exit 0
fi
mkdir -p "$dest"
zip=$(mktemp)
trap 'rm -f "$zip"' EXIT
curl -fL --progress-bar -o "$zip" "https://github.com/JetBrains/skia-pack/releases/download/$release/$name"
echo "$sum  $zip" | sha256sum -c - >&2
unzip -q -o "$zip" -d "$dest"
touch "$dest/.complete"
echo "$dest"
