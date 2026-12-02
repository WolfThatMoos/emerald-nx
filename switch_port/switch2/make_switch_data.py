#!/usr/bin/env python3
"""Make Emerald NX's game data (emerald3ds.pak) for Switch 2 from your own ROM.

    python3 make_switch_data.py --rom "Pokemon Emerald.gba"

The release does not contain the game: this rebuilds its data from your
cartridge's ROM (Pokemon Emerald, USA/Europe) with the Emerald 3DS builder and
this release's recipe, and writes it into the release's own SD-card folder:

    switch/emerald-nx/emerald3ds.pak

Then copy the switch/ folder to the root of the Switch 2's SD card.

Needs Python 3.11 or newer with Pillow (python3 -m pip install Pillow).
"""
from __future__ import annotations

import argparse
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
# The release keeps the builder package and the payload beside this script.
sys.path.insert(0, str(HERE))

from emerald3ds_builder.build import Payload, build_pack, select_payload  # noqa: E402
from emerald3ds_builder.errors import BuilderError  # noqa: E402
from emerald3ds_builder.rom import load_rom  # noqa: E402

DEFAULT_OUTPUT = HERE.parent / "switch" / "emerald-nx"


def progress(fraction: float, message: str) -> None:
    sys.stdout.write("\r[%3d%%] %-72s" % (int(fraction * 100), message))
    sys.stdout.flush()
    if fraction >= 1.0:
        sys.stdout.write("\n")


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--rom", required=True, type=Path, help="your Pokemon Emerald ROM (.gba)")
    ap.add_argument("--output", type=Path, default=DEFAULT_OUTPUT,
                    help="folder to write emerald3ds.pak into (default: %s)" % DEFAULT_OUTPUT)
    ap.add_argument("--payload", type=Path, default=HERE / "payload", help=argparse.SUPPRESS)
    args = ap.parse_args()

    try:
        payload = Payload(args.payload)
        rom = load_rom(args.rom)
        select_payload(payload, rom.sha1)
        args.output.mkdir(parents=True, exist_ok=True)
        pak = args.output / "emerald3ds.pak"
        info = build_pack(args.rom, payload, pak, progress, rom=rom)
    except BuilderError as exc:
        print("\nError: %s" % exc, file=sys.stderr)
        return 1
    print("Times (%s): %s" % (info["rom"], ", ".join("%s %.1f s" % t for t in info["timings"])))
    print("Wrote %s" % pak)
    print("Now copy the switch/ folder to the root of your Switch 2's SD card.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
