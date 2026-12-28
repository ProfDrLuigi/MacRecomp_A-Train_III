# A-Train III for macOS and Windows

Build a railway, watch a city grow around it, then ride the evening train home. This independent project brings the Macintosh edition of **A-Train** and its **Construction Set** to macOS and Windows. Play with the original artwork or switch to a new isometric landscape with animated trains, lit buildings and a redesigned interface.

## Download 1.0.8 (Build 10)

| Platform | Wrapper | SHA-256 |
| --- | --- | --- |
| macOS 11.0 or later · Apple silicon and Intel | [macOS Universal 2 ZIP](https://github.com/ProfDrLuigi/MacRecomp_A-Train_III/releases/download/v1.0.8/A-Train-III-macOS-universal-1.0.8.zip) | [macOS checksum](https://github.com/ProfDrLuigi/MacRecomp_A-Train_III/releases/download/v1.0.8/SHA256SUMS) |
| Windows 10 or 11 · x64 | [Windows x64 ZIP](https://github.com/ProfDrLuigi/MacRecomp_A-Train_III/releases/download/v1.0.8/A-Train-III-Windows-x64-1.0.8.zip) | [Windows checksum](https://github.com/ProfDrLuigi/MacRecomp_A-Train_III/releases/download/v1.0.8/SHA256SUMS-windows) |

[Release notes](https://github.com/ProfDrLuigi/MacRecomp_A-Train_III/releases/tag/v1.0.8) · [Getting started](#getting-started) · [Build for macOS](dev/BUILD.md)

**Both editions require your own three Macintosh disk images.** The launcher downloads the modern graphics, soundtrack and guides on first launch.

[![An express train passes through town in the modern view with the camera following Train 2](screenshots/ride-along.jpg)](screenshots/ride-along.jpg)

*Riding with Train 2. Select a train on the map or open Satellite, pick its number and choose **Ride along**.*

<details open>
<summary><strong>Original Macintosh graphics</strong></summary>

[![Original Macintosh color graphics with the matching classic toolbar zoom and speed controls](screenshots/original.jpg)](screenshots/original.jpg)

*To use the original color graphics, click the gear beside the speed controls and select **Graphics – Original**. To switch back, choose **Options → Preferences → Graphics – Modern**. The added zoom and speed buttons also take on the classic toolbar's colors and appearance.*

</details>

## Getting started

### Windows x64

1. Extract the entire ZIP into a folder and run **A-Train III.exe**. Keep the DLLs and **A-Train Construction Set.exe** in the same folder. The ZIP includes all third-party runtime libraries.
2. Connect to the internet for the first launch. The launcher downloads and verifies [work.zip](work.zip), which contains the artwork, music and guides. If the download fails, click **Select work.zip …** and choose a local copy of the project pack.
3. Click **Import files …** and choose your Macintosh **a-train.zip** or one of the three disk images in a folder containing all three. After verification, choose **Play** or **Construction Set**.
4. To play the new soundtrack, open **Preferences**, enable **Use Music**, select **Music – Modern** and confirm with **OK**. You can change the soundtrack during play. Press **F1** to open the guide.

Windows stores the imported disks, project pack and settings in `%LOCALAPPDATA%\A-Train III\`. To update, extract the new ZIP and start the new executable. The launcher reuses your imported disks and settings.

### macOS

1. Unzip the **wrapper** above, move **A-Train III.app** to Applications and open it. This build is ad hoc signed. Apple has not notarized it.
2. On first launch, connect to the internet. The launcher downloads [work.zip](work.zip) from this repository, verifies its SHA-256 checksum and installs the modern artwork, music, font and illustrated guides in `~/Library/Application Support/A-Train III/work/`. If the connection drops, click **Try again**.
3. When the download finishes, the launcher checks for your three Macintosh disks. If you have already imported them, go straight to **Play** or **Construction Set**. Otherwise click **Import files…** and select your Macintosh **`a-train.zip`** or the folder containing all three disk images.
4. Once the launcher shows **All three disks verified**, both programs work offline. You can open the editor later from the game's **File** menu.

<p align="center">
  <img src="screenshots/launcher.png" width="640" alt="The native launcher after a successful disk import, with Play and Construction Set enabled">
</p>

### Where to find the Macintosh edition

Search Google for **`a-train.zip`** or look for **A-Train** at **Macintosh Repository** or **Macintosh Garden**. Use your own copy of the Macintosh game and Construction Set. Before import, the launcher shows the three required disk images and their SHA-256 checksums.

| Required disk | SHA-256 |
| --- | --- |
| `BW.dsk` | `1c248dcb4f341e4d9a1ce53eae8be14627f051af35e1f7ef67c6d0a429aa5214` |
| `Color.dsk` | `67ab7f7100b5850bdf33ba18d55e9cf2f792c07580d987fae408f69f978edaf6` |
| `ConstructionSet.dsk` | `4d0ec8a1962cebf1e62017b24d6b5ca7b00272de9cbd4ee8533d1e1355a14791` |

**All three disks are required** for both launch options. The extra `Editor.dsk` in the archive is a separate editor and is ignored. The wrapper checks the contents of each disk against [known SHA-256 values](dev/media.json). It keeps the three verified images and reconstructs the resources locally in `~/Library/Application Support/A-Train III/` on macOS and `%LOCALAPPDATA%\A-Train III\` on Windows. After import you can play offline. Save your own maps outside the generated `GameData` folder.

## What's new in 1.0.8 (Build 10)

### Windows x64

The first Windows release includes the game, Construction Set, both graphics modes and both soundtracks. The Windows launcher verifies the same Macintosh disks as the macOS edition. The bundled AAC decoder plays the 17 modern tracks through SDL. The game and editor were tested together with the Windows launcher.

### macOS

- **Loading a saved game** · Click **Saved Game** on the start screen to open the macOS file picker immediately. If you cancel the picker, use **OK** to try again or select a scenario. Fixed an error when leaving the start screen.
- **Station construction** · The previews for small and large stations now show the platform on the correct side of the track. The yellow outline stays on the building site with the bottom toolbar in use.
- **Station removal** · In modern graphics mode, removing a station leaves grass on the cleared tiles. Storage yards keep their paving.
- **Launcher** · Download progress and disk import instructions appear in separate steps. The banner shows the wrapper version and build number below the Macintosh game version.

## Earlier macOS releases

### New in 1.0.7

- **Smaller wrapper** · The app downloads the 81.7 MiB project pack once. Its verified contents stay in Application Support alongside your separate disk import.
- **Map rendering** · Smoother diagonals on storage yards and other terrain, with finer masking at the edges of buildings, trees and scenery as trains pass.
- **Train motion** · Smoother transitions between track cells and more consistent timing when a display callback arrives late.

### New in 1.0.6

- **Offline launcher** · Before import, the launcher lists the required files and copyable SHA-256 checksums in English or German.
- **Smoother train rides** · The camera reuses the visible terrain and draws the newly exposed strips as it moves. Trains keep their spacing on curves and their motion through map rotations.
- **Display timing** · Enable **VSync** to synchronize with the display, or turn it off to set a frame limit from 30 to 240 FPS.
- **Map and controls** · Scroll at all four edges, use the upper left to reveal the menu, and choose a scalable railway or macOS pointer from the intro onward. Click to skip the repeating intro and choose a scenario.
- **Air traffic** · Each runway handles one aircraft at a time. Takeoffs and landings now use a more consistent speed.

### New in 1.0.5

**Amusement parks** · Watch the coaster cars climb and dive, the Ferris wheel turn and the carousel swing out. Flags flutter over the rides and water splashes in the fountain. Both park layouts now form one continuous site.

[![Two amusement parks with roller coasters, Ferris wheels and carousels](screenshots/amusement-parks.png)](screenshots/amusement-parks.png)

**Ski resorts** · Gondolas carry skiers uphill as other cabins descend. Skiers carve turns, leaving tracks and a spray of powder. The runs stay snowy all year and the lift stations light up at night. Both hillside layouts and the animated parks are part of the modern graphics mode.

[![Gondolas and skiers on two slopes facing different directions](screenshots/ski-resorts.png)](screenshots/ski-resorts.png)

**Train operations and map fixes**

- In the modern **Schedule Trains** window, the switch diagram shows the selected route again. **Change Switch**, **Test Run** and **End Test** flash yellow when pressed.
- With smooth train movement enabled, the train comes to a full stop before the freight cars and storage yard change together.
- The ski resort construction advisor now uses the selected game language in all nine languages.
- Scrolling and zooming in modern graphics no longer leave strips of the original graphics or white gaps on hilltops.

### Modern graphics and living scenery

| Morning on the waterfront | The same district after dark |
| :---: | :---: |
| [![Station, factory, houses and waterfront by day](screenshots/day.jpg)](screenshots/day.jpg) | [![Lit windows, train lamps and platforms at night](screenshots/night.jpg)](screenshots/night.jpg) |

**Fixed in 1.0.4** · [Trees along riverbanks](screenshots/riverbank-at-night.png) now overlap the water naturally. The yellow strips and bright outlines that appeared at night are gone.

The complete modern graphics set was AI-generated for this project. The rebuilt landscape, trains, buildings, stations, trees, water and interface artwork give the city a consistent, detailed isometric appearance. Switch between the modern and original graphics at any time.

- Detailed train carriages, factories, houses, offices, leisure buildings, station platforms, continuous rails and curves, bridge crossings and end-of-track buffers.
- Seamless agricultural fields and pastures, smoother coastlines, rivers and terrain edges, and clearly marked factory and material storage yards. Removing track restores the appropriate ground.
- Improved depth sorting and placement around tracks, trains and buildings, plus aligned train direction arrows and matching station orientation previews.

### Animated wildlife, airports and random flyovers

The modern landscape includes a variety of animated animals and randomly timed events in the sky.

- **Ducks** swim and turn on bodies of water, occasionally visiting smaller landscaped ponds. They bob as they swim and leave ripples and wakes behind them.
- **Cattle** walk and graze independently on pastures, with animated legs, heads and tails.
- **Birds** appear in the sky at random intervals, including daytime birds of prey and nocturnal owls, with animated wings and varying flight paths.
- **Airports** receive automated arrivals and departures on complete runways. Half the flights take off in the direction they landed. The others turn around. The control tower has a red beacon and a rotating radar antenna.
- **Airport fire and rescue** responds to an engine fire about once every 20 takeoffs and landings combined. The firehouse door opens, a fire engine drives out with flashing blue lights, and a stream of foam puts out the flames. Once the crew returns to the firehouse, the aircraft takes off again. The event is visual and leaves the simulation and company finances unchanged.
- **Aircraft liveries** include seven colour schemes, from navy and gold inspired by Ryanair to green, yellow and blue stripes inspired by Condor. Each aircraft keeps its colours through arrival, turnaround and departure.
- **Four helicopter types** fly over the map, including a Bell 47–inspired light helicopter with a bubble canopy and open tail boom, a red utility helicopter, a yellow rescue helicopter with an enclosed tail rotor and a tandem-rotor transport. Look for their moving shadows and navigation lights.
- **Random flyovers** include small aircraft and larger planes. The timing, direction, route and altitude vary.
- Airborne objects continue travelling until they reach the far edge of the map. Their routes remain consistent as you pan, zoom or rotate the view.
- **Animated water ripples and fountains** bring lakes, ponds and parks to life.

[![Airport fire engine spraying foam onto a jet engine beside the hangar in modern graphics](screenshots/airport-rescue.png)](screenshots/airport-rescue.png)

### Dynamic lighting and smooth trains

- Day and night lighting transitions with individually lit house, office and factory windows. Lights vary across buildings and fade in and out over time.
- Illuminated windows cast soft pools of warm light onto the surrounding ground.
- Moving trains have directional headlights with dynamic light cones that follow their direction and illuminate the ground and nearby building façades. Passenger windows, red rear lights and illuminated platforms add to the night scene.
- Train movement is interpolated for smooth curves, carriage positions and braking near stops.
- Watch the storage yard as a freight train brakes. The crates stay in place until the last car stops.

### Map navigation and train-following camera

| Find your train | See what you own |
| :---: | :---: |
| [![Satellite map with a train selected and Ride along available](screenshots/satellite.jpg)](screenshots/satellite.jpg) | [![Green shading on owned properties and a toolbar tooltip](screenshots/property.jpg)](screenshots/property.jpg) |

| Control | Function |
| --- | --- |
| Top edge of the game window or **Tab** | Reveal the in-game menu. With edge scrolling enabled, use the left quarter of the top edge. Press Tab again or Esc to hide the menu. |
| Arrow keys | Move the map in four directions |
| Drag with the right mouse button | Pan the map directly |
| Right-click without dragging | Close the current panel or menu |
| Mouse wheel or trackpad scroll | Zoom in and out around the pointer |
| Toolbar − / + | Select one of the five map zoom levels (1× to 5×) |
| Rotation button (modern graphics) | Rotate the map in 90-degree increments through all four viewing directions |
| Satellite | Overview of the map with direct map navigation, train selection and adjustable panel size |
| Click a train or choose Ride along in Satellite | Follow the moving train with the camera |

**Ride along** is a new feature. Click any active train directly on the tracks, or select its number in the Satellite train registry. The camera follows the train as it travels across the map. Stop following at any time to return to free navigation.

### Expanded controls and interface

| Vertical toolbar and status strip | Fixed bottom toolbar |
| :---: | :---: |
| [![The vertical toolbar and the new black status strip showing date, time, assets and cash](screenshots/status-strip.jpg)](screenshots/status-strip.jpg) | [![The fixed bottom toolbar with date, time and cash on the right](screenshots/bottom-toolbar.jpg)](screenshots/bottom-toolbar.jpg) |

**Since 1.0.3** · The in-game menu hides automatically. Move the pointer to the top left or press **Tab** to bring it back. In modern graphics, the gear beside **Speed +** opens Preferences in both layouts.

- **Game speed** has its own minus and plus buttons beneath the zoom controls. Press **P** to pause or resume in modern mode. A large pause indicator appears on screen while the simulation and its animations are paused.
- **Bulldozer** is a new unified demolition tool. Remove your own tracks, stations, buildings and plots without opening each separate construction category. You can also take a train off the tracks and return it to the depot.
- **Property overlay** highlights your company's holdings with translucent green shading. Plot boundaries can also be toggled.
- **Tooltips** explain the modern toolbar icons when you hover over them. Drag the vertical toolbar by its handle to reposition it.
- Enable **Scroll at map edges** to pan by resting the pointer near the edge of the visible map. The left quarter of the top edge reveals the hidden menu. The rest scrolls up. To scroll down, rest just above the bottom toolbar or at the very bottom of the window, below its buttons. Scrolling stops over controls and dialogs.
- **Auto-hide menu** keeps the map in place while the game menu opens above it. Turn this off in **Preferences** to keep the bar visible. The Construction Set keeps its menu visible. In the editor and in classic graphics, use **Options → Preferences**.
- **Railway cursor** uses a gold arrow with a short stretch of track. Clear the checkbox to use the standard macOS pointer. On Retina displays, both arrows scale with the window height and the **Windows** percentage.
- **Toolbar at bottom** in **Preferences** gives you an Amiga-inspired two-row layout in both the game and the Construction Set. It stays fixed across the full width of the window. Turn it off to return to the last position of the vertical toolbar.
- **Redesigned windows** use new artwork, readable native-resolution text, consistent buttons and improved layouts for construction, train selection, timetables, financial reports, stock trading, notifications and save prompts.
- **Preferences** groups sound effects, music playback, day and night, graphics, soundtrack, property lines, language and display options in a single window in both graphics modes. The classic dialog keeps its black-and-white Macintosh styling. Choose a resolution, full screen, smooth zoom, smooth train motion and separate sizes for windows and the toolbar. Confirm with **OK** or use **Cancel** to keep your previous settings. The new zoom and speed controls blend into both graphics modes. Resolution changes resize the window even during an automatic or manual game pause.
- The game and Construction Set save independent display, graphics and language preferences.

## Run the company

With modern graphics and the vertical toolbar, a black strip at the lower left shows the date, time, company assets and available cash. These figures stay visible when the top menu hides. The bottom toolbar shows the date, time and cash on the right.

The redesigned financial panels and paged stock market put balances, quantities, prices and market movements in readable tables. The stock market uses **real company names for all 24 listings in both graphics modes**. For example, `I.B.breM.` appears as **IBM**, alongside companies such as Toyota, Panasonic and Kyocera. The names are editorial choices. Prices and trades follow the game's simulation.

[![The Stock Market window open to listings 17–24, including Toyota and IBM](screenshots/stocks.jpg)](screenshots/stocks.jpg)

## Design your own map

The **Construction Set** is integrated into the same app. Launch it directly from the launcher or from the game's File menu. Opening the Construction Set while the game is running automatically pauses the simulation. Resume in the game with P or Esc when you are ready.

- Start with a new, empty grass map in modern mode or choose one of the six original example maps.
- Shape rivers, lakes, islands and mountains, place airports and harbours, paint land tiles, lay track, build towns and factories, and set the starting capital.
- Modern terrain and construction previews, improved selection buttons, consistent margins and readable dialogs make the editor easier to use.
- Use the same map navigation, resolution, zoom, full-screen and graphics options as in the game. Choose the interface language in **Options → Preferences** in either graphics mode. On macOS you can also use the **Language** menu.
- Save your own scenarios and load them back into the game to test your railway.

| Drawing rivers in the Construction Set | Crops and freight storage in the game |
| :---: | :---: |
| [![Construction Set with the river tool selected](screenshots/construction-set.jpg)](screenshots/construction-set.jpg) | [![A row of storage pads and crates next to connected fields](screenshots/freight.jpg)](screenshots/freight.jpg) |

## Sound, language and help

### AI-generated soundtrack

The complete new soundtrack, like the new graphics, was generated with AI for this project. It reinterprets the classic music in a polished, jazz-influenced 1990s simulation-game style.

- 17 new tracks cover the title screen, introduction, seasons, Bullet Train, game events, short musical cues, success and failure.
- The Christmas sequence includes new renditions of **Silent Night**, **Jingle Bells** and **Deck the Halls**.
- Music and graphics can be switched independently in **Preferences** in both graphics modes, so the original score and original artwork remain available in any combination.

### Eight additional languages

This project adds eight interface translations to the supported English Macintosh edition. German, French and Spanish are joined by Japanese, Simplified Chinese, Dutch, Greek and Italian. Both the game and Construction Set offer all nine languages. The macOS Language menu works from the intro onwards, and the same choice is available in **Preferences** in both graphics modes. The native macOS menus use the host's preferred language independently of the in-game language. The launcher uses English or German.

Menus, toolbar labels and tooltips, dialogs and reports use the selected language. Some game text may still retain original wording.

### Manuals and help

The Help menu opens illustrated, searchable HTML handbooks for the [game](dev/help/index.html) and the [Construction Set](dev/help/construction-set.html), written for this project in all nine supported languages. They explain the railway, timetable, freight, economy, controls, modern rendering, map editing and scenario settings. Browse by topic, search the full guide, navigate back and forward, or change language in the handbook itself. Zoom with the **− / 100% / +** controls or **⌘−**, **⌘+** and **⌘0**.

On macOS, when the verified Macintosh ZIP also contains the original PDF manuals and addenda, import copies them into your local Application Support folder. Open them from Help. Existing locally prepared OCR readers can also be opened from Help. The first-run download includes the newly written guides and screenshots. Original manual files and OCR content stay in the user’s own local data.

## How it works

The build translates the Macintosh 68000 code ahead of time into native executables using [MacRecomp](https://github.com/sp00nznet/macrecomp). A compatibility layer handles the Macintosh Toolbox calls. The macOS edition uses AppKit and SDL with Metal. Windows uses a Win32 launcher and dialogs, SDL with Direct3D and FFmpeg for the modern soundtrack. Both editions run without a classic Mac OS installation.

The [developer folder](dev/README.md) contains the macOS import code, runtime, build scripts and [release checks](dev/VALIDATION.md). Rebuilding requires the same three disk images.

This is an independent fan project. The original game and Construction Set are the work of Artdink and Maxis. See [credits](dev/Credits.txt) and the [MacRecomp license](dev/LICENSE-macrecomp).
