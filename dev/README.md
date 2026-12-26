# Wrapper development

[Project overview](../README.md) · [Local build](BUILD.md) · [Release verification](VALIDATION.md)

A-Train III 1.0.8 (Build 10) targets both arm64 and x86_64 (Universal 2) on macOS 11.0 or later. Macintosh **1.0** identifies the supported game. The two version numbers are independent and appear on separate lines in the launcher.

## What lives here

| Path | Purpose |
| --- | --- |
| [src/Launcher.m](src/Launcher.m) | AppKit launcher, local import panel and disk requirements and SHA-256 checksums |
| [src/GameImport.m](src/GameImport.m) and [media.json](media.json) | Disk checks, resource reconstruction and the blank landscape |
| [build.py](build.py) and [src](src) | HFS reader, segment translation, sound driver preparation and native build |
| [src/atrain-diagnostic](src/atrain-diagnostic) | CMake targets and entry points for the game, Construction Set and build helper |
| [src/macrecomp](src/macrecomp) | Adapted MacRecomp translator, Toolbox runtime, rendering, input, menus and music |
| [stock_names.inc](src/atrain-diagnostic/stock_names.inc) | All 24 company labels, in portfolio order |
| [assets.json](assets.json) and [package.py](package.py) | Modern asset checksums, application layout, signing and ZIP creation |
| [help](help) and [tests](tests) | Illustrated multilingual HTML guides and local test programs |

## From disk images to a running map

**At build time**, the scripts open the three verified HFS images, locate the resource forks and generate an index of byte ranges. They relocate the program segments and translate them into C. A temporary helper lets the game's own loader prepare its sound driver for translation. The compiler builds separate native executables for the game and editor. Keep the entire build directory private. It contains original data and generated code.

**On first launch**, the launcher uses the signed `Work.plist` manifest to download the project pack from this repository. It checks the archive size and SHA-256, extracts into a temporary directory, validates the files and installs the complete directory in one operation. Later starts check the installation receipt and file sizes. The launcher prompts for the disks only after the pack is ready.

**At import time**, the launcher reads the three named images. It verifies all three hashes before writing any of them to the application support directory. Selecting one disk in Finder tells the importer to look for the other two beside it. When supplied, the four optional PDF manuals and addenda are copied into local data. The launcher fetches the project pack from GitHub. All Macintosh game data comes from the local import.

**At launch time**, each executable verifies the local disks and recreates missing or changed cache files from those bytes. The two applications use four resource forks, 22 relocated CODE entries and six reconstructed editor examples. A seventh landscape starts with grass, no buildings and no vehicles. The modern editor offers this blank starting point in addition to the examples.

The company labels are applied to a copy of the loaded string table in memory. Both renderers see the same names. The original disks and portfolio indices stay intact.

## Local data

The default base directory is `~/Library/Application Support/A-Train III/`. `Disks/` holds the verified copies and `GameData/` is a rebuildable cache. `Manuals/` holds optional user-imported original PDFs and locally prepared OCR readers. Save custom scenarios and games elsewhere. The two programs keep independent preferences. For tests, `ATRAIN_DATA_ROOT` redirects the disk and cache directories. The integration runner also redirects preferences.

The release ZIP contains the signed native app, launcher artwork, supporting libraries, notices and the pack manifest. The separate [work.zip](../work.zip) contains the modern visuals, music, font and multilingual HTML guides. It excludes disk images, extracted Macintosh resource forks, raw code files, scenario files, scanned manuals and the build-only helper. Keep those exclusions when preparing a release.

## Credits

The adapted MacRecomp code retains its [MIT license](LICENSE-macrecomp). The application includes the SDL and font notices. See [Credits.txt](Credits.txt) for the other components. Do not assume that the code license applies to the game, new artwork or recordings.
