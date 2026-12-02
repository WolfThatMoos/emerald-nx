#!/usr/bin/env bash
# Build the original game's ELF (unpatched pret/pokeemerald with the pinned
# agbcc, both from upstream.lock) into build/gba-elf, as
# tools/docker_release.py does, and check that it rebuilds the supported ROM
# byte for byte.  gen_recipe.py --gba-elf reads its symbol table (names and
# addresses only) to describe the voxel generators' inputs.
#
#   bash switch_port/switch2/build_gba_elf.sh
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
GBA="$ROOT/build/gba-elf"
JOBS="${JOBS:-4}"
export DEVKITPRO="${DEVKITPRO:-/opt/devkitpro}"
export DEVKITARM="${DEVKITARM:-$DEVKITPRO/devkitARM}"
export PATH="$DEVKITARM/bin:$PATH"
if [ -d /opt/homebrew/opt/make/libexec/gnubin ]; then
    export PATH="/opt/homebrew/opt/make/libexec/gnubin:$PATH"
fi
if [ -d /opt/homebrew/opt/libpng/lib/pkgconfig ]; then
    export PKG_CONFIG_PATH="/opt/homebrew/opt/libpng/lib/pkgconfig${PKG_CONFIG_PATH:+:$PKG_CONFIG_PATH}"
fi

# section key -> repository and commit from upstream.lock
lock() {
    awk -v section="[$1]" -v key="$2" '
        $0 == section { inside = 1; next }
        /^\[/ { inside = 0 }
        inside && $1 == key { gsub(/"/, "", $3); print $3; exit }
    ' "$ROOT/upstream.lock"
}

checkout() {
    local dir="$1" repo="$2" commit="$3"
    if [ ! -d "$dir/.git" ]; then
        git init -q "$dir"
    fi
    git -C "$dir" fetch -q --depth 1 "$repo" "$commit"
    git -C "$dir" checkout -q --force --detach "$commit"
}

mkdir -p "$GBA"
checkout "$GBA/pokeemerald" "$(lock pokeemerald repository)" "$(lock pokeemerald commit)"
checkout "$GBA/agbcc" "$(lock agbcc repository)" "$(lock agbcc commit)"

( cd "$GBA/agbcc" && ./build.sh && ./install.sh ../pokeemerald )
make -C "$GBA/pokeemerald" -j"$JOBS" tools
make -C "$GBA/pokeemerald" -j"$JOBS"

want="$(lock rom sha1)"
got="$(shasum -a 1 "$GBA/pokeemerald/pokeemerald.gba" | awk '{print $1}')"
if [ "$got" != "$want" ]; then
    echo "build_gba_elf: pokeemerald.gba is $got, not the supported ROM $want" >&2
    exit 1
fi
echo "build_gba_elf: $GBA/pokeemerald/pokeemerald.elf (rebuilds the supported ROM $want)"
