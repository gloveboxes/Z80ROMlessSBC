#!/usr/bin/env python3
"""Collect an Apps build artifact for installation on a staged SBC disk."""

import argparse
from pathlib import Path
import re
import shutil


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--image", type=Path, required=True)
    parser.add_argument("--host-file", type=Path, required=True)
    parser.add_argument("--cpm-file", required=True)
    args = parser.parse_args()

    workspace = Path(__file__).resolve().parents[1]
    image = args.image.resolve()
    if (image.parent != workspace / "disks" or
            not re.fullmatch(r"[ABCD]\.img", image.name)):
        parser.error(f"expected a staged image for drive A–D: {image}")
    name = re.fullmatch(r"0:([A-Z0-9_]{1,8}\.(?:COM|LIB|BAS))", args.cpm_file)
    if not name:
        parser.error(f"expected a user-0 CP/M application filename: {args.cpm_file}")
    destination = workspace / "files" / image.stem / name[1]
    with args.host_file.open("rb") as source, destination.open("xb") as output:
        shutil.copyfileobj(source, output)


if __name__ == "__main__":
    main()
