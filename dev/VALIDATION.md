# Validation for wrapper 1.0.1

## Release layout

From the repository root, verify the local archive before extracting it.

```sh
(cd release && shasum -a 256 -c SHA256SUMS)
export MTL_HUD_ENABLED=1
python3 -B dev/tests/release.py release/A-Train-III-macOS-universal-1.0.1.zip "$HOME/Downloads/a-train.zip"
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

The [integration runner](tests/integration.py) uses hidden windows, Metal, isolated preferences and a dummy audio device. See [build commands](BUILD.md#verify-the-result) for invocation. A successful run clears its temporary files. If the run fails, its first line gives the private diagnostics directory. It contains original data and must stay local.

- Start the editor from the game menu, check for a single child process and verify the game remains paused.
- Confirm the plain A-Train III title, the modern blank landscape and all six original editor examples.
- Paint water, verify the saved tile values, capture audio data and reopen the saved map in the editor and game.
- Confirm the Island brush converts water into land with the panel scaled to 140%.
- Switch graphics, change resolution and check independent settings. Select Japanese, Simplified Chinese, Dutch, Greek and Italian during startup in both applications and check the File menu text.
- Choose resolution and language through the in-window editor menu and exercise the classic zoom and speed buttons.
- Check actual window resizing during pause and when choosing a resolution from the native menu.
- Run `tests/native_menus.py` to verify native menus in all nine host languages, independently of the game language.
- Check that both HTML guides contain all nine languages (11 game chapters and six editor chapters per language). Open the Japanese and Greek game handbooks and Italian editor handbook in WebKit at 130%, 70% and 160%. The locally prepared German OCR reader also rendered at 150%, and its German, English and French searches and history navigation passed.

The original Universal 2 build also passed a local byte comparison of the four reconstructed forks, 22 relocated CODE files and six original example maps against the private development build. The blank seventh example was checked separately. Both SDL libraries loaded from the packaged Frameworks directory. The [screenshots](../screenshots) show the modern renderer, stock labels and launcher.

## Limits

These checks cover the specific Macintosh disk set in [media.json](media.json). Other releases and repacked disk images are outside the tested configuration. The build targets Big Sur and later, with testing on an Apple silicon Mac under macOS 27.3. The full integration suite was run on arm64. Focused runtime tests under Rosetta cover the Intel slice, including game/editor startup, automatic pause, resolution and language switching, and classic controls. The broader Intel automation at maximum map coverage ran too slowly to complete its menu clicks within the test deadline. Runtime verification on an actual macOS 11.0 installation and physical Intel hardware remains outstanding. The tests do not cover every map, timetable or language string. Signature verification is local and does not include Apple notarization.
