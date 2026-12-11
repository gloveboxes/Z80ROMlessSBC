#!/usr/bin/env python3
"""Package the validated partial-SMT fabrication files for JLCPCB."""

import argparse
import json
from pathlib import Path
from tempfile import TemporaryDirectory
from zipfile import ZIP_DEFLATED, ZipFile


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("fabrication", type=Path)
    parser.add_argument("name", help="KiCad board basename")
    args = parser.parse_args()

    gerbers = args.fabrication / "gerbers"
    job = gerbers / f"{args.name}-job.gbrjob"
    layers = json.loads(job.read_text(encoding="utf-8"))["FilesAttributes"]
    gerber_paths = [gerbers / entry["Path"] for entry in layers] + [job]
    output = args.fabrication / f"{args.name}-gerbers.zip"

    with TemporaryDirectory(dir=args.fabrication) as directory:
        temporary_zip = Path(directory) / output.name
        with ZipFile(temporary_zip, "w", ZIP_DEFLATED) as archive:
            for path in gerber_paths:
                archive.write(path, path.name)
            for suffix, file_function, plating in (
                ("PTH", "Plated", "PLATED"),
                ("NPTH", "NonPlated", "NON_PLATED"),
            ):
                path = args.fabrication / "drill" / f"{args.name}-{suffix}.drl"
                drill = path.read_bytes()
                expected = f"; #@! TF.FileFunction,{file_function},1,4,{suffix}".encode()
                if not drill.startswith(b"M48\n") or expected not in drill.splitlines():
                    raise SystemExit(f"{path} lacks the expected {suffix} file function")

                # Use JLCPCB's EasyEDA drill names and explicit plating
                # comments. Keep KiCad's commands and X2 attributes intact.
                layer = f"{suffix}_Through"
                header = f";TYPE={plating}\n;Layer: {layer}\n".encode()
                archive.writestr(f"Drill_{layer}.DRL", header + drill)
        temporary_zip.replace(output)
    print(f"Wrote {output}")


if __name__ == "__main__":
    main()
