#!/usr/bin/env bash
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
data=${XDG_DATA_HOME:-$HOME/.local/share}
if [ ! -x "$root/skrif" ]; then
    echo "Build Skrif first with linux/build.sh, or unpack a release." >&2
    exit 1
fi
for file in skrif.pack skrif.map; do
    [ -f "$root/$file" ] || echo "$file is missing from $root. Download it from the latest release." >&2
done
mkdir -p "$data/applications" "$data/icons/hicolor/256x256/apps" "$HOME/.local/bin"
cp "$root/res/skrif.png" "$data/icons/hicolor/256x256/apps/skrif.png"
ln -sfn "$root/skrif" "$HOME/.local/bin/skrif"
cat > "$data/applications/skrif.desktop" <<ENTRY
[Desktop Entry]
Type=Application
Name=Skrif
Comment=Bible study with the Hebrew, Greek, confessions and maps
Exec="$root/skrif"
Icon=skrif
Terminal=false
Categories=Education;
StartupWMClass=skrif
ENTRY
echo "Skrif is installed. Start it from the application menu or run: $HOME/.local/bin/skrif"
