#!/usr/bin/env python3
"""Build a native game and editor from verified local media, outside the checkout."""
import argparse, hashlib, json, os, shutil, subprocess, sys, tempfile, zipfile
from pathlib import Path
import macresources, machfs

DEV = Path(__file__).resolve().parent
MEDIA = json.loads((DEV / "media.json").read_text())
WRK = Path("work")


def run(*args, **kw):
    subprocess.run(args, check=True, **kw)


def python(script, *args):
    run(sys.executable, "-B", WRK / script, *args)


def save(path, data):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(data)


def media(source):
    if source.is_dir():
        disks = {name: (source / name).read_bytes() for name in MEDIA}
    else:
        with zipfile.ZipFile(source) as z:
            names = z.namelist()
            if any(names.count(n) != 1 for n in MEDIA):
                raise ValueError("The ZIP must contain each of the three disk images exactly once")
            disks = {n: z.read(n) for n in MEDIA if z.getinfo(n).file_size == 819200}
    lines = ["// Offsets for this exact three-disk set. No source bytes.",
             "static const struct { const char *name, *sha; } disks[] = {"]
    volumes = {}
    for name, digest in MEDIA.items():
        data = disks.get(name, b"")
        if hashlib.sha256(data).hexdigest() != digest:
            raise ValueError(f"Wrong disk: {name}")
        v = machfs.Volume()
        v.read(data)
        volumes[name] = v
        save(WRK / "a-train-and-cs/input" / name, data)
        lines.append('    {"%s","%s"},' % (name, digest))
    lines += ["};", "typedef struct { unsigned off,len; } Extent;",
              "static const struct { int disk; Extent span; const char *file; } forks[] = {"]
    forks = []
    for i, (disk, name, path) in enumerate([
        ("BW.dsk", "A-Train", "atrain-original/forks/0.rsrc"),
        ("BW.dsk", "ATrainB&W.res", "atrain-original/forks/1.rsrc"),
        ("Color.dsk", "ATrainColor.res", "atrain-color/forks/0.rsrc"),
        ("ConstructionSet.dsk", "AT Construction Set", "atcs/ATCS.rsrc")
    ]):
        fork = bytes(volumes[disk][name].rsrc)
        offset = disks[disk].index(fork)
        save(WRK / path, fork)
        lines.append('    {%d,{%d,%d},"work/%s"},' % (list(MEDIA).index(disk), offset, len(fork), path))
        forks.append(fork)
    lines += ["};", "static const Extent segmentsOnDisk[2][11] = {"]
    for i in [0, 3]:
        raw = forks[i]
        res = {(r.type, r.id): bytes(r.data) for r in macresources.parse_file(raw)}
        lines.append("    {")
        for idx in range(11):
            data = res[b"CODE", idx]
            lines.append("        {%d,%d}," % (raw.index(data), len(data)))
            if i == 0:
                save(WRK / "atrain-original/code" / f"CODE_{idx}.bin", data)
        lines.append("    },")
        if i == 0:
            save(WRK / "atrain-original/rsrc/LDEF_200.bin", res[b"LDEF", 200])
    lines += ["};", "static const Extent templates[6][11] = {"]
    for idx in range(1, 7):
        row = []
        for tag in "MP MT AB AC AR CK PT ST TR SA FC".split():
            data = res[(tag+"mc").encode(), idx]
            row.append("{%d,%d}" % (raw.index(data), len(data)))
        lines.append("    {" + ",".join(row) + "},")
    (WRK / "MediaIndex.h").write_text("\n".join(lines + ["};", ""]))


def lift():
    base = WRK / "atrain-relocated"
    python("prepare_mpw.py", WRK / "atrain-original/code", base)
    jt = base / "jumptable.json"
    gen = WRK / "atrain-generated"
    gen.mkdir()
    manifest = json.loads(jt.read_text())
    seg = {int(i): s for i, s in manifest["segments"].items()}
    lines = ["#define IMAGE_A5 0x100000u", f"#define IMAGE_JT_OFFSET {manifest['jt_offset']}"]
    lines += [f"void register_seg_{i}(uint32_t base);" for i in sorted(seg)]
    lines.append("static const struct { unsigned id; uint32_t base,size; void (*register_fns)(uint32_t); } segments[] = {")
    for i, s in sorted(seg.items()):
        lines.append("  {%d, 0x%xu, %d, register_seg_%d}," % (i,s["base"],s["size"],i))
    lines.extend(["};","static const struct { uint32_t offset,target; } jump_entries[] = {"])
    for e in manifest["entries"]:
        lines.append("  {0x%xu, 0x%xu}," % (e["a5_offset"],seg[e["segment"]]["base"]+e["offset"]))
    (WRK / "atrain-diagnostic/image_layout.h").write_text("\n".join(lines+["};",""]))
    entries = {1: "0x2ff08 0x4fc0 0x1404 0x5228 0x533a 0x2d06e 0x2d10e 0x2d238 0x2d530 0x3098",
               6: "--ranges 0:0x4c 0x5a:0xa2 0xb6:0x100 0x10a:0x154 0x166:0x19a",
               10: "0x1c0 0x178"}
    for i in sorted(seg):
        python("lift_mpw.py", jt, str(i), gen, *entries.get(i, "").split())
    python("lift_list_definition.py")
    python("prepare_atcs.py")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("media", type=Path, help="Local a-train.zip or extracted directory")
    parser.add_argument("--out", type=Path, help="New directory outside the repository")
    parser.add_argument("--sdl2", type=Path, required=True, help="SDL2-compat installation prefix")
    args = parser.parse_args()
    source, sdl = args.media.resolve(), args.sdl2.resolve()
    out = args.out.resolve() if args.out else Path(tempfile.mkdtemp(prefix="atrain-"))
    if out.is_relative_to(DEV.parent) or (out.exists() and any(out.iterdir())):
        parser.error("Choose an empty private output directory outside this repository")
    out.mkdir(exist_ok=True, parents=True, mode=0o700)
    print("Private build:", out, flush=True)
    os.chdir(out)
    shutil.copytree(DEV / "src", WRK)
    media(source)
    lift()
    configure = ["cmake", "-S", "work/atrain-diagnostic", "-B", "build",
                 "-DCMAKE_BUILD_TYPE=Debug", "-DCMAKE_C_FLAGS_DEBUG=-O0 -g0",
                 "-DCMAKE_CXX_FLAGS_DEBUG=-O0 -g0","-DCMAKE_OBJC_FLAGS_DEBUG=-O1 -g0",
                 "-DCMAKE_OSX_ARCHITECTURES=arm64;x86_64", "-DCMAKE_OSX_DEPLOYMENT_TARGET=11.0",
                 "-DSDL2_DIR="+str(sdl/"lib/cmake/SDL2")]
    run(*configure)
    run("cmake", "--build", "build", "--target", "prepare_driver", "-j", "6")
    # Let the translated loader unpack its own sound module. Only the
    # fingerprint-checked allocation is accepted by the build-only helper.
    env = {k:v for k,v in os.environ.items() if not k.startswith("MR")}
    env.update(MTL_HUD_ENABLED="1", SDL_AUDIODRIVER="dummy", SDL_RENDER_DRIVER="metal",
               MR_TEST_HIDDEN_WINDOW="1", MR_TEST_QUIT_AFTER="8", MR_PREFS_PATH="",
               SDL_VIDEO_MAC_ACTIVATE_WHEN_SHOWN="0", MR_MODERN_HOUSES="0")
    run("build/prepare_driver", "--window", env=env, timeout=30)
    python("lift_loaded_module.py", WRK/"atrain-diagnostic/module_capture.bin", "0x251e",
           WRK/"atrain-generated/code_audio_driver.c")
    run(*configure)
    run("cmake", "--build", "build", "--target", "atrain", "editor", "-j", "6")


if __name__ == "__main__":
    main()
