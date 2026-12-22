#!/usr/bin/env python3
"""Check shared wiring in the breadboard docs against the SMT net manifest."""

from __future__ import annotations

import json
import re
from pathlib import Path


REPO_ROOT = Path(__file__).resolve().parent.parent
MANIFEST_PATH = REPO_ROOT / "hardware/kicad-smt/reports/net_manifest.json"
DOC_PATHS = [
    REPO_ROOT / "docs/docs/en/hardware/pin-mapping.md",
    REPO_ROOT / "docs/docs/en/hardware/address-interface.md",
    REPO_ROOT / "docs/docs/en/hardware/output-buffer.md",
    REPO_ROOT / "docs/docs/en/hardware/bus-isolation.md",
    REPO_ROOT / "docs/docs/en/implementation/phase-4-address-bus.md",
]
AGGREGATE_HEADINGS = {"Memory Control", "Power and Fixed Pins"}
FIXED_ENDPOINT_NETS = {
    "U1.11": "+5V", "U1.16": "INT_N", "U1.17": "NMI_N", "U1.29": "GND",
    "U2.2": "SRAM_A16", "U2.16": "GND", "U2.30": "+5V", "U2.32": "+5V",
    "U3.7": "GND", "U3.12": "GND", "U3.13": "GND", "U3.14": "+5V",
    "U3.1": "RD_5V_N", "U3.2": "BOOT_READ_DISABLE_5V", "U3.3": "SRAM_OE_N",
    "U3.4": "IORQ_N", "U3.5": "IO_RELEASE", "U3.6": "WAIT_N",
    "U3.8": "DATA_UP_OE_N", "U3.9": "RD_N", "U3.10": "PICO_DATA_UP_OE_N",
    "U4.1": "GND", "U4.10": "GND", "U4.19": "GND", "U4.20": "+5V",
    "U4.15": "GND", "U4.17": "PICO_GP8", "U4.3": "SRAM_A16",
    "R24.1": "PICO_GP8", "R24.2": "GND",
    "U7.1": "GND", "U7.10": "GND", "U7.13": "A1", "U7.15": "A2",
    "U7.17": "A4", "U7.19": "GND", "U7.20": "+3V3",
    "U9.1": "+5V", "U9.10": "GND", "U9.19": "DATA_UP_OE_N", "U9.20": "+5V",
    "U10.1": "GND", "U10.10": "GND", "U10.19": "DATA_DOWN_OE_N", "U10.20": "+3V3",
    "J1.A4": "+5V", "J1.A9": "+5V", "J1.B4": "+5V", "J1.B9": "+5V",
    "J1.A1": "GND", "J1.A12": "GND", "J1.B1": "GND", "J1.B12": "GND",
    "J1.SH": "GND",
    "D1.1": "VSYS", "D1.2": "+5V",
    "A1.38": "GND", "A1.39": "VSYS",
    "A1.11": "PICO_GP8", "A1.29": "PICO_GP22", "A1.31": "PICO_GP26",
    "J2.1": "PICO_GP22", "J2.2": "PICO_GP26",
    "J2.3": "+3V3", "J2.4": "GND",
    "A2.VCC": "+3V3", "A2.GND": "GND",
    "A2.SCK": "PICO_GP26", "A2.SDA": "PICO_GP22",
}
DOCUMENTED_NO_CONNECTS = {
    "J1.A6", "J1.A7", "J1.B6", "J1.B7", "J1.A8", "J1.B8",
    "U1.18", "U1.27", "U1.28", "U2.1", "U3.11", "U4.5",
    "A1.30", "A1.35", "A1.37", "A1.40",
}
DEVICE_REFS = [
    ("SN74AHCT244", "U4"), ("AHCT244", "U4"),
    ("SN74AHCT245", "U9"), ("AHCT245", "U9"),
    ("SN74LVC245", "U10"), ("LVC245", "U10"),
    ("SN74LVC244", "U7"), ("LVC244", "U7"),
    ("SN74HCT32", "U3"), ("HCT32", "U3"),
    ("Z84C00", "U1"), ("Z80", "U1"), ("SRAM", "U2"), ("Pico", "A1"),
]
PICO_HEADER_BY_GP = {
    0: 1, 1: 2, 2: 4, 3: 5, 4: 6, 5: 7, 6: 9, 7: 10, 8: 11,
    9: 12, 10: 14, 11: 15, 12: 16, 13: 17, 14: 19, 15: 20,
    16: 21, 17: 22, 18: 24, 19: 25, 20: 26, 21: 27, 22: 29,
    26: 31, 27: 32, 28: 34,
}
NODE_RE = re.compile(r'([A-Za-z][A-Za-z0-9_]*)\["(.*?)"\]')
EDGE_RE = re.compile(r"^\s*([A-Za-z][A-Za-z0-9_]*)\s*(?:-->|<-->)\s*([A-Za-z][A-Za-z0-9_]*)\s*$")
HEADING_RE = re.compile(r"^#{2,3}\s+(.+?)\s*$")
CHECKLIST_ID_RE = re.compile(r'data-checklist-id="([^"]+)"')
REFERENCE_RE = re.compile(r"\b([ADJRU]\d+)\b")
# Three-column checklist rows state a wire as "A connects to B" and a
# two-terminal part as "... R24 ... connects A to B".
WIRE_SENTENCE_RE = re.compile(r"^(.+?)\s+connects to\s+(.+?)\.?$")
PART_SENTENCE_RE = re.compile(r"\b(R\d+)\b.*?\bconnects\s+(.+?)\s+to\s+(.+?)\.?$")


def endpoint_for(label: str) -> str | None:
    text = label.replace("<br/>", " ")
    if text == "External regulated +5 V":
        return "J1.A4"
    if text.startswith("1N5819"):
        return "D1"
    if text.startswith("Q1 base"):
        return "Q1.2"
    if text.startswith("Q1 collector"):
        return "Q1.3"

    reference = next((ref for name, ref in DEVICE_REFS if name in text), None)
    if reference is None:
        reference_match = REFERENCE_RE.search(text)
        if reference_match is None:
            return None
        reference = reference_match.group(1)

    header_match = re.search(r"header pin\s+(\d+)", text)
    if reference == "A1" and header_match:
        return f"A1.{header_match.group(1)}"
    if reference == "A1":
        gp_match = re.search(r"\bGP(\d+)\b", text)
        if gp_match:
            gpio = int(gp_match.group(1))
            if gpio not in PICO_HEADER_BY_GP:
                raise ValueError(f"unsupported Pico GPIO in label: {label}")
            return f"A1.{PICO_HEADER_BY_GP[gpio]}"

    pin_match = re.search(r"\bpin\s+(\d+)\b", text)
    if pin_match:
        return f"{reference}.{pin_match.group(1)}"
    return None


def net_for(label: str, endpoint_net: dict[str, str]) -> str | None:
    """Resolves a documented endpoint, or a ground reference, to its net."""
    if re.fullmatch(r"(common\s+)?GND", label.strip()):
        return "GND"
    endpoint = endpoint_for(label)
    return endpoint_net.get(endpoint) if endpoint else None


def mermaid_blocks(path: Path) -> list[tuple[str, int, str]]:
    blocks: list[tuple[str, int, str]] = []
    heading = ""
    lines = path.read_text(encoding="utf-8").splitlines()
    index = 0
    while index < len(lines):
        heading_match = HEADING_RE.match(lines[index])
        if heading_match:
            heading = heading_match.group(1)
        if lines[index].strip() != "```mermaid":
            index += 1
            continue
        start_line = index + 1
        index += 1
        body: list[str] = []
        while index < len(lines) and lines[index].strip() != "```":
            body.append(lines[index])
            index += 1
        blocks.append((heading, start_line, "\n".join(body)))
        index += 1
    return blocks


def main() -> None:
    document = json.loads(MANIFEST_PATH.read_text(encoding="utf-8"))
    manifest = document["nets"]
    endpoint_net = {
        endpoint: net
        for net, endpoints in manifest.items()
        for endpoint in endpoints
        if not endpoint.startswith("#FLG")
    }
    for reference, pins in document["breadboard_resistor_equivalents"].items():
        for number, endpoint in pins.items():
            endpoint_net[f"{reference}.{number}"] = endpoint_net[endpoint]
    errors: list[str] = []
    checked_edges = 0
    checked_blocks = 0
    checked_table_edges = 0
    checked_part_rows = 0
    aggregate_blocks: list[str] = []

    for endpoint, expected_net in FIXED_ENDPOINT_NETS.items():
        actual_net = endpoint_net.get(endpoint)
        if actual_net != expected_net:
            errors.append(
                f"fixed endpoint {endpoint}: expected {expected_net}, got {actual_net}"
            )
    for endpoint in DOCUMENTED_NO_CONNECTS:
        if endpoint in endpoint_net:
            errors.append(
                f"documented no-connect {endpoint} unexpectedly joins {endpoint_net[endpoint]}"
            )

    for path in DOC_PATHS:
        for line, text in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
            id_match = CHECKLIST_ID_RE.search(text)
            if id_match is None or not text.lstrip().startswith("|"):
                continue
            cells = [cell.strip() for cell in text.split("|")[1:-1]]
            location = f"{path.relative_to(REPO_ROOT)}:{line} (wiring table)"
            is_wire = id_match.group(1).startswith("wire-")
            part_match = (PART_SENTENCE_RE.search(cells[2])
                          if not is_wire and len(cells) == 3 else None)
            if part_match:
                part, first, second = part_match.groups()
                try:
                    expected = {net_for(first, endpoint_net), net_for(second, endpoint_net)}
                except ValueError as error:
                    errors.append(f"{location}: {error}")
                    continue
                actual = {endpoint_net.get(f"{part}.1"), endpoint_net.get(f"{part}.2")}
                if None in expected or None in actual:
                    errors.append(f"{location}: unresolved part or endpoint: {cells[2]!r}")
                elif expected != actual:
                    errors.append(f"{location}: {part} joins {sorted(actual)}, "
                                  f"documented {sorted(expected)}")
                else:
                    checked_part_rows += 1
                continue
            if not is_wire:
                continue
            if len(cells) == 3:
                sentence = WIRE_SENTENCE_RE.match(cells[2])
                if sentence is None:
                    errors.append(f"{location}: expected 'A connects to B'")
                    continue
                labels = sentence.groups()
            elif len(cells) == 4:
                labels = tuple(cells[2:])
            else:
                errors.append(f"{location}: expected three or four wiring-table columns")
                continue
            try:
                left, right = (endpoint_for(label) for label in labels)
            except ValueError as error:
                errors.append(f"{location}: {error}")
                continue
            if left not in endpoint_net or right not in endpoint_net:
                errors.append(f"{location}: unresolved or absent endpoint: {list(labels)}")
            elif endpoint_net[left] != endpoint_net[right]:
                errors.append(f"{location}: {left} and {right} do not share a net")
            else:
                checked_table_edges += 1

        for heading, line, body in mermaid_blocks(path):
            if not body.startswith("block-beta"):
                continue
            location = f"{path.relative_to(REPO_ROOT)}:{line} ({heading})"
            if heading in AGGREGATE_HEADINGS:
                aggregate_blocks.append(location)
                continue

            nodes = dict(NODE_RE.findall(body))
            edges = [EDGE_RE.match(item) for item in body.splitlines()]
            edges = [match.groups() for match in edges if match]
            if not edges:
                errors.append(f"{location}: no chip-pair edges found")
                continue
            checked_blocks += 1

            for left_id, right_id in edges:
                left_label = nodes.get(left_id)
                right_label = nodes.get(right_id)
                if left_label is None or right_label is None:
                    errors.append(f"{location}: undefined edge node {left_id} -> {right_id}")
                    continue
                try:
                    left = endpoint_for(left_label)
                    right = endpoint_for(right_label)
                except ValueError as error:
                    errors.append(f"{location}: {error}")
                    continue
                if left is None or right is None:
                    errors.append(
                        f"{location}: cannot resolve {left_label!r} -> {right_label!r}"
                    )
                    continue

                if left == "D1" or right == "D1":
                    other = right if left == "D1" else left
                    diode_pin = "D1.2" if endpoint_net.get(other) == "+5V" else "D1.1"
                    left = diode_pin if left == "D1" else left
                    right = diode_pin if right == "D1" else right

                if {left, right} == {"U3.19", "Q1.2"}:
                    series_ok = (
                        endpoint_net.get("U3.19") == endpoint_net.get("R29.1")
                        and endpoint_net.get("R29.2") == endpoint_net.get("Q1.2")
                    )
                    if not series_ok:
                        errors.append(f"{location}: U3.19 -> R29 -> Q1.2 series path differs")
                    else:
                        checked_edges += 1
                    continue

                if left not in endpoint_net or right not in endpoint_net:
                    missing = [item for item in (left, right) if item not in endpoint_net]
                    errors.append(f"{location}: endpoint absent from manifest: {missing}")
                    continue
                if endpoint_net[left] != endpoint_net[right]:
                    errors.append(
                        f"{location}: {left_label!r} ({left}={endpoint_net[left]}) != "
                        f"{right_label!r} ({right}={endpoint_net[right]})"
                    )
                    continue
                checked_edges += 1

    if errors:
        raise SystemExit("Documentation interconnect audit failed:\n- " + "\n- ".join(errors))

    print(
        f"PASS: {checked_edges} chip-pair edges in {checked_blocks} diagrams "
        "match KiCad net membership"
    )
    print(f"PASS: {checked_table_edges} wiring-table edges match KiCad net membership")
    print(f"PASS: {checked_part_rows} documented series parts match KiCad net membership")
    print(
        f"PASS: {len(FIXED_ENDPOINT_NETS)} fixed endpoints and "
        f"{len(DOCUMENTED_NO_CONNECTS)} no-connects match KiCad"
    )
    print(
        "INFO: redundant aggregate views excluded from edge counting: "
        + ", ".join(aggregate_blocks)
    )


if __name__ == "__main__":
    main()
