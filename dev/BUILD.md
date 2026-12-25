# Building A-Train III for macOS

Run the following commands from the repository root on a Mac with a compatible Apple toolchain. The packaged wrapper is ready to use without a developer toolchain.

## Prerequisites

- An active graphical login, Xcode or its command line tools capable of compiling for both arm64 and x86_64 with a macOS 11.0 deployment target, CMake and Python 3.11. The helper uses a hidden Metal window during the build.
- The [supported Macintosh archive](../README.md#where-to-find-the-macintosh-edition) or a directory containing its three unmodified disk images.
- Universal 2 installations of **SDL2-compat 2.32.74** and **SDL 3.4.20**, both compiled with a macOS 11.0 deployment target. Use shared libraries. The build looks for `lib/cmake/SDL2` and `lib/libSDL2-2.0.0.dylib` in the SDL2-compat prefix and `lib/libSDL3.0.dylib` in the SDL3 prefix.
- The [wrapper release](https://github.com/ProfDrLuigi/MacRecomp_A-Train_III/releases/tag/v1.0.7) for the launcher icon, banner and SDL notices, plus [work.zip](../work.zip) for the modern assets. The asset manifest pins each project asset by SHA-256.

## Prepare a private build directory

Set the paths for your own machine. The output must be outside the checkout. Use a new directory for each build.

```sh
export MTL_HUD_ENABLED=1
MEDIA="$HOME/Downloads/a-train.zip"
SDL2="$HOME/Developer/sdl2-compat"
SDL3="$HOME/Developer/SDL3"
WORK="$(mktemp -d "$HOME/atrain-build.XXXXXXXX")"
OUT="$WORK/native"
python3.11 -m venv "$WORK/venv"
PY="$WORK/venv/bin/python"
"$PY" -m pip install -r dev/requirements.txt
```

If you build SDL2-compat from source, configure both SDL libraries with `-DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"` and `-DCMAKE_OSX_DEPLOYMENT_TARGET=11.0`. Use `-DSDL2COMPAT_TESTS=OFF` for SDL2-compat and a CMake prefix that includes the Universal SDL3 installation. The build helper needs to load SDL3 at runtime. If you have only a private SDL3 prefix, put a link to its dylib next to your **private build** of SDL2-compat before running the build.

```sh
ln -s "$SDL3/lib/libSDL3.0.dylib" "$SDL2/lib/libSDL3.dylib"
```

Skip this step if the library is already discoverable. The final package places the two libraries together in `Contents/Frameworks`.

## Translate and package

```sh
"$PY" -B dev/build.py "$MEDIA" --out "$OUT" --sdl2 "$SDL2"
"$PY" -B dev/package.py "$OUT" --sdl2 "$SDL2" --sdl3 "$SDL3"
```

The first command validates the media, generates sources, runs the private sound helper and compiles both architecture slices of the game and editor. The helper is excluded from the final package. The second command validates `work.zip` and embeds its URL, SHA-256, byte count and file list in the signed `Work.plist`. By default, the packager downloads the wrapper from GitHub Releases and verifies the icon, banner and SDL notices against the asset manifest. For an offline build, pass `--assets` with a compatible ZIP or `Contents/Resources` directory. To regenerate the external pack from an older app containing the original project assets, run `python3.11 -B dev/work_pack.py "/path/to/A-Train III.app/Contents/Resources"`. The packer applies the [asset allowlist](assets.json) and uses the guides under `dev/help/`.

Outputs are `$OUT/dist/A-Train III.app` and `$OUT/A-Train-III-macOS-universal-1.0.7.zip`. Packaging uses an ad hoc signature and checks it with `codesign`. The output is unnotarized. ZIP timestamps and local signing may change the archive hash between builds.

## Verify the result

Use the original ZIP as the second argument to the tests. They use isolated data directories and exercise the real executables.

```sh
"$PY" -B dev/tests/release.py "$OUT/A-Train-III-macOS-universal-1.0.7.zip" "$MEDIA"
"$PY" -B dev/tests/integration.py "$OUT/dist/A-Train III.app" "$MEDIA"
```

Pass `--arch arm64` or `--arch x86_64` to force a particular slice when running either test. On Apple silicon the Intel test requires Rosetta. Use `--arch x86_64 --smoke` for the focused runtime verification of game and editor startup, automatic pause, resolution, language and classic controls. See [validation notes](VALIDATION.md) for the coverage and limitations. Publish the tested wrapper ZIP and its checksum as GitHub release assets. Never add the source ZIP, the private build tree, the application support directory or test data to Git.
