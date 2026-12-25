from pathlib import Path
import hashlib, json, struct, tempfile, zipfile

DEV = Path(__file__).resolve().parent
ASSETS = json.loads((DEV / "assets.json").read_text())
HELP_DIR = "work/manual/help/"
HELP = tuple(HELP_DIR + name for name in (
    "index.html", "construction-set.html", "guide-data.js", "guide-reader.js",
    "day.jpg", "ride-along.jpg", "satellite.jpg", "freight.jpg", "stocks.jpg",
    "night.jpg", "property.jpg", "construction-set.jpg", "launcher.jpg",
))
WORK = sorted([name for name in ASSETS if name.startswith("work/")] + list(HELP))
URL = "https://raw.githubusercontent.com/ProfDrLuigi/MacRecomp_A-Train_III/main/work.zip"


def check(name, data):
    if name in HELP:
        if data != (DEV / "help" / name.removeprefix(HELP_DIR)).read_bytes():
            raise ValueError("Unexpected help file: " + name)
    elif hashlib.sha256(data).hexdigest() != ASSETS[name]:
        raise ValueError("Unexpected asset: " + name)
    if name == "work/bilder/Pictures.bin":
        count = struct.unpack_from("<I", data, 4)[0]
        ids = {struct.unpack_from("<I", data, 8+i*16)[0] for i in range(count)}
        if ids & {256, 257}:
            raise ValueError("Remove the two publisher logo layers")


def make_work(source, target):
    """Build the public pack using only the verified project assets and guides."""
    with tempfile.TemporaryDirectory(dir=target.parent) as temp:
        archive = Path(temp) / "work.zip"
        with zipfile.ZipFile(archive, "w", compression=zipfile.ZIP_DEFLATED, compresslevel=7) as z:
            for name in WORK:
                data = ((DEV / "help" / name.removeprefix(HELP_DIR)).read_bytes()
                        if name in HELP else (source / name).read_bytes())
                check(name, data)
                z.writestr(zipfile.ZipInfo(name, (1980, 1, 1, 0, 0, 0)), data,
                           compress_type=zipfile.ZIP_DEFLATED, compresslevel=7)
        manifest(archive)
        archive.replace(target)


def manifest(archive):
    size = archive.stat().st_size
    if size >= 100 * 1024**2:
        raise ValueError("The GitHub file limit is 100 MiB")
    files = {}
    with zipfile.ZipFile(archive) as z:
        if sorted(z.namelist()) != WORK:
            raise ValueError("Unexpected member list in work.zip")
        for name in WORK:
            data = z.read(name)
            check(name, data)
            files[name.removeprefix("work/")] = len(data)
    with archive.open("rb") as stream:
        sha = hashlib.file_digest(stream, "sha256").hexdigest()
    return dict(url=URL, sha256=sha, size=size, files=files)


if __name__ == "__main__":
    import argparse
    parser = argparse.ArgumentParser(description="Create work.zip from an existing wrapper's Contents/Resources")
    parser.add_argument("resources", type=Path)
    args = parser.parse_args()
    target = DEV.parent / "work.zip"
    make_work(args.resources, target)
    print(target, target.stat().st_size, manifest(target)["sha256"])
