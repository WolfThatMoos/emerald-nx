# Emerald NX for Switch 2 (kaiHEN)

The Switch 1 port (`switch_port/`) rebuilt for Nintendo Switch 2 homebrew
under [kaiHEN](https://github.com/ouncebrew/kaihen), with
[ounce-devkit](https://github.com/ouncebrew/ounce-devkit): libounce in place
of libnx, OunceVK (NVK + Zink: Vulkan, EGL, OpenGL ES) in place of
switch-mesa. Everything else - the engine, the Android single-screen backend,
the data pack - is the Switch 1 port unchanged.

Player instructions are in [RELEASE_README.txt](RELEASE_README.txt) (the
release's `README.txt`).

## How it differs from Switch 1

| | Switch 1 | Switch 2 |
| :--- | :--- | :--- |
| Libraries | libnx, switch-mesa | libounce (`-lounce_core`), OunceVK |
| Programs | loader `emerald-nx.nro` + `emerald-game.nro` | one `emerald-nx.nro` |
| Below 4 GiB | the loader maps image, heap and stack with `svcMapProcessCodeMemory` | kaiHEN's RO maps NROs first-fit from `0x8000000`; heap and stack in a `.bss` arena |
| GPU memory | from the game's heap | from a second heap over hbloader's (real `MemType_Heap`) |
| System tick | 19.2 MHz | 31.25 MHz |

### Below 4 GiB without a loader (`src/switch2_lowmem.c`)

The engine keeps addresses in 32-bit fields. A kaiHEN game process may not
call the code-mapping syscalls the Switch 1 loader uses (only RO holds them),
but RO maps every NRO, `.bss` included, at the first free address from the
start of the ASLR region, `0x8000000`. So:

- a 1 GiB `.bss` arena: 8 MiB of main stack, the rest newlib's heap
  (`__libnx_initheap`, weak in libounce);
- `-Wl,--wrap=main`: crt0 enters `__wrap_main`, which checks the layout, logs
  it to `lowmem.log`, and runs the real `main` on the arena's stack;
- newlib's malloc (`-lounce_core`), as on Switch 1.

### The GPU driver's heap (`src/switch2_gpuheap.c`)

OunceVK takes its GPU memory from `malloc` and requires it to be ordinary
heap memory (`MemType_Heap`); the `.bss` arena is `ModuleCodeMutable`, and
the heap region is always above 4 GiB. `switch2.mk` therefore links copies of
two libraries made with `objcopy --redefine-syms`:

- `libouncevk-gl.a` with its `malloc`/`calloc`/`realloc`/`free`/
  `aligned_alloc`/`_memalign_r`/`heapGet*` renamed to `ovk_*`;
- libounce's mimalloc (`libounce_malloc.a`) with every global renamed
  `ovkheap_*`, over hbloader's heap override.

`ovk_free`/`ovk_realloc` route a pointer by the heap it is in (libc's
`strdup`, `asprintf` and `realpath` allocate through newlib for the driver).
The heap is set up by a constructor of priority 100, before mimalloc's own
(101): set up later, every allocation failed.

### Shared files touched

- `switch_port/switch.mk`: platform settings behind `SWITCH2=1`
  (`NX_*` variables); the Switch 1 build's variables are unchanged.
- `switch_port/include/3ds.h`: `SYSCLOCK_ARM11` is 31.25 MHz on Switch 2
  (with 19.2 MHz the frame pacer ran catch-up frames: fast sound).
- `switch_port/emerald_switch.ld`: `__ehdr_start` defined inside `.text`.
  As `= __start__` it was an absolute symbol, whose GOT entry GNU ld
  (binutils 2.46) leaves 0: at any load address but 0 the game data bundles
  refused the image. This applies to the Switch 1 build too.
- `3ds_port/scripts/gen_gamedata_bundle.py`: a 32-bit field against an
  absolute symbol is a constant, not an address (libounce's crt0 stores its
  Switch 2 mark, `__ounce_platform`, that way).

## Building

Requirements: devkitPro with devkitA64, devkitARM and switch-tools;
[ounce-devkit](https://github.com/ouncebrew/ounce-devkit) (`libounce`,
`ouncevk`, `libkaihen`); Python 3.13 with Pillow 12.3.0 (`upstream.lock`);
GNU make 4, a host C compiler, libpng and pkg-config (on macOS: Homebrew
`make libpng pkg-config`).

```sh
PYTHON=python3.13 bash switch_port/switch2/build_switch2.sh
```

It bootstraps its own tree, `build/upstream-switch2`, so it never mixes
objects with a Switch 1 or 3DS build. Output: `switch_port/dist-switch2/`,
and `CHANGED.txt` there lists the files that differ from the previous build.
The game and its data are made together: copy every file it lists.

## Releasing

```sh
python3.13 switch_port/switch2/release_switch2.py --version 0.5.0-switch2 --rom baserom.gba
```

Builds the game, the original game's ELF (`build_gba_elf.sh`: the pinned
pokeemerald and agbcc, checked against the ROM), the recipe and its voxel
programs (as `tools/build_release.py` does for the 3DS), and the release ZIP
with the data builder. It proves that the data builder, run on the ROM as a
player runs it, writes exactly the `emerald3ds.pak` the game was built with,
and runs `tools/release_audit.py --strict --rom` on the ZIP. Output:
`switch_port/release-switch2/` - the ZIP, the bare `emerald-nx.nro` (for an
update when the data did not change) and `SHA256SUMS.txt`. The release never
contains the ROM or a data pack.
