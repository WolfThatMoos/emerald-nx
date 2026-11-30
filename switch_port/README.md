# Emerald NX - Switch port work area

This directory is the Nintendo Switch port of Emerald 3DS. It is built with
devkitA64/libnx and uses the same game tree as the 3DS/Android ports.

## Current stage

The port now builds the complete two-stage game, not only the loader spike:

- `loader/` builds `emerald-nx.nro`, a small two-stage loader.
- The game NRO (`emerald-game.nro`) is the real Emerald engine, built from
  `3ds_port/full.mk` with the Switch backend in `src/` and
  `android_port/src/` (EGL/GLES3 video, audout audio, libnx input,
  `sdmc:/switch/emerald-nx/` filesystem wrappers).
- `romfs/` is packed as `emerald3ds.pak` beside the two NROs, with only the
  small engine files under `data/`; no protected data is kept in the
  repository.

The loader maps the game NRO below 4 GiB with
`svcMapProcessCodeMemory`, gives it a low heap/stack through the homebrew ABI
(512 MiB, or 256 MiB if that much cannot be allocated; GPU buffers come out of
it too), and jumps to its entrypoint. The game image, its C heap, its thread stacks and
the newlib heap all stay below 4 GiB so the engine's 32-bit address fields keep
working.

The game services `appletMainLoop()` every frame: HOME/exit requests stop the
loop cleanly, focus loss (HOME, a library applet or console sleep) pauses the
audout feeder, and returning resets the frame clocks. The video backend checks
`appletGetOperationMode()` every frame, so handheld 1280x720 and docked
1920x1080 recreate the EGL surface without restarting the game.

Hardware testing is still the last step: the build and the static layout
audits complete on the host, but no console has run the final package yet.

## Build

Bootstrap the pinned game tree once, then run the complete build:

```sh
export DEVKITPRO=/opt/devkitpro
python tools/bootstrap.py
bash switch_port/build_switch.sh
```

Requirements: devkitPro with devkitA64, devkitARM, libnx, switch-tools,
switch-mesa and switch-libdrm_nouveau; Python 3.13 with Pillow; `make`, `zip`
and `llvm-dwarfdump` (MSYS2 LLVM) for the optional audits.

The 3DS bundle scripts call `llvm-readelf`, `llvm-nm` and `llvm-objcopy` from
`tools/elfbin/`. `build_switch.sh` fills that directory from devkitA64's
binutils and keeps any tool already there.

### Other languages

The bootstrap above gives the English game. For another language, pass your own
clean ROM of it, then run the same build script:

```sh
python tools/bootstrap.py --spanish-rom /path/to/rom.gba
bash switch_port/build_switch.sh
```

`--french-rom`, `--german-rom` and `--italian-rom` work the same way. A language
bootstrap also builds the host tools and generated files, so it needs a host
C/C++ compiler and libpng; `--make`, which builds the 3DS game, is not needed.
`--japanese-rom` currently stops with `Source differs from the pinned patched
tree`: its manifest has not been rebased onto the current patches.

### The engine and the data pack go together

`emerald-game.nro` accepts only the data it was built with. Copy both NROs,
`emerald3ds.pak` and `data/` from the same build. A pack from another build,
such as one made by the Emerald 3DS builder or for another language, can be
rejected with `The data pack does not match this release`; the builder that the
message mentions is the 3DS one, so rebuild the package here instead.

Outputs:

```
switch_port/dist/switch/emerald-nx/
    emerald-nx.nro      the low-address loader
    emerald-game.nro    the real Emerald engine
    emerald3ds.pak      all game data in one pack (6,425 entries)
    data/               small engine files read directly (15 files)
    README.txt
    licences/
switch_port/dist/emerald-nx.zip
```

`build_switch.sh` builds the engine files and then packs the 6,425 game data
files into `emerald3ds.pak` with `staging.py`; the SD copy no longer mirrors
6,400 loose files. It preserves the generated `romfs/` data from an earlier
3DS/Android build and rebuilds only the platform objects, bundles and the
Switch executables. To rebuild from an empty object directory:

```sh
CLEAN_BUILD=1 bash switch_port/build_switch.sh
```

`JOBS=N`, `PYTHON=...` and `TREE=...` override the defaults; inside
devkitPro's MSYS2 shell, `PYTHON` can be the Windows Python path. The package
is generated output and must not be committed.

Static layout audits (run from the bootstrapped tree's `3ds_port/`):

```sh
make -f ../../../switch_port/switch.mk check-save-layout
make -f ../../../switch_port/switch.mk check-overlays
```

The save check compares devkitARM's 32-bit layout with devkitA64's for
`SaveBlock1`, `SaveBlock2` and `PokemonStorage`; the overlay check reports
structures laid over GBA-sized storage. The reviewed Switch exceptions are in
`tools/check_overlays.allow`.

## Run the package on hardware

1. Unzip `switch_port/dist/emerald-nx.zip` at the SD card's root, so the
   folder is `sdmc:/switch/emerald-nx/`.
2. On the Switch, open hbmenu and launch `emerald-nx.nro` as a **title
   takeover**: hold **R** while opening a game, then choose the NRO. Do not
   launch it from the album/applet mode; the loader needs the code-memory
   syscalls and a process handle.
3. The game writes:
   - `sdmc:/switch/emerald-nx/loader.log` (recreated each launch)
   - `sdmc:/switch/emerald-nx/emerald-nx.log` (recreated each launch; the
     previous run is kept as `emerald-nx-prev.log`; each run stops at 1 MiB)
   - `boot.log` (early breadcrumbs, recreated each launch)
   - saves and `settings.txt` in the same folder.

   The default log is small: startup steps, errors and one progress line per
   minute. Create an empty `sdmc:/switch/emerald-nx/debug.txt` to enable the
   verbose diagnostics (registers, tilemaps, timings, asset reads) for the
   next launch; the 1 MiB cap still applies.

If the screen stays black, read `loader.log` first: it reports the low image
address, the heap range, and any `svcMapProcessCodeMemory` /
`svcSetProcessMemoryPermission` failure. The loader also refuses to start when
the launcher did not hint those syscalls.

## Why a two-stage loader

Emerald keeps addresses in 32-bit fields. hbloader maps an NRO with
`virtmemFindCodeMemory`, which can return an address above 4 GiB. The loader
forces the game image and its heap/stack into the low range
(128 MiB-2 GiB), so those 32-bit addresses remain valid without a full 64-bit
engine migration.

This is the same mechanism used by toniisound's `smbr-nx` loader and by
`nx-hbloader`; see `SWITCH_PORT_PLAN.md` for the full analysis. The loader
exits the process when the game returns instead of handing the hbloader heap
back with code mappings still attached; Dusklight's Switch port showed the
`InvalidCurrentMemory` failure that cleanup avoids.

## Reference reuse checklist (mandatory)

Before closing any subsystem, compare it with the local reference ports and
record the result:

- `toniisound`: `The-Oracles-Project-NX`, `oracles-nx`, `smbr-nx`,
  `DKC1/2/3Recomp-NX`.
- `Alexgg1014`: `The-Legend-of-Zelda-Twilight-Princess-Alek-s-Ultimate-NX-Edition`.

Checklist:

- [x] Loader: `smbr-nx/source/so_util.c`, `nx-hbloader/source/main.c`, TP
      `switch_elf_memory.cpp`/`code_arena.c`; exit cleanup. Adopted the page
      permission order and the syscall-hint check; kept the low-address gap
      search and process exit that Emerald needs.
- [x] Build/NRO: Oracles `CMakeLists.txt`, `build_switch.sh`,
      `nx_create_nro`, `Switch.cmake` flags; `.nacp`/icon. Kept the Makefile
      for the large game tree and copied the release layout.
- [x] Video: Oracles `SDL_WINDOW_OPENGL`/`opengles2`, smbr `egl_setup`,
      DKC presenter; 720p/1080p and dock changes. Used direct NWindow/EGL
      (closest to `android_video.c`), with 1280x720 / 1920x1080 mode changes.
- [x] Audio: Oracles/oracles-nx SDL3 audio and
      `sdl-switch-audio.patch`; smbr audout feeder; underrun/drift handling.
      Kept the Android ring/resampler and used libnx audout directly; no SDL3
      dependency.
- [x] Input: Oracles `sdl_window.c`, oracles-nx `app.c`/`controls.c`, DKC
      `switch_gamepad.c`; letter mapping, ZL/ZR, touch, HOME exclusion. Used
      libnx pad/touch with letter-based A/B/X/Y and panel-only touch.
- [x] Filesystem: Oracles `sdmc:/switch/...`, oracles-nx ROM installer, TP
      startup/FS layer; `emerald3ds.pak` and `data/` external, saves/logs. Kept path wrappers
      because Emerald hardcodes 3DS paths.
- [x] Lifecycle: Oracles 8 MiB thread/log, TP `AppletType`, `userAppInit`/
      `userAppExit`, code-memory cleanup. The game runs from the loader's
      config entries and exits the process through `switch_after_game`.
- [x] If the reference is more complete, reuse/adapt it; if ours is better for
      Emerald's 32-bit model, keep ours and note the edge cases adopted.

## Layout

- `loader/` - low-address NRO loader.
- `src/` - Switch host layer (video/audio/input/FS/lifecycle).
- `game/` - the Emerald game NRO built from `3ds_port/full.mk`.
- `data/` - small engine files; `emerald3ds.pak` at the app root holds the
  generated game data. Neither is committed.
- `patches/` - port and platform patches.
- `build/`, `dist/` - generated outputs, ignored by git.

No ROMs, saves, extracted assets or other protected content belong in this
repository.
