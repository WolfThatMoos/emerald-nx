#!/usr/bin/env bash
# Build the Emerald NX Switch 2 (kaiHEN) SD-card tree: one NRO, no loader.
#
# Requirements:
#   - devkitPro at /opt/devkitpro with devkitA64, devkitARM, switch-tools and
#     ounce-devkit (libounce, OunceVK, libkaihen)
#   - Python 3.13 with Pillow (PYTHON=...)
#   - GNU make 4, a host C compiler, libpng and pkg-config
#
# It uses its own bootstrapped tree, build/upstream-switch2, so its AArch64
# objects never mix with a Switch 1 or 3DS build in build/upstream.
#
# Output:
#   switch_port/dist-switch2/switch/emerald-nx/{emerald-nx.nro,emerald3ds.pak,data/}
#   switch_port/dist-switch2/emerald-nx-switch2.zip
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
TREE_ROOT="${TREE_ROOT:-$ROOT/build/upstream-switch2}"
TREE="$TREE_ROOT/3ds_port"
JOBS="${JOBS:-4}"
DATA_BACKEND="${DATA_BACKEND:-3}"
PYTHON="${PYTHON:-python3}"
export DEVKITPRO="${DEVKITPRO:-/opt/devkitpro}"
export DEVKITARM="${DEVKITARM:-$DEVKITPRO/devkitARM}"
export DEVKITA64="${DEVKITA64:-$DEVKITPRO/devkitA64}"
export VOXEL_JOBS=1
export PATH="$DEVKITPRO/tools/bin:$DEVKITARM/bin:$DEVKITA64/bin:$PATH"
# macOS: GNU make 4 and libpng from Homebrew.
if [ -d /opt/homebrew/opt/make/libexec/gnubin ]; then
    export PATH="/opt/homebrew/opt/make/libexec/gnubin:$PATH"
fi
if [ -d /opt/homebrew/opt/libpng/lib/pkgconfig ]; then
    export PKG_CONFIG_PATH="/opt/homebrew/opt/libpng/lib/pkgconfig${PKG_CONFIG_PATH:+:$PKG_CONFIG_PATH}"
fi

for tool in "$DEVKITA64/bin/aarch64-none-elf-gcc" "$DEVKITARM/bin/arm-none-eabi-as" \
            "$DEVKITPRO/libounce/switch.ld" "$DEVKITPRO/portlibs/switch2/lib/libouncevk-gl.a"; do
    if [ ! -e "$tool" ]; then
        echo "build_switch2: missing $tool" >&2
        exit 1
    fi
done

echo "== tree =="
"$PYTHON" "$ROOT/tools/bootstrap.py" --dir "$TREE_ROOT" --python "$PYTHON"
# The decomp's host tools (gbagfx, mapjson, ...) and generated includes, as
# bootstrap.py --make builds them before a 3DS build.
make -C "$TREE_ROOT" tools -j"$JOBS"
make -C "$TREE_ROOT" generated -j"$JOBS"

# ctr_bundle.py reads the AArch64 executable through LLVM tool names
# (CTR_LLVM_BIN, set by switch.mk); devkitA64's binutils read it.
ELFBIN="$ROOT/switch_port/tools/elfbin"
mkdir -p "$ELFBIN"
for t in readelf nm objcopy; do
    ln -sf "$DEVKITA64/bin/aarch64-none-elf-$t" "$ELFBIN/llvm-$t"
done

echo "== game and data =="
if [ "${CLEAN_BUILD:-0}" = "1" ]; then
    rm -rf "$TREE/build"
fi
rm -f "$TREE/romfs/shaders/voxel.shbin"
if [ "$DATA_BACKEND" = "3" ]; then
    rm -f "$TREE/romfs/data.embedded"
fi

make -C "$TREE" -f "$ROOT/switch_port/switch.mk" -j"$JOBS" PYTHON="$PYTHON" \
    DATA_BACKEND="$DATA_BACKEND" SWITCH2=1 HOSTCC="${HOSTCC:-cc}"

DIST="$ROOT/switch_port/dist-switch2"
APP="$DIST/switch/emerald-nx"
# Remember the previous package's hashes, to report what to copy again.
PREV_HASHES="$(mktemp)"
if [ -d "$APP" ]; then
    ( cd "$DIST" && find switch -type f -print0 | sort -z | xargs -0 shasum -a 256 ) > "$PREV_HASHES"
fi
rm -rf "$DIST"
mkdir -p "$APP/data"

# The game NRO is the whole program on Switch 2; hbmenu lists it by its NACP.
cp "$TREE/emerald-game.nro" "$APP/emerald-nx.nro"
if [ "$DATA_BACKEND" = "3" ]; then
    "$PYTHON" "$ROOT/tools/port_common/staging.py" engine \
        --romfs "$TREE/romfs" --out "$APP/data"
    rm -f "$APP/data/data.embedded"
    cp "$TREE/build/emerald3ds.pak" "$APP/emerald3ds.pak"
else
    cp -a "$TREE/romfs/." "$APP/data/"
fi
cp "$ROOT/switch_port/switch2/PACKAGE_README.txt" "$APP/README.txt"
mkdir -p "$APP/licences"
cp "$ROOT/LICENSE-PORT.md" "$APP/licences/LICENSE-PORT.txt"
cp "$ROOT/NOTICE.md" "$APP/licences/NOTICE.txt"

( cd "$DIST" && rm -f emerald-nx-switch2.zip && zip -qr9 emerald-nx-switch2.zip switch )

# The executable and the data are made together and must match (the engine
# checks the ABI, build ID and game-data bundle): list every file that
# differs from the previous package, so the SD card gets all of them.
NEW_HASHES="$(mktemp)"
( cd "$DIST" && find switch -type f -print0 | sort -z | xargs -0 shasum -a 256 ) > "$NEW_HASHES"
{
    echo "Files that changed since the previous build (copy all of them to the SD card):"
    if [ -s "$PREV_HASHES" ]; then
        # diff exits 1 when the packages differ, which is the normal case.
        { diff <(awk '{print $2, $1}' "$PREV_HASHES") <(awk '{print $2, $1}' "$NEW_HASHES") || true; } \
            | awk '/^[<>]/ {print $2}' | sort -u | sed 's/^/  /'
    else
        echo "  (no previous build: copy the whole switch/ folder)"
    fi
} > "$DIST/CHANGED.txt"
rm -f "$PREV_HASHES" "$NEW_HASHES"

echo
cat "$DIST/CHANGED.txt"
echo
echo "Done: $DIST/switch/emerald-nx/"
echo "Zip:  $DIST/emerald-nx-switch2.zip"
