#!/usr/bin/env python3
"""Assemble an Emerald NX for Switch 2 release from this tree and the ROM.

    python switch_port/switch2/release_switch2.py --version 0.5.0-switch2 --rom baserom.gba

Like tools/build_release.py for the 3DS release, the release never contains
the game: no ROM, no data pack.  It is one ZIP that players unpack on their
computer:

    Emerald-NX-Switch2-v<version>/
        README.txt                   how to make the data and install
        switch/emerald-nx/           the SD-card folder, without emerald3ds.pak
            emerald-nx.nro           the game (one NRO, no loader)
            data/                    the engine's own small files
            README.txt, licences/
        data-builder/                makes emerald3ds.pak from the player's ROM
            make_switch_data.py      writes ../switch/emerald-nx/emerald3ds.pak
            emerald3ds_builder/      the Emerald 3DS builder (Python)
            payload/                 this build's recipe and voxel generators

Steps:

1. build the game (switch2/build_switch2.sh) unless --skip-build;
2. the original game's ELF (switch2/build_gba_elf.sh) unless it exists;
3. the recipe (tools/gen_recipe.py) from this build's staging and the ROM,
   and the voxel programs (tools/voxel_precompile.py), as for the 3DS;
4. the payload and the data builder;
5. proof: the data builder, run on the ROM as a player runs it, must write
   exactly the emerald3ds.pak the game was built with;
6. the ZIP, audited by tools/release_audit.py (with --rom: no run of the
   ROM's bytes in any file), and SHA256SUMS.txt.

Output: switch_port/release-switch2/.
"""
from __future__ import annotations

import argparse
import hashlib
import os
import shutil
import subprocess
import sys
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SWITCH2 = ROOT / "switch_port" / "switch2"
TREE = ROOT / "build" / "upstream-switch2"
PORT = TREE / "3ds_port"
DIST_APP = ROOT / "switch_port" / "dist-switch2" / "switch" / "emerald-nx"
GBA_ELF = ROOT / "build" / "gba-elf" / "pokeemerald" / "pokeemerald.elf"
OUT = ROOT / "switch_port" / "release-switch2"
DEVKITPRO = Path(os.environ.get("DEVKITPRO", "/opt/devkitpro"))
NM = DEVKITPRO / "devkitA64" / "bin" / "aarch64-none-elf-nm"

sys.path.insert(0, str(ROOT / "tools"))
import build_release  # noqa: E402  (GENERATORS, VOXELGEN_FILES, local_closure)

# Licences of what is linked into emerald-nx.nro on Switch 2, beside the
# port's own (LICENSE-PORT.md, NOTICE.md).
SWITCH2_LICENCES = {
    "libounce-ISC.txt": DEVKITPRO / "libounce/licenses/libounce-ISC.txt",
    "libnx-ISC.txt": DEVKITPRO / "libounce/licenses/libnx-ISC.txt",
    "mimalloc-MIT.txt": DEVKITPRO / "libounce/licenses/mimalloc-MIT.txt",
    "ouncevk-README.md": DEVKITPRO / "portlibs/switch2/share/licenses/ouncevk/README.md",
    "ouncevk-mesa-license.rst": DEVKITPRO / "portlibs/switch2/share/licenses/ouncevk/mesa-license.rst",
    "ouncevk-zlib-license.txt": DEVKITPRO / "portlibs/switch2/share/licenses/ouncevk/zlib-license.txt",
}


def run(cmd, cwd=None, env=None) -> None:
    print("+", " ".join(str(c) for c in cmd), flush=True)
    subprocess.run([str(c) for c in cmd], cwd=cwd, env=env, check=True)


def sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            digest.update(chunk)
    return digest.hexdigest()


def compare_packs(built: Path, rebuilt: Path) -> None:
    """The builder's pack must hold every entry of the build's pack, byte for
    byte (same ABI, same ROM), plus only the follower files it fetches (the
    source build does not fetch them; the 3DS builder adds them the same way)."""
    sys.path.insert(0, str(ROOT / "builder"))
    from emerald3ds_builder import followers
    from emerald3ds_builder.pak import PakReader, path_id

    def payload(reader, entry) -> bytes:
        reader._file.seek(entry.offset)
        return reader._file.read(entry.stored_size)

    with PakReader(built) as a, PakReader(rebuilt) as b:
        if (a.abi, a.rom_sha1) != (b.abi, b.rom_sha1):
            raise SystemExit("release_switch2: the packs differ in ABI or ROM")
        for pid, entry in a.entries.items():
            other = b.entries.get(pid)
            if other is None or (entry.type, entry.raw_size, entry.crc32) != \
                    (other.type, other.raw_size, other.crc32) or payload(a, entry) != payload(b, other):
                raise SystemExit("release_switch2: the builder's pack differs at entry %016x" % pid)
        follower_ids = {path_id(p) for p in followers.pack_paths()}
        extra = set(b.entries) - set(a.entries)
        if not extra <= follower_ids:
            raise SystemExit("release_switch2: the builder's pack has %d entries that are neither "
                             "the build's nor followers" % len(extra - follower_ids))
    print("release_switch2: the data builder rebuilds all %d entries of the game's pack byte for "
          "byte, plus %d follower files" % (len(a.entries), len(extra)))


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--version", required=True, help="e.g. 0.5.0-switch2")
    ap.add_argument("--rom", type=Path, required=True, help="the supported ROM (upstream.lock [rom])")
    ap.add_argument("--skip-build", action="store_true", help="use the existing dist-switch2 build")
    args = ap.parse_args()
    rom = args.rom.resolve()
    tag = "v" + args.version
    python = sys.executable
    env = dict(os.environ, CTR_LLVM_BIN=str(ROOT / "switch_port" / "tools" / "elfbin"))

    if not args.skip_build:
        run(["bash", SWITCH2 / "build_switch2.sh"], cwd=ROOT, env=dict(env, PYTHON=python))
    if not GBA_ELF.exists():
        run(["bash", SWITCH2 / "build_gba_elf.sh"], cwd=ROOT)

    if OUT.exists():
        shutil.rmtree(OUT)
    work = OUT / "work"
    work.mkdir(parents=True)
    recipe = work / "emerald3ds.recipe"

    # 3. Recipe and voxel programs, as tools/build_release.py makes them.
    run([python, ROOT / "tools/gen_recipe.py", "--romfs", PORT / "romfs", "--rom", rom,
         "--out", recipe, "--release", tag, "--elf", PORT / "emerald3ds.elf",
         "--gba-elf", GBA_ELF, "--image-elf", PORT / "build/gamedata_image.elf",
         "--image-map", PORT / "build/emerald3ds-image.map", "--nm", NM, "--decomp", TREE,
         "--report", work / "recipe-literal-report.txt"], cwd=ROOT, env=env)
    run([python, ROOT / "tools/voxel_precompile.py", "--recipe", recipe, "--rom", rom,
         "--port", PORT, "--report", work / "precompile.json"], cwd=ROOT, env=env)

    # 4. Release tree: the SD-card folder (no pack) and the data builder.
    name = "Emerald-NX-Switch2-%s" % tag
    rel = OUT / name
    app = rel / "switch" / "emerald-nx"
    shutil.copytree(DIST_APP, app, ignore=shutil.ignore_patterns("emerald3ds.pak"))
    for dst, src in SWITCH2_LICENCES.items():
        shutil.copy2(src, app / "licences" / dst)
    builder = rel / "data-builder"
    payload = builder / "payload"
    payload.mkdir(parents=True)
    shutil.copy2(recipe, payload / "emerald3ds.recipe")
    scripts, _external = build_release.local_closure(PORT / "scripts", build_release.GENERATORS)
    (payload / "voxelgen" / "scripts").mkdir(parents=True)
    for script in scripts:
        shutil.copy2(PORT / "scripts" / script, payload / "voxelgen" / "scripts" / script)
    for relpath in build_release.VOXELGEN_FILES:
        dst = payload / "voxelgen" / relpath
        dst.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(PORT / relpath, dst)
    shutil.copytree(ROOT / "builder" / "emerald3ds_builder", builder / "emerald3ds_builder",
                    ignore=shutil.ignore_patterns("__pycache__", "*.pyc"))
    shutil.copy2(SWITCH2 / "make_switch_data.py", builder / "make_switch_data.py")
    shutil.copy2(SWITCH2 / "RELEASE_README.txt", rel / "README.txt")

    # 5. Proof: the player's path rebuilds the very pack the game was built with.
    check = work / "check"
    run([python, builder / "make_switch_data.py", "--rom", rom, "--output", check], cwd=work)
    built = PORT / "build" / "emerald3ds.pak"
    compare_packs(built, check / "emerald3ds.pak")
    for cache in builder.rglob("__pycache__"):
        shutil.rmtree(cache)

    # 6. ZIP, audit, checksums.
    archive = OUT / (name + ".zip")
    with zipfile.ZipFile(archive, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as z:
        for path in sorted(rel.rglob("*")):
            if path.is_file():
                z.write(path, path.relative_to(OUT))
    run([python, ROOT / "tools/release_audit.py", "--zip", archive, "--strict", "--rom", rom,
         "--allow", SWITCH2 / "release_audit.allow"], cwd=ROOT)
    nro = OUT / "emerald-nx.nro"
    shutil.copy2(app / "emerald-nx.nro", nro)
    sums = OUT / "SHA256SUMS.txt"
    sums.write_text("".join("%s  %s\n" % (sha256(p), p.name) for p in (archive, nro)))
    shutil.rmtree(work)
    print("\nRelease %s:" % tag)
    for p in (archive, nro, sums):
        print("  %s (%d bytes)" % (p, p.stat().st_size))
    return 0


if __name__ == "__main__":
    sys.exit(main())
