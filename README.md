# Skrif

Skrif is a Bible study app for Windows, written in C++20 on Direct2D, DirectWrite and Direct3D 11 with no third party code. It reads the KJV with Strong's numbers beside the Afrikaans 1933/53, the Geneva 1599, Young's Literal and the Douay-Rheims, with the Hebrew and Greek parsed word by word. It also holds a four Gospel harmony with word level comparison, a relief map of the Bible lands with Paul's and Abraham's journeys, the Reformed, Lutheran and Catholic confessions, and an introduction to each of the 66 books.

## Running it

Download `skrif.exe`, `skrif.pack` and `skrif.map` from the latest release and put them in this folder beside `fonts` and `content`.

## Building

`build.bat` finds Visual Studio with the C++ tools, then builds with CMake and Ninja. It writes `skrif.exe` here and the tools to `build`.

```mermaid
flowchart LR
    data["raw sources"] --> pack["build\skrif-pack.exe"] --> p["skrif.pack"]
    data --> map["build\skrif-map.exe"] --> m["skrif.map"]
    p --> app["skrif.exe"]
    m --> app
    content["content\*.md"] --> app
```

```powershell
build\skrif-pack.exe C:\BibleStudy\data skrif.pack
```

```powershell
build\skrif-map.exe C:\BibleStudy\data skrif.pack skrif.map
```

## Layout

`src\core` holds the canon, library, search, parallels, calendar and user data. `src\ui` holds the window, reader, study pane, map and church screens. `src\tool` holds the packer, the map builder, the content checker and the icon drawer. `content` holds the book introductions, the parallels table, the journeys, the disputed readings and the church emblems.

## Sources

The KJV with Strong's comes from CrossWire. The Afrikaans 1933/53 comes from getbible.net under the Bybelgenootskap licence for non commercial use. The Hebrew and Greek texts, parsing and lexicons come from STEPBible under CC BY 4.0. Cross references and place identifications come from OpenBible.info under CC BY 4.0. Terrain comes from the Mapzen Terrarium tiles. The confessions come from Creeds.json. Geist Serif and EB Garamond are under the SIL Open Font License.
