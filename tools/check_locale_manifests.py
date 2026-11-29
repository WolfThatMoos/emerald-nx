#!/usr/bin/env python3
"""Check that every locale manifest still matches the patched source tree.

A manifest in tools/locales/ records the SHA-256 of each source file it edits.
A patch that touches one of those files makes the manifest stale, and the
bootstrap of that language then stops on "Source differs from the pinned patched
tree".  That step needs the player's ROM; this check does not, so CI can run it
on the English tree.  tools/rebase_locale_manifests.py moves a stale manifest's
spans to the new sources.

    python tools/check_locale_manifests.py --tree build/upstream
"""
from __future__ import annotations

import argparse
import gzip
import hashlib
import json
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def stale_files(tree: Path, manifest: Path) -> list[str]:
    """The files of `manifest` that are missing from `tree` or differ in it."""
    files = json.loads(gzip.decompress(manifest.read_bytes()))["files"]
    stale = []
    for relative, file in sorted(files.items()):
        path = tree / relative
        # Read as the localize scripts do: universal newlines, then UTF-8.
        if (not path.is_file()
                or hashlib.sha256(path.read_text(encoding="utf-8").encode()).hexdigest() != file["sha256"]):
            stale.append(relative)
    return stale


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--tree", type=Path, required=True,
                        help="bootstrapped English tree, with its generated files")
    parser.add_argument("--known-stale", action="append", default=[], metavar="NAME",
                        help="manifest to report without failing, e.g. japanese (repeatable)")
    args = parser.parse_args()

    if not (args.tree / ".emerald3ds-patches").is_file():
        parser.error("not a bootstrapped tree: %s" % args.tree)
    if (args.tree / ".emerald3ds-locale").exists():
        parser.error("the tree is already localized; check an English one")

    manifests = {path.name[:-len(".json.gz")]: path for path in sorted((ROOT / "tools/locales").glob("*.json.gz"))}
    if not manifests:
        parser.error("no manifests in tools/locales")
    unknown = sorted(set(args.known_stale) - set(manifests))
    if unknown:
        parser.error("no such manifest: " + ", ".join(unknown))

    failed = False
    for name, path in manifests.items():
        stale = stale_files(args.tree, path)
        if not stale:
            note = " (no longer stale: drop its --known-stale)" if name in args.known_stale else ""
            print("%s: ok%s" % (name, note))
            continue
        known = name in args.known_stale
        failed |= not known
        print("%s: %s, %d file(s) differ" % (name, "known stale" if known else "STALE", len(stale)))
        for relative in stale:
            print("    " + relative)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
