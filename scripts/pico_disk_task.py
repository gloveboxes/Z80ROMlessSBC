#!/usr/bin/env python3
"""Build and flash a selected CP/M disk or all disks for the VS Code task."""

from __future__ import annotations

import argparse
from pathlib import Path
import subprocess
import sys


ROOT = Path(__file__).resolve().parents[1]
OUTPUT_DIR = "build/cpm-disk-update"
DISK_IMAGES = {
    "A": "drive_a_cpm63k-z80.img",
    "B": "drive_b_bdsc.img",
    "C": "drive_c_escape.img",
    "D": "drive_d_blank.img",
}
CONFIRMATION = "Replace selected disks"


def flash_arguments(selection: str) -> list[str]:
    if selection == "ALL":
        drives = "ABCD"
    elif selection in DISK_IMAGES:
        drives = selection
    else:
        raise ValueError("Disk selection must be A, B, C, D or ALL")

    arguments = [sys.executable, "scripts/pico_flash.py", "disks"]
    if selection == "ALL":
        arguments.extend(["--boot-package", f"{OUTPUT_DIR}/z80boot.pkg"])
    for drive in drives:
        arguments.extend(["--drive", f"{drive}={OUTPUT_DIR}/{DISK_IMAGES[drive]}"])
    arguments.extend(["--power-confirmed", "--force"])
    return arguments


def run(selection: str, confirmation: str, build_apps: bool = False) -> int:
    if confirmation != CONFIRMATION:
        print("Disk flash cancelled; Pico was not touched.")
        return 1

    flash_command = flash_arguments(selection)
    import serial

    print(f"Using {sys.executable} (pyserial import OK)", flush=True)
    if build_apps:
        subprocess.run(
            [
                sys.executable,
                "scripts/z80_docker.py",
                "apps",
                "-d",
                str(ROOT / "src/disks/native"),
                "--drive",
                selection,
            ],
            cwd=ROOT,
            check=True,
        )
    subprocess.run(
        [
            sys.executable,
            "scripts/z80_docker.py",
            "images",
            "--output-dir",
            OUTPUT_DIR,
        ],
        cwd=ROOT,
        check=True,
    )
    subprocess.run(flash_command, cwd=ROOT, check=True)
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--selection", required=True, choices=[*DISK_IMAGES, "ALL"])
    parser.add_argument("--confirmation", required=True)
    parser.add_argument("--build-apps", action="store_true")
    args = parser.parse_args()
    try:
        return run(args.selection, args.confirmation, args.build_apps)
    except subprocess.CalledProcessError as error:
        print(f"Disk task failed (exit code {error.returncode}); see output above.",
              file=sys.stderr)
        return error.returncode if error.returncode > 0 else 1


if __name__ == "__main__":
    raise SystemExit(main())
