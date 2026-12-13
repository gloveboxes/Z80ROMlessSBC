#!/usr/bin/env python3
"""Recover a drive image from a stopped emulator session."""

from __future__ import annotations

import argparse
from contextlib import ExitStack
import shutil
import sys
import tempfile
from pathlib import Path

DISK_DIR = Path(__file__).resolve().parent
ROOT = DISK_DIR.parents[1]
NATIVE = DISK_DIR / "native"
if __name__ == "__main__":
    sys.path.insert(0, str(ROOT))

from src.cpm import build_images

DRIVES = dict(zip("ABCD", build_images.SOURCE_DISK_NAMES))


def read_disk(image: Path) -> bytes:
    data = image.read_bytes()
    if len(data) != build_images.DISK_IMAGE_BYTES:
        raise ValueError(f"{image} is not a {build_images.DISK_IMAGE_BYTES}-byte native image")
    return data


def read_disks(directory: Path) -> dict[str, bytes]:
    return {drive: read_disk(directory / name) for drive, name in DRIVES.items()}


def publish_disks(directory: Path, originals: dict[str, bytes],
                  updates: dict[str, bytes]) -> None:
    with ExitStack() as stack:
        replacements = []
        for drive, data in updates.items():
            target = directory / DRIVES[drive]
            original = originals[drive]
            if drive == "A":
                offset = build_images.SYSTEM_BYTES
                data = original[:offset] + data[offset:]
            if data == original:
                continue
            if read_disk(target) != original:
                raise ValueError(f"{target} changed during the session; refusing to overwrite it")
            temporary = Path(stack.enter_context(tempfile.TemporaryDirectory(
                prefix=".cpm-save-", dir=directory))) / target.name
            temporary.write_bytes(data)
            shutil.copymode(target, temporary)
            replacements.append((temporary, target))
        for temporary, target in replacements:
            temporary.replace(target)
            print(f"Saved emulator changes to {target}", flush=True)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("drive", choices=DRIVES)
    parser.add_argument("image", nargs="?", type=Path,
                        help="session image (default: build/cpm-session/<drive image name>)")
    args = parser.parse_args()
    name = DRIVES[args.drive]
    image = args.image or ROOT / "build/cpm-session" / name
    try:
        publish_disks(NATIVE, {args.drive: read_disk(NATIVE / name)},
                      {args.drive: read_disk(image)})
    except (OSError, ValueError) as error:
        parser.exit(1, f"CP/M disk recovery failed: {error}\n")


if __name__ == "__main__":
    main()
