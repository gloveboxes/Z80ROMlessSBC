#!/usr/bin/env python3
"""Embed the web terminal or setup portal in firmware."""

from __future__ import annotations

import base64
import gzip
import hashlib
import json
import re
import sys
from pathlib import Path


def embed_portal(source: str) -> str:
    prefix, form_and_suffix = source.split("<!-- FORM START -->")
    form, suffix = form_and_suffix.split("<!-- FORM END -->")
    directives = []
    for tag in ("style", "script"):
        (content,) = re.findall(fr"<{tag}>(.*?)</{tag}>", source, re.DOTALL)
        digest = base64.b64encode(hashlib.sha256(content.encode("ascii")).digest()).decode("ascii")
        directives.append(f"{tag}-src 'sha256-{digest}'; ")
    header = [f"#define PORTAL_ASSET_CSP {json.dumps(''.join(directives))}"]
    for name, text in (("PREFIX", prefix), ("FORM", form), ("SUFFIX", suffix)):
        header.append(f"#define PORTAL_ASSET_{name} \\")
        header.append(" \\\n".join(json.dumps(line) for line in text.splitlines(keepends=True)))
    return "\n".join(header) + "\n"


def main() -> None:
    if len(sys.argv) == 4 and sys.argv[1] == "--portal":
        source = Path(sys.argv[2]).read_text(encoding="ascii")
        Path(sys.argv[3]).write_text(embed_portal(source), encoding="ascii")
        return
    if len(sys.argv) != 3:
        raise SystemExit("usage: embed_html.py [--portal] INPUT.html OUTPUT.h")
    source = Path(sys.argv[1]).read_bytes()
    compressed = gzip.compress(source, compresslevel=9, mtime=0)
    rows = []
    for offset in range(0, len(compressed), 12):
        chunk = compressed[offset : offset + 12]
        rows.append("  " + ", ".join(f"0x{byte:02x}" for byte in chunk) + ",")
    header = (
        "#ifndef STATIC_HTML_HEX_H\n"
        "#define STATIC_HTML_HEX_H\n\n"
        "static const unsigned char static_html_gz[] = {\n"
        + "\n".join(rows)
        + "\n};\n"
        f"static const unsigned int static_html_gz_len = {len(compressed)}u;\n\n"
        "#endif\n"
    )
    Path(sys.argv[2]).write_text(header, encoding="ascii")


if __name__ == "__main__":
    main()