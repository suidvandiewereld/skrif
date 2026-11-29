# Skrif

Skrif is a Bible study app for Windows and Linux, written in C++20. It reads the KJV with Strong's numbers beside the Afrikaans 1933/53, the Geneva 1599, Young's Literal and the Douay-Rheims, with the Hebrew and Greek parsed word by word. It also holds a four Gospel harmony with word level comparison, a relief map of the Bible lands with Paul's and Abraham's journeys, the Reformed, Lutheran and Catholic confessions, and an introduction to each of the 66 books.

The Windows build draws with Direct2D, DirectWrite and Direct3D 11. The Linux build draws with Skia on OpenGL and takes its window from SDL2.

## Running on Windows

Download `skrif.exe`, `skrif.pack` and `skrif.map` from the latest release and put them in this folder beside `fonts` and `content`.

## Running on Linux

Download `skrif-linux-x64.tar.gz`, `skrif.pack` and `skrif.map` from the latest release. The app needs SDL2, fontconfig and OpenGL on Ubuntu 24.04 or a newer system.

```bash
sudo apt install libsdl2-2.0-0 libfontconfig1 libgl1
tar -xzf skrif-linux-x64.tar.gz
mv skrif.pack skrif.map skrif/
skrif/linux/install.sh
```

`install.sh` adds Skrif to the application menu and links `~/.local/bin/skrif`. Set `SKRIF_SCALE` to override the display scale.

## Building on Windows

`build.bat` finds Visual Studio with the C++ tools, then builds with CMake and Ninja. It writes `skrif.exe` here and the tools to `build`.

## Building on Linux

```bash
sudo apt install build-essential cmake ninja-build pkg-config curl unzip libsdl2-dev libgl-dev libfontconfig-dev libpng-dev zlib1g-dev
linux/build.sh
```

`linux/build.sh` downloads Skia m144 from JetBrains skia-pack, checks its SHA256 and unpacks it under `~/.local/share/skrif`. It writes `skrif` here and the tools to `build/linux`. `linux/package.sh` writes the release archive.

## Data

```mermaid
flowchart LR
    data["raw sources"] --> pack["skrif-pack"] --> p["skrif.pack"]
    data --> map["skrif-map"] --> m["skrif.map"]
    p --> app["skrif"]
    m --> app
    content["content/*.md"] --> app
```

```powershell
build\skrif-pack.exe C:\BibleStudy\data skrif.pack
```

```powershell
build\skrif-map.exe C:\BibleStudy\data skrif.pack skrif.map
```

## Layout

`src/core` holds the canon, library, search, parallels, calendar, user data and the file calls for each system. `src/ui` holds the reader, study pane, map and church screens, with the drawing and window code in `src/ui/win` and `src/ui/linux`. `src/tool` holds the packer, the map builder, the content checker and the icon drawer. `content` holds the book introductions, the parallels table, the journeys, the disputed readings and the church emblems.

## Sources

The KJV with Strong's comes from CrossWire. The Afrikaans 1933/53 comes from getbible.net under the Bybelgenootskap licence for non commercial use. The Hebrew and Greek texts, parsing and lexicons come from STEPBible under CC BY 4.0. Cross references and place identifications come from OpenBible.info under CC BY 4.0. Terrain comes from the Mapzen Terrarium tiles. The confessions come from Creeds.json. Geist Serif, EB Garamond and Ezra SIL are under the SIL Open Font License. The Linux build includes Skia under its BSD licence.
