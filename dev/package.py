#!/usr/bin/env python3
"""Package only allowlisted modern assets, runtime libraries and native binaries."""
import argparse, hashlib, json, plistlib, shutil, struct, subprocess, zipfile
from pathlib import Path

DEV = Path(__file__).resolve().parent
VERSION = "1.0.2"
APP = "A-Train III"
RELEASE = f"A-Train-III-macOS-universal-{VERSION}.zip"
ART = json.loads((DEV / "assets.json").read_text())
HELP_FILES = (
    "index.html", "construction-set.html", "guide-data.js", "guide-reader.js",
    "day.jpg", "ride-along.jpg", "satellite.jpg", "freight.jpg", "stocks.jpg",
    "night.jpg", "property.jpg", "construction-set.jpg", "launcher.jpg",
)


def run(*args):
    subprocess.run(args, check=True)


def verify_binary(path):
    archs = subprocess.check_output(["lipo", "-archs", path], text=True).split()
    if set(archs) != {"arm64", "x86_64"}:
        raise ValueError(f"{path} must contain arm64 and x86_64")
    for arch in archs:
        build = subprocess.check_output(["vtool", "-arch", arch, "-show-build", path], text=True)
        if not any(line.strip() == "minos 11.0" for line in build.splitlines()):
            raise ValueError(f"{path} ({arch}) must target macOS 11.0")


def assets(source, dest):
    archive = zipfile.ZipFile(source) if source.is_file() else None
    try:
        for name, digest in ART.items():
            if name.startswith("/") or ".." in Path(name).parts:
                raise ValueError(name)
            data = (archive.read(f"{APP}.app/Contents/Resources/{name}") if archive
                    else (source / name).read_bytes())
            if hashlib.sha256(data).hexdigest() != digest:
                raise ValueError("Unexpected asset: " + name)
            if name.endswith("/Pictures.bin"):
                count = struct.unpack_from("<I", data, 4)[0]
                ids = {struct.unpack_from("<I", data, 8+i*16)[0] for i in range(count)}
                if ids & {256,257}:
                    raise ValueError("Remove the two publisher logo layers")
            (dest / name).parent.mkdir(parents=True, exist_ok=True)
            (dest / name).write_bytes(data)
    finally:
        if archive:
            archive.close()


def package():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("build", type=Path, help="Private output directory from build.py")
    parser.add_argument("--assets", type=Path, default=DEV.parent / "release" / RELEASE)
    parser.add_argument("--sdl2", type=Path, required=True, help="SDL2-compat prefix")
    parser.add_argument("--sdl3", type=Path, required=True, help="SDL3 prefix")
    args = parser.parse_args()
    base = args.build.resolve()
    if base.is_relative_to(DEV.parent):
        parser.error("Build outside the source checkout")
    app = base / "dist" / (APP + ".app")
    if app.exists():
        parser.error("The output bundle already exists. Move it away before rebuilding.")
    for binary in (base/"build/atrain", base/"build/editor",
                   args.sdl2/"lib/libSDL2-2.0.0.dylib", args.sdl3/"lib/libSDL3.0.dylib"):
        verify_binary(binary)
    root = app / "Contents"
    mac, frameworks, res = (root / n for n in ("MacOS", "Frameworks", "Resources"))
    for d in [mac, frameworks, res]:
        d.mkdir(parents=True, exist_ok=False)
    assets(args.assets, res)
    shutil.copyfile(DEV/"LICENSE-macrecomp", res/"Licenses/macrecomp.txt")
    shutil.copyfile(DEV/"Credits.txt", res/"Licenses/Credits.txt")
    help_dir = res / "work/manual/help"
    help_dir.mkdir(parents=True)
    for name in HELP_FILES:
        shutil.copyfile(DEV / "help" / name, help_dir / name)
    info = dict(CFBundleName=APP, CFBundleDisplayName=APP, CFBundleExecutable=APP,
                CFBundleIdentifier="de.slsoft.macrecomp.atrain3", CFBundlePackageType="APPL",
                CFBundleShortVersionString=VERSION, CFBundleVersion="4", CFBundleIconFile="A-Train.icns",
                CFBundleDevelopmentRegion="en",
                CFBundleLocalizations=["en","de","fr","es","ja","zh-Hans","nl","el","it"],
                NSHighResolutionCapable=True, LSMinimumSystemVersion="11.0",
                LSArchitecturePriority=["arm64", "x86_64"])
    (root/"Info.plist").write_bytes(plistlib.dumps(info))
    sdl2 = "libSDL2-2.0.0.dylib"
    for src, name in [(args.sdl2/"lib"/sdl2, sdl2), (args.sdl3/"lib/libSDL3.0.dylib","libSDL3.dylib")]:
        dst = frameworks / name
        shutil.copyfile(src, dst)
        dst.chmod(0o755)
        run("install_name_tool", "-id", "@loader_path/"+name, dst)
        run("codesign", "--force", "--sign", "-", dst)
    for name, exe in [("editor","A-Train Construction Set"), ("atrain", APP)]:
        dst = mac / exe
        shutil.copyfile(base/"build"/name, dst)
        dst.chmod(0o755)
        run("strip", "-x", dst)
        run("install_name_tool", "-change", "@rpath/"+sdl2, "@executable_path/../Frameworks/"+sdl2, dst)
        if name == "editor":
            run("codesign","--force","--sign","-",dst)
    run("codesign","--force","--sign","-",app)
    run("codesign","--verify","--deep","--strict",app)
    out = base / RELEASE
    with zipfile.ZipFile(out,"w",compression=zipfile.ZIP_DEFLATED,compresslevel=7) as z:
        for path in sorted(app.rglob("*")):
            if path.is_file():
                z.write(path, path.relative_to(app.parent))
    if out.stat().st_size >= 100*1024**2:
        raise ValueError("Archive exceeds 100 MiB")
    print(out, out.stat().st_size, hashlib.sha256(out.read_bytes()).hexdigest())


if __name__ == "__main__":
    package()
