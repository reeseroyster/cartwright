# Cartwright

**Browse thousands of romhacks, press one button, play.** For Super Nintendo and Nintendo 64, on Linux, with Android to follow.

You bring one clean ROM per game. Cartwright recognizes it by its contents, downloads the patch you pick, checks it, and makes the finished game. It contains no ROMs and never links to any.

<img width="800" alt="Cartwright: home page with game tiles, installed hacks and the Hall of Fame" src="docs/images/home.webp" />

Browsing hacks, a hack's page, and the library of finished games:

<img width="265" alt="Cartwright: browsing Super Metroid hacks" src="docs/images/browse.webp" /> <img width="265" alt="Cartwright: the page for Metroid Super Zero Mission, with screenshots and a Play button" src="docs/images/detail.webp" /> <img width="265" alt="Cartwright: the library of installed games" src="docs/images/library.webp" />

Settings and the keyboard shortcut sheet:

<img width="265" alt="Cartwright: settings for ROM folders, finished games and emulators" src="docs/images/settings.webp" /> <img width="265" alt="Cartwright: keyboard shortcuts" src="docs/images/keys.webp" />

## Use it

1. Put your ROMs in `~/Games/ROMs`, or choose another folder in Settings. Names don't matter, and ZIP and 7z files are fine.
2. Pick a hack and press **Install**.
3. Press **Play**. Cartwright finds common emulators by itself, or you can set your own in Settings.

Finished games go to `~/Games/Cartwright/<console>/<game>/`, so other frontends can use them too. Your ROMs are only ever read.

To install a patch you already have, drop the file on the window. To use a game the catalog doesn't cover, press **Add a game** and give it a ROM.

| Key | |
| --- | --- |
| Arrows, Enter, Esc | Move, open or install, back |
| `/` | Search |
| `1` to `4`, PgUp, PgDn | Switch page |
| `?` | All keys |
| Controller | A opens, B goes back, Y searches, shoulders switch page |

There is a command line too: `cartwright search <words>`, `cartwright install <id>`, `cartwright roms`, `cartwright check`.

Narrow windows switch to a two-column layout:

<img width="240" alt="Cartwright: two-column layout in a narrow window" src="docs/images/narrow.webp" />

## How it treats the fansites

The app never crawls. It ships with an index of every hack (`data/catalog.json.gz`, about 2.5 MB), so browsing and searching happen on your device.

| When | What is requested |
| --- | --- |
| Browsing and searching | Nothing |
| A screenshot comes on screen for the first time | That one picture, kept from then on. Settings can turn this off |
| You press Install, and have the ROM | That one patch, kept from then on |
| You press "Check for new hacks" | One page each from SMW Central and romhacking.com |

At most two requests run at once per site, spaced apart, with a user agent that says what the app is.

| Source | Games | How it is indexed | Patches |
| --- | --- | --- | --- |
| [SMW Central](https://www.smwcentral.net) | Super Mario World, Super Mario 64 | Its JSON API | Direct |
| [romhacking.com](https://romhacking.com) | Super Mario 64 | Its JSON API | Direct, checked against the SHA-1 it publishes |
| [Hylian Modding](https://hylianmodding.com) | Ocarina of Time, Majora's Mask | Its JSON files | Direct |
| [Metroid Construction](https://metroidconstruction.com) | Metroid games | The Wayback Machine's copy | In your browser (below) |
| [ROMhacking.net](https://www.romhacking.net) | Every other SNES and N64 game | Public copies on the Internet Archive | From the Archive when it has the file, otherwise in your browser |

**Sites that check for a browser.** Metroid Construction and ROMhacking.net turn programs away. Cartwright doesn't try to get around that. It opens the hack's page, you press the download link, and it picks the file up from your Downloads folder and patches it.

**The Internet Archive copies.** Patch files come from a September 2021 copy, so a few are older than what the site offers today. The hack's page shows the version you get and links to the original.

## Patches

IPS, BPS, UPS, xdelta (VCDIFF), APS and PPF, alone or inside ZIP, 7z or RAR.

- BPS and UPS patches carry checksums. A wrong ROM is refused and the result is verified.
- IPS has no checksum. The one real trap is the 512 byte copier header some old SNES patches expect. Cartwright uses what the hack's page says, then evidence in the patch. When neither settles it, it says so and offers the other way with one press.
- PPF and some IPS patches for Super Mario 64 expect a ROM extended with a separate tool. Those can't be detected, and the game won't start.

## Build

    sudo pacman -S --needed base-devel cmake ninja qt6-base qt6-declarative qt6-svg qt6-imageformats qt6-wayland libarchive xz zlib sdl3
    bin/build                                   # into build/
    bin/test                                    # patch engine, whole installs, and the window driven by keys
    cmake --install build --prefix ~/.local

`tests/crosscheck.sh` compares the engine with Flips and xdelta3. `tests/look.sh out.png "browse=snes-super-metroid"` photographs the window without a display.

For Android, `bin/android [abi]` builds the app with Qt for Android and the Android SDK. `docs/android.md` covers the kit setup and what the port still needs.

### Rebuilding the index

    tools/build_catalog.py fetch     # hours, on purpose; stop and resume any time
    tools/build_catalog.py build

Responses are kept in `.cache/`. Delete one source's folder there to refresh it. Add a game's tile colors and icon in `data/games.json`.

## Layout

    src/core/      patch engine and ROM handling, plain C++ with no Qt
    src/           catalog, fetcher, installer, library
    src/qml/       the interface
    tools/         the indexer
    docs/android.md

## License

Code is MIT. xdelta3 is Apache 2.0 (`third_party/xdelta3/LICENSE`), Nunito is OFL (`src/fonts/OFL.txt`). Hacks, descriptions and screenshots belong to their authors. Not affiliated with Nintendo or any of the sites above.
