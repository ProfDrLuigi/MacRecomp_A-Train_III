#!/usr/bin/env python3
"""Check an extracted release and its offline import. Requires a local Macintosh ZIP."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import plistlib
import subprocess
import tempfile
import zipfile
import sys

DEV = Path(__file__).resolve().parents[1]
MEDIA = json.loads((DEV / "media.json").read_text())
sys.path.insert(0, str(DEV))
from work_pack import ASSETS, manifest, WORK
PACK = DEV.parent / "work.zip"
BUNDLED = {name: h for name, h in ASSETS.items() if not name.startswith("work/")}
BINARIES = {
    "MacOS/A-Train III", "MacOS/A-Train Construction Set",
    "Frameworks/libSDL2-2.0.0.dylib", "Frameworks/libSDL3.dylib",
}
DOCS = {
    "Licenses/macrecomp.txt": "LICENSE-macrecomp",
    "Licenses/Credits.txt": "Credits.txt",
}
def sha(data):
    return hashlib.sha256(data).hexdigest()


def unpack(release, tmp):
    files = BINARIES | {"Info.plist", "_CodeSignature/CodeResources"}
    files.update("Resources/" + name for name in [*BUNDLED, *DOCS, "Work.plist"])
    with zipfile.ZipFile(release) as z:
        assert sorted(z.namelist()) == sorted("A-Train III.app/Contents/" + n for n in files)
        assert z.testzip() is None
    subprocess.run(["ditto", "-x", "-k", release, tmp], check=True)
    app = tmp / "A-Train III.app"
    root = app / "Contents"
    subprocess.run(["codesign", "--verify", "--deep", "--strict", app], check=True)
    info = plistlib.loads((root / "Info.plist").read_bytes())
    assert info["CFBundleShortVersionString"] == "1.0.8"
    assert info["CFBundleVersion"] == "10"
    assert info["CFBundleLocalizations"] == ["en","de","fr","es","ja","zh-Hans","nl","el","it"]
    assert info["LSMinimumSystemVersion"] == "11.0"
    assert info["LSArchitecturePriority"] == ["arm64", "x86_64"]
    for name in BINARIES:
        f = root / name
        archs = subprocess.check_output(["lipo", "-archs", f], text=True).split()
        assert set(archs) == {"arm64", "x86_64"}, (name, archs)
        for arch in archs:
            build = subprocess.check_output(["vtool", "-arch", arch, "-show-build", f], text=True)
            assert any(line.strip() == "minos 11.0" for line in build.splitlines()), (name, arch, build)
            libs = subprocess.check_output(["otool", "-arch", arch, "-L", f], text=True)
            for link in libs.splitlines()[1:]:
                assert link.strip().startswith(("/System/", "/usr/lib/", "@executable_path/", "@loader_path/")), link
    signed = plistlib.loads((root / "Resources" / "Work.plist").read_bytes())
    assert signed == manifest(PACK)
    assert not (root / "Resources" / "work").exists()
    for name, digest in BUNDLED.items():
        assert sha((root / "Resources" / name).read_bytes()) == digest, name
    for name, original in DOCS.items():
        assert (root / "Resources" / name).read_bytes() == (DEV / original).read_bytes()
    print(f"Signature, Universal 2, macOS 11.0, bundled dependencies and {len(files)} allowed files OK")
    return root


def verify_import(root, media, tmp, arch=None):
    game, editor = root / "MacOS/A-Train III", root / "MacOS/A-Train Construction Set"
    cache = tmp / "Local data"
    folder = tmp / "Macintosh disks"
    folder.mkdir()
    with zipfile.ZipFile(media) as z:
        images = {name: z.read(name) for name in MEDIA}
        original = {sha(z.read(i)) for i in z.infolist() if i.file_size}
        manuals = {
            name: z.read("docs/" + name)
            for name in ("AT_Manual.pdf", "CS_Manual.pdf", "AT_Addendum.pdf", "CS_Addendum.pdf")
            if "docs/" + name in z.namelist()
        }
    for name, data in images.items():
        assert sha(data) == MEDIA[name], name
    env = {k: v for k, v in os.environ.items() if not k.startswith(("ATRAIN_", "MR"))}
    env.update(ATRAIN_DATA_ROOT=str(cache), MTL_HUD_ENABLED="1", MR_TEST_HIDDEN_WINDOW="1",
               MR_TEST_QUIT_AFTER="1", SDL_AUDIODRIVER="dummy", MR_PREFS_PATH=str(tmp / "prefs"),
               MR_DISPLAY_PREFS_PATH=str(tmp / "display.plist"))

    prefix = ["/usr/bin/arch", "-" + arch] if arch else []

    def run(binary, *args, error=None):
        proc = subprocess.run([*prefix, binary, *args], env=env, cwd=tmp, capture_output=True,
                              timeout=15, text=True, errors="replace")
        assert proc.returncode == (2 if error else 0), (args, proc.stderr[-500:])
        if error:
            assert error in proc.stderr and "Native renderer" not in proc.stderr
        return proc.stdout

    def blocked(name):
        for exe in game, editor:
            for cmd in "--check", "--play":
                run(exe, cmd, error=name)

    assert not cache.exists()
    wrong = tmp / "wrong-work.zip"
    wrong.write_bytes(b"not the project archive")
    run(game, "--install-work", wrong, error="work.zip")
    assert not cache.exists()
    run(game, "--install-work", PACK)
    assert not (cache / "Disks").exists()
    assert not (cache / "GameData").exists()
    assert not list(cache.glob(".work-*"))
    with zipfile.ZipFile(PACK) as pack:
        for name in WORK:
            assert (cache / name).read_bytes() == pack.read(name)
            assert sha(pack.read(name)) not in original
    blocked("BW.dsk")
    (folder / "Color.dsk").write_bytes(images["Color.dsk"])
    run(game, "--import", folder / "Color.dsk", error="BW.dsk")
    for name, data in images.items():
        (folder / name).write_bytes(data)
    for name, data in images.items():
        disk = folder / name
        disk.unlink()
        run(game, "--import", folder, error=name)
        disk.write_bytes(bytes([data[0] ^ 1]) + data[1:])
        run(game, "--import", folder, error=name)
        disk.write_bytes(data)
    bad = tmp / "wrong.zip"
    bad.write_bytes(b"invalid archive")
    run(game, "--import", bad, error="BW.dsk")
    assert not (cache / "Disks").exists()
    print("Missing, single, modified and invalid inputs refused before launch OK")

    run(game, "--import", media)
    run(editor, "--check")
    run(game, "--install-work", wrong, error="work.zip")
    run(game, "--check")
    assert all((cache / "Manuals" / name).read_bytes() == data for name, data in manuals.items())
    print(f"{len(manuals)} optional original manuals imported into local data")
    report = run(game, "--verify-color")
    assert "146 pictures" in report, report
    print(report.strip())
    disks = cache / "Disks"
    assert sorted(p.name for p in disks.iterdir()) == sorted(MEDIA)
    generated = [p for p in (cache / "GameData").rglob("*") if p.is_file()]
    assert len(generated) == 33
    assert sum(p.suffix == ".rsrc" for p in generated) == 4
    assert sum(p.name.startswith("CODE_") for p in generated) == 22
    assert sum(p.suffix == ".atrain" for p in generated) == 7
    # Compare complete files and also check for embedded copies in native code.
    reference = {p: p.read_bytes() for p in generated}
    original.update(sha(data) for data in reference.values())
    for path in root.rglob("*"):
        if path.is_file():
            assert sha(path.read_bytes()) not in original, path
    for binary in game, editor:
        native = binary.read_bytes()
        for data in [*images.values(), *reference.values()]:
            if len(data) >= 64:
                assert data not in native, binary
    print("No matching original files or complete large resource payloads in the executables")

    for name, data in images.items():
        disk = disks / name
        assert disk.read_bytes() == data
        disk.unlink()
        blocked(name)
        disk.write_bytes(data[:-1] + bytes([data[-1] ^ 1]))
        blocked(name)
        run(game, "--import", folder / "Color.dsk")
    run(game, "--import", folder)
    (folder / "ConstructionSet.dsk").write_bytes(images["BW.dsk"])
    run(game, "--import", folder, error="ConstructionSet.dsk")
    run(editor, "--check")
    missing = cache / "work/fonts/NotoSans-Regular.ttf"
    missing.unlink()
    run(game, "--install-work", PACK)
    assert sha(missing.read_bytes()) == ASSETS["work/fonts/NotoSans-Regular.ttf"]
    assert sorted(p.name for p in disks.iterdir()) == sorted(MEDIA)
    for path in generated:
        path.write_bytes(b"corrupted")
    run(game, "--check")
    assert all(p.read_bytes() == data for p, data in reference.items())
    assert all((cache / "Manuals" / name).read_bytes() == data for name, data in manuals.items())
    print("Three-disk folder, both launch gates, failed reimport and cache reconstruction OK")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("release", type=Path)
    parser.add_argument("media", type=Path)
    parser.add_argument("--arch", choices=("arm64", "x86_64"), help="Force the architecture used for runtime checks")
    args = parser.parse_args()
    if not __debug__:
        parser.error("Run tests with Python assertions enabled")
    with tempfile.TemporaryDirectory(prefix="atrain-release-") as work:
        tmp = Path(work)
        verify_import(unpack(args.release.resolve(), tmp), args.media.resolve(), tmp, args.arch)


if __name__ == "__main__":
    main()
