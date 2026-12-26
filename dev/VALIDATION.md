# Validation for wrapper 1.0.8 (Build 10)

## Release layout

For 1.0.7 the first-run download was tested in an empty data directory. All 36 installed files matched the repository archive byte for byte. The release test also verifies the separation of the two archives, rejects a bad pack, checks reinstallation after a missing font and exercises the three-disk gate. Both test programs install the repository pack locally for repeatable offline checks.

From the repository root, verify the local archive before extracting it.

```sh
RELEASE_DIR="$(mktemp -d)"
BASE_URL="https://github.com/ProfDrLuigi/MacRecomp_A-Train_III/releases/download/v1.0.8"
curl -fLsS "$BASE_URL/A-Train-III-macOS-universal-1.0.8.zip" -o "$RELEASE_DIR/A-Train-III-macOS-universal-1.0.8.zip"
curl -fLsS "$BASE_URL/SHA256SUMS" -o "$RELEASE_DIR/SHA256SUMS"
(cd "$RELEASE_DIR" && shasum -a 256 -c SHA256SUMS)
shasum -a 256 work.zip
export MTL_HUD_ENABLED=1
python3 -B dev/tests/release.py "$RELEASE_DIR/A-Train-III-macOS-universal-1.0.8.zip" "$HOME/Downloads/a-train.zip"
```

The [release test](tests/release.py) checks the ZIP member list and CRCs, extracts the app into a temporary directory, verifies its code signature, macOS 11.0 deployment target in both slices of all four Universal 2 binaries, and checks dependency paths and modern asset checksums. It compares bundle files with original archive members and reconstructed resources. It also checks the two executables for whole embedded disk or cache payloads of at least 64 bytes.

The importer tests cover the following cases.

| Input or action | Expected result |
| --- | --- |
| Empty data directory or only Color.dsk | Both programs remain unavailable |
| Missing image, changed byte, wrong image with the right filename, malformed ZIP | Import fails before replacing verified files |
| Supported ZIP with the extra Editor.dsk and manuals | The three required disk images and four optional PDF manuals are copied into local data |
| Folder with exactly three verified images, or one selected alongside the other two | Import succeeds |
| Remove or change any cached disk while the generated resources still exist | Both executables refuse to start |
| Damage the generated files but keep the disks intact | All 33 generated files are restored |
| Decode color pictures from the imported disk | 146 pictures covering 1,515,614 pixels |

## Runtime

The [integration runner](tests/integration.py) uses hidden windows, Metal, isolated preferences and a dummy audio device. See [build commands](BUILD.md#verify-the-result) for invocation. Run one suite at a time per app path. Starting the editor can pause a concurrent game using the same bundle. A successful run clears its temporary files. If the run fails, its first line gives the private diagnostics directory. It contains original data and must stay local.

- Open a saved game directly from the start screen. Cancel the file picker, retry with OK and return to the first scenario. Verify that quitting the chooser exits cleanly.
- Select both station sizes with the bottom toolbar at 3× map zoom. Check all four corners of the yellow footprint in the Metal output.
- Open the ski resort advisor in all nine game languages. Verify the rendered heading in both Mac Roman and UTF-8.
- Open the fifth scenario and operate a junction from the modern timetable. Check that the diagram changes route and all three action buttons register a press.
- For a visual check, place both ski resort layouts on matching slopes and both sizes of amusement park. Follow moving objects over tile boundaries, rotate the map through all four views and check the lift stations after dark.
- Start the editor from the game menu, check for a single child process and verify the game remains paused.
- Confirm the plain A-Train III title, the modern blank landscape and all six original editor examples.
- Detect the runway in Example 5. Force a rescue during each type of arrival and check the phase order and altitude from approach through dispatch, foam, extinguishing and takeoff. The second run also rotates the map through 90°, 180° and 270°. The normal random schedule is independent of this hidden test mode.
- For a visual check at 5×, use the same hidden editor setup with `MR_TEST_AIRPORT_RESCUE=0,5.65,0,2` to hold the foam phase. Check the wing behind the hangar after three quarter-turns, the truck at the open door at 1.8 seconds and the closed bay at 14.7 seconds. Use `MR_TEST_OVERFLIGHT=5,1` for the light helicopter. The last number selects helicopter types 0 through 3.
- Paint water, verify the saved tile values, capture audio data and reopen the saved map in the editor and game.
- Confirm the Island brush converts water into land with the panel scaled to 140%.
- Switch graphics, change resolution and check independent settings. Select Japanese, Simplified Chinese, Dutch, Greek and Italian during startup in both applications and check the File menu text.
- Open Preferences with the gear on each modern game toolbar and through Options in the classic game and the editor. Apply and cancel changes to the resolution, toolbar scale and position, language, cursor, edge scrolling, menu visibility, lot boundaries and graphics. Verify the Apple menu and the absence of Edit and View.
- With the bottom toolbar at 150%, check the saved floating position after an attempted drag and click tools in the game and editor. Check cursor scaling on a large display with both the railway cursor and the macOS arrow.
- Reveal the game menu with the pointer and Tab. Check that the modern vertical layout keeps the date, time, assets and cash together at the bottom and omits the top balances. Confirm that the classic vertical layout retains its balances.
- Check all four scroll directions and ensure the map stays still when scrolling is off, over controls or in a modal dialog.
- Compare a three-year loan due date and the clock with the simulation calendar.
- At night in the first scenario, sample the Metal output by the factory at 4× zoom. Check for bright seams in the grove and verify that both treetops cover the river with open water between them.
- Cycle through all five zoom levels at the map edge with the mouse wheel and the toolbar in modern mode. Check tile coverage at each level and exercise the classic zoom and speed buttons.
- Check actual window resizing during pause and when choosing a resolution in Preferences.
- Run `tests/native_menus.py` to verify native menus in all nine host languages, independently of the game language.
- Check that both HTML guides contain all nine languages (11 game chapters and six editor chapters per language). Open the Japanese and Greek game handbooks and Italian editor handbook in WebKit at 130%, 70% and 160%. The locally prepared German OCR reader also rendered at 150%, and its German, English and French searches and history navigation passed.

The original Universal 2 build also passed a local byte comparison of the four reconstructed forks, 22 relocated CODE files and six original example maps against the private development build. The blank seventh example was checked separately. Both SDL libraries loaded from the packaged Frameworks directory. The [screenshots](../screenshots) show the modern renderer, stock labels and launcher.

## Limits

These checks cover the specific Macintosh disk set in [media.json](media.json). Other releases and repacked disk images are outside the tested configuration. The build targets Big Sur and later, with testing on an Apple silicon Mac under macOS 27.3. The full integration suite was previously run on arm64. For 1.0.5, the archive and import checks ran on both architectures. Focused gameplay checks on arm64 included switches, advisor languages, map zoom, night rendering, edge scrolling and classic controls. Focused runtime tests under Rosetta cover the Intel slice, including game/editor startup, automatic pause, resolution and language switching, and classic controls. The broader Intel automation at maximum map coverage ran too slowly to complete its menu clicks within the test deadline. Runtime verification on an actual macOS 11.0 installation and physical Intel hardware remains outstanding. The tests do not cover every map, timetable or language string. Signature verification is local and does not include Apple notarization.
