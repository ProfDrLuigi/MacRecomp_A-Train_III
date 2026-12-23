# A-Train III for Apple silicon

Build a railway, watch a city grow around it, then ride the evening train home. This independent macOS project brings the Macintosh edition of **A-Train** and its **Construction Set** together in one native app. Play with the original artwork or switch to a new isometric landscape with animated trains, lit buildings and a redesigned interface.

**[Download the 1.0.0 wrapper for Mac](https://github.com/ProfDrLuigi/MacRecomp_A-Train_III/raw/refs/heads/main/release/A-Train-III-macOS-arm64-1.0.0.zip)** · [SHA-256](release/SHA256SUMS) · [Setup](#getting-started) · [Build from source](dev/BUILD.md)

**Apple silicon · macOS 26.6 or later · Your own Macintosh game and Construction Set disks required**

[![An express train passes through town in the modern view with the camera following Train 2](screenshots/ride-along.jpg)](screenshots/ride-along.jpg)

*Riding with Train 2. Select a train on the map or open Satellite, pick its number and choose **Ride along**.*

## Getting started

1. Unzip the **wrapper** above, move **A-Train III.app** to Applications and open it. This build is ad hoc signed. Apple has not notarized it.
2. Click **Import files…** and choose your Macintosh **`a-train.zip`** directly. If you have already extracted it, select the folder containing the three disk images.
3. When you see **All three disks verified**, choose **Play** or **Construction Set**. You can also open the editor later from the game's **File** menu.

<p align="center">
  <img src="screenshots/launcher.png" width="640" alt="The native launcher after a successful disk import, with Play and Construction Set enabled">
</p>

### Where to find the Macintosh edition

Look for **`a-train.zip`** (approximately 48.34 MB) under **Download A-Train for Mac** at [Macintosh Repository](https://www.macintoshrepository.org/4768-a-train) or on the [Macintosh Garden A-Train page](https://macintoshgarden.org/games/a-train). Both pages are linked in the launcher. Use a copy you are entitled to use. The original disks, resource files, scenarios and scanned manuals are excluded from this repository and the wrapper ZIP.

| Required disk | What the wrapper reads |
| --- | --- |
| `BW.dsk` | Main game, scenarios, original music and monochrome resources |
| `Color.dsk` | Color graphics |
| `ConstructionSet.dsk` | Map editor and six example maps |

**All three disks are required** for both launch options. The extra `Editor.dsk` in the archive is a separate editor and is ignored. The wrapper checks the contents of each disk against [known SHA-256 values](dev/media.json). It keeps the three verified images and reconstructs the resources locally in `~/Library/Application Support/A-Train III/`. After import you can play offline. Save your own maps outside the generated `GameData` folder.

## The modern view

| Morning on the waterfront | The same district after dark |
| :---: | :---: |
| [![Station, factory, houses and waterfront by day](screenshots/day.jpg)](screenshots/day.jpg) | [![Lit windows, train lamps and platforms at night](screenshots/night.jpg)](screenshots/night.jpg) |

The new artwork covers the railway and the city around it. Follow the rails through curves and over bridges, watch trains brake as they approach a stop and see the windows light up at dusk. Contiguous fields and marked storage yards make it easier to follow the flow of materials from factory to station.

| Find your train | See what you own |
| :---: | :---: |
| [![Satellite map with a train selected and Ride along available](screenshots/satellite.jpg)](screenshots/satellite.jpg) | [![Green shading on owned properties and a toolbar tooltip](screenshots/property.jpg)](screenshots/property.jpg) |

- **Navigate** with the scroll wheel or the five zoom levels in the toolbar. Use the curved arrow to rotate the map.
- **Manage time** with the speed controls below zoom. Press **P** to pause or resume.
- **Inspect and build** with hover tips, an ownership overlay and a bulldozer that removes your own objects across categories.
- **Customize the display** from **View**. Choose a resolution, full screen, window and toolbar scaling, and smooth train motion. The game and editor remember their display settings separately.

## Run the company

The menu bar shows company assets and available cash separately. The stock market uses **real company names for all 24 listings in both graphics modes**. For example, `I.B.breM.` appears as **IBM**, alongside companies such as Toyota, Panasonic and Kyocera. The names are editorial choices. Prices and trades follow the game's simulation.

[![The Stock Market window open to listings 17–24, including Toyota and IBM](screenshots/stocks.jpg)](screenshots/stocks.jpg)

## Design your own map

Start the **Construction Set** on a blank grass map in modern mode or open one of the six examples. Shape rivers, lakes and islands, lay track, place factories and set the starting capital. Save a scenario and open it in the game to test your network.

| Drawing rivers in the Construction Set | Crops and freight storage in the game |
| :---: | :---: |
| [![Construction Set with the river tool selected](screenshots/construction-set.jpg)](screenshots/construction-set.jpg) | [![A row of storage pads and crates next to connected fields](screenshots/freight.jpg)](screenshots/freight.jpg) |

## Sound, language and help

- **Music** and **graphics** switch independently under **View**. Use the original score or a new 17-track soundtrack with seasonal themes, short event cues and holiday arrangements.
- **Language** is available in the macOS menu bar from the intro onward. The game and editor offer English, German, French, Spanish, Japanese, Simplified Chinese, Dutch, Greek and Italian. The launcher uses English or German.
- **Help** opens an English quick start for the [game](dev/help/index.html) or the [editor](dev/help/construction-set.html). The illustrated manuals are in `docs/AT_Manual.pdf` and `docs/CS_Manual.pdf` inside your Macintosh archive.

## How it works

The build translates the Macintosh 68000 code ahead of time into native arm64 executables using [MacRecomp](https://github.com/sp00nznet/macrecomp). A compatibility layer handles the Macintosh Toolbox calls. SDL presents the game through Metal, and AppKit provides the launcher and native dialogs. No classic Mac OS installation is required.

The [developer folder](dev/README.md) contains the import code, runtime, build scripts and [release checks](dev/VALIDATION.md). Rebuilding requires the same three disk images.

This is an independent fan project. The original game and Construction Set are the work of Artdink and Maxis. See [credits](dev/Credits.txt) and the [MacRecomp license](dev/LICENSE-macrecomp).
