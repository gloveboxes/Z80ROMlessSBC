#!/usr/bin/env python3
"""Generate the native KiCad 10 assembly model for one stock HP9556 half."""

from collections import defaultdict
from dataclasses import dataclass
import argparse
import json
import math
import os
from pathlib import Path
import re
import subprocess
from tempfile import TemporaryDirectory
from uuid import NAMESPACE_URL, uuid5
import xml.etree.ElementTree as ET

NAME = "hp9556_speaker"
OUT = Path(__file__).resolve().parents[1] / "hardware" / "kicad-hp9556-speaker"
LIB = "HP9556Speaker"
SYMBOLS = Path(os.environ.get("KICAD_SYMBOL_DIR",
    "/Applications/KiCad/KiCad.app/Contents/SharedSupport/symbols"))
COLUMNS = "ABCDEFGHIJKLMNOP"
ROWS = range(1, 21)
HOLES = {f"{column}{row}": (3.45 + index * 2.54, 9.10 + (row - 1) * 2.54)
         for index, column in enumerate(COLUMNS) for row in ROWS}
MOUNTS = [(4.85, 2.5), (40.15, 2.5), (4.85, 62), (40.15, 62)]
SPEAKER_CENTER = (22.5, 57.5)
SPEAKER_RADIUS = 15
SOCKET_CENTER = (22.5, 15.45)
TRANSISTOR_CENTER = (34.65, 29.61)
ORIGIN = (100, 55)


@dataclass(frozen=True)
class Part:
    ref: str
    symbol: str
    value: str
    holes: tuple
    nets: tuple
    at: tuple


PARTS = [
    Part("J1", "Connector_Generic:Conn_01x04", "Pico and OLED", ("M3", "L3", "K5", "K3"),
         ("+3V3", "GND", "SDA", "SCL"), (43.18, 58.42)),
    Part("U1", "MCU_Microchip_ATtiny:ATtiny85-20P", "ATtiny85-20P",
         ("G2", "G3", "G4", "G5", "J5", "J4", "J3", "J2"),
         ("RESET", None, None, "GND", "SDA", "PWM", "SCL", "+3V3"), (99.06, 60.96)),
    Part("R1", "Device:R", "10k", ("A2", "F2"), ("+3V3", "RESET"), (43.18, 99.06)),
    Part("R2", "Device:R", "1k", ("O5", "N7"), ("PWM", "BASE"), (142.24, 60.96)),
    Part("R3", "Device:R", "10k", ("N7", "L8"), ("BASE", "GND"), (162.56, 60.96)),
    Part("Q1", "Transistor_BJT:2N3904", "2N3904", ("L9", "N9", "N10"),
         ("GND", "BASE", "COLLECTOR"), (187.96, 60.96)),
    Part("D1", "Diode:1N4148", "1N4148", ("P11", "O11"),
         ("+3V3", "COLLECTOR"), (228.60, 60.96)),
    Part("C1", "Device:C", "100n", ("I6", "H6"), ("+3V3", "GND"), (62.23, 99.06)),
    Part("C2", "Device:C", "100n", ("M6", "L6"), ("+3V3", "GND"), (82.55, 99.06)),
    Part("C3", "Device:C_Polarized", "10u", ("M13", "L13"), ("+3V3", "GND"), (102.87, 99.06)),
    Part("R4", "Device:R", "47R", ("A10", "F10"), ("+3V3", "TRIM_IN"), (142.24, 99.06)),
    Part("RV1", "Device:R_Potentiometer_Trim", "RT4354 1k", ("N13", "O14", "N15"),
         ("TRIM_IN", "SPK_POS", "SPK_POS"), (193.04, 99.06)),
    Part("LS1", "Device:Speaker", "8R 0.25W", ("O16", "J11"),
         ("SPK_POS", "COLLECTOR"), (238.76, 99.06)),
]
LINKS = [
    ("W1", "F5", "D5", "GND"), ("W2", "K2", "M2", "+3V3"),
    ("W0", "K4", "N5", "PWM"),
    ("W3", "O7", "O9", "BASE"),
    ("W5a", "G10", "J10", "TRIM_IN"),
    ("W5b", "K10", "N12", "TRIM_IN"), ("W5c", "O12", "O13", "TRIM_IN"),
    ("B2", "N11", "K11", "COLLECTOR"), ("W6", "O10", "N11", "COLLECTOR"),
    ("B3", "N14", "O15", "SPK_POS"), ("B4", "O15", "N16", "SPK_POS"),
]


def jumper_path(name, start, end):
    heights = {"W0": 2, "W1": 2, "W2": 2, "W3": 7,
               "W5a": 2, "W5b": 5, "W5c": 1.5, "W6": 2,
               "B2": 3, "B3": 1.5, "B4": 1.5}
    a, b = HOLES[start], HOLES[end]
    height = heights[name]
    return [(a[0], a[1], 0.1), (a[0], a[1], height),
            (b[0], b[1], height), (b[0], b[1], 0.1)]


# Approximate assembly model, in board-local millimetres. Components and
# insulated jumpers are deliberately elevated where their paths cross.
def assembly_model():
    shapes = []

    def material(color):
        return f'appearance Appearance {{ material Material {{ diffuseColor {color} }} }}'

    def box(center, size, color, angle=0):
        x, y, z = center
        shapes.append(f'Transform {{ translation {x} {-y} {z} rotation 0 0 1 {angle} '
                      f'children [ Shape {{ {material(color)} geometry Box '
                      f'{{ size {size[0]} {size[1]} {size[2]} }} }} ] }}')

    def cylinder_geometry(radius, height):
        sides = 16
        vertices = [(radius * math.cos(2 * math.pi * i / sides), y,
                     radius * math.sin(2 * math.pi * i / sides))
                    for y in (-height / 2, height / 2) for i in range(sides)]
        faces = [(i, (i + 1) % sides, (i + 1) % sides + sides, i + sides)
                 for i in range(sides)]
        faces += [tuple(reversed(range(sides))), tuple(range(sides, 2 * sides))]
        points = ", ".join(f"{x} {y} {z}" for x, y, z in vertices)
        indices = ", ".join(" ".join(map(str, face)) + " -1" for face in faces)
        return f'IndexedFaceSet {{ solid FALSE coord Coordinate {{ point [ {points} ] }} coordIndex [ {indices} ] }}'

    def cylinder(center, radius, height, color):
        x, y, z = center
        shapes.append(f'Transform {{ translation {x} {-y} {z} rotation 1 0 0 1.570796327 '
                      f'children [ Shape {{ {material(color)} geometry '
                      f'{cylinder_geometry(radius, height)} }} ] }}')

    def wire(a, b, radius, color):
        x1, y1, z1 = a
        x2, y2, z2 = b
        dx, dy, dz = x2 - x1, -(y2 - y1), z2 - z1
        length = math.sqrt(dx * dx + dy * dy + dz * dz)
        axis = (dz, 0, -dx)
        axis_length = math.hypot(axis[0], axis[2])
        axis = (1, 0, 0) if axis_length < 1e-9 else tuple(v / axis_length for v in axis)
        angle = math.acos(max(-1, min(1, dy / length)))
        shapes.append(f'Transform {{ translation {(x1+x2)/2} {-(y1+y2)/2} {(z1+z2)/2} '
                      f'rotation {axis[0]} {axis[1]} {axis[2]} {angle} '
                      f'children [ Shape {{ {material(color)} geometry '
                      f'{cylinder_geometry(radius, length)} }} ] }}')

    metal = "0.65 0.65 0.65"
    # Socket and IC; the notch end is toward row 1.
    box((*SOCKET_CENTER, 2.0), (10.1, 10.0, 4.0), "0.12 0.12 0.12")
    box((*SOCKET_CENTER, 4.5), (7.5, 9.0, 1.0), "0.05 0.05 0.05")
    cylinder((SOCKET_CENTER[0] - 3.26, SOCKET_CENTER[1] - 3.49, 5.05),
             0.42, 0.1, "0.85 0.85 0.85")

    for part in PARTS:
        if part.ref not in {"R1", "R4"}:
            continue
        a, b = (HOLES[h] for h in part.holes)
        center = ((a[0] + b[0]) / 2, (a[1] + b[1]) / 2, 1.7)
        for endpoint in (a, b):
            wire((endpoint[0], endpoint[1], 0), center, 0.25, metal)
        angle = -math.atan2(b[1] - a[1], b[0] - a[0])
        box(center, (6.3, 2.4, 2.4), "0.72 0.57 0.37", angle)

    for ref, color in (("R2", "0.72 0.57 0.37"),
                       ("R3", "0.72 0.57 0.37"), ("D1", "0.75 0.35 0.15")):
        part = next(p for p in PARTS if p.ref == ref)
        a, b = (HOLES[h] for h in part.holes)
        cylinder((a[0], a[1], 2.3), 1.05, 4.0, color)
        wire((b[0], b[1], 0), (a[0], a[1], 4.3), 0.22, metal)
        if ref == "D1":
            cylinder((a[0], a[1], 4.15), 1.08, 0.3, "0.12 0.12 0.12")

    for ref in ("C1", "C2", "C3"):
        part = next(p for p in PARTS if p.ref == ref)
        a, b = (HOLES[h] for h in part.holes)
        center = ((a[0] + b[0]) / 2, (a[1] + b[1]) / 2)
        if ref == "C3":
            cylinder((*center, 3.2), 2.5, 6.0, "0.12 0.12 0.18")
            cylinder((center[0], center[1], 6.23), 2.2, 0.05, "0.65 0.65 0.65")
        else:
            box((*center, 1.8), (4.0, 2.0, 3.2), "0.72 0.42 0.12")

    # TO-92 flat face points toward row 20; onsemi's 1/2/3 are E/B/C.
    x, y = TRANSISTOR_CENTER
    angle = math.asin(1.45 / 2.35)
    outline = [(2.35 * math.cos(angle - i * (math.pi + 2 * angle) / 16),
                -2.35 * math.sin(angle - i * (math.pi + 2 * angle) / 16))
               for i in range(17)]
    vertices = [(px, py, z) for z in (3.0, 7.8) for px, py in outline]
    count = len(outline)
    faces = [(i, (i + 1) % count, (i + 1) % count + count, i + count)
             for i in range(count)]
    faces += [tuple(reversed(range(count))), tuple(range(count, 2 * count))]
    points = ", ".join(f"{px} {py} {z}" for px, py, z in vertices)
    indices = ", ".join(" ".join(map(str, face)) + " -1" for face in faces)
    shapes.append(f'Transform {{ translation {x} {-y} 0 children [ Shape {{ '
                  f'{material("0.12 0.12 0.12")} geometry IndexedFaceSet {{ solid FALSE '
                  f'coord Coordinate {{ point [ {points} ] }} coordIndex [ {indices} ] }} }} ] }}')
    transistor = next(part for part in PARTS if part.ref == "Q1")
    for offset, hole in zip((-1.27, 0, 1.27), transistor.holes, strict=True):
        hx, hy = HOLES[hole]
        wire((x + offset, y, 3.0), (hx, hy, 0.1), 0.22, metal)
    # The pot is raised on formed leads so top-side jumper ends remain accessible.
    box((39.01, 42.12, 7.3), (6.4, 6.4, 4.6), "0.18 0.32 0.68")
    cylinder((39.01, 42.12, 9.65), 1.45, 0.1, "0.85 0.85 0.8")
    for hole in ("N13", "O14", "N15"):
        x, y = HOLES[hole]
        wire((x, y, 0), (x, y, 5), 0.25, metal)

    # Speaker is a generic 30 mm envelope, not a model of the purchased frame.
    cylinder((*SPEAKER_CENTER, 2.0), SPEAKER_RADIUS, 4.0, "0.17 0.32 0.60")
    cylinder((*SPEAKER_CENTER, 4.1), 12.5, 0.2, "0.65 0.68 0.70")
    cylinder((*SPEAKER_CENTER, 4.25), 3.0, 0.2, "0.25 0.25 0.25")

    colors = {"GND": "0.12 0.12 0.12", "+3V3": "0.85 0.10 0.10",
              "PWM": "0.85 0.7 0.1", "BASE": "0.12 0.55 0.15",
              "TRIM_IN": "0.95 0.48 0.05", "COLLECTOR": "0.55 0.20 0.65",
              "SPK_POS": "0.20 0.45 0.85"}
    for name, start, end, net in LINKS:
        points = jumper_path(name, start, end)
        for first, second in zip(points, points[1:]):
            wire(first, second, 0.35, colors[net])
    return "#VRML V2.0 utf8\n" + "\n".join(shapes) + "\n"
# These are stock copper edges only. Adjacent fingers use opposite end buses.
FACTORY = [(f"{a}1", f"{b}1") for a, b in zip(COLUMNS, COLUMNS[1:])]
FACTORY += [(f"{a}20", f"{b}20") for a, b in zip(COLUMNS[1:-1], COLUMNS[2:-1])]
FACTORY += [(f"{c}{r}", f"{c}{r + 1}") for c in "AP" for r in range(1, 20)]
FACTORY += [(f"{c}{r}", f"{c}{r + 1}") for c in "EIM" for r in range(1, 19)]
FACTORY += [(f"{c}{r}", f"{c}{r + 1}") for c in "DHL" for r in range(2, 20)]
FACTORY += [(f"{a}{r}", f"{b}{r}") for a, b in ("BC", "FG", "JK", "NO") for r in range(2, 20)]


def q(value):
    return json.dumps(value, ensure_ascii=False)


def uid(key):
    return q(str(uuid5(NAMESPACE_URL, NAME + "/" + key)))


def coords(point):
    return " ".join(f"{value:.4f}".rstrip("0").rstrip(".") for value in point)


def shifted(a, b):
    return (a[0] + b[0], a[1] + b[1])


def group_map(edges):
    roots = {hole: hole for hole in HOLES}

    def root(hole):
        while roots[hole] != hole:
            hole = roots[hole]
        return hole

    for a, b in edges:
        roots[root(b)] = root(a)
    return {hole: root(hole) for hole in HOLES}


def library_symbol(identifier):
    library, name = identifier.split(":")
    content = (SYMBOLS / (library + ".kicad_sym")).read_text()

    def read(symbol):
        body = re.search(r'^\t\(symbol "' + re.escape(symbol) + r'"\n(.*?)^\t\)',
                         content, re.M | re.S).group(1)
        blocks = re.findall(r'^\t\t\([^\n]*(?:\n(?!\t{2}\()[^\n]*)*', body, re.M)
        return [block.rstrip() for block in blocks]

    def flattened(symbol):
        base = {}
        for block in read(symbol):
            match = re.match(r'\s*\(extends "([^"]+)"', block)
            if match:
                parent = match[1]
                base.update({key.replace(parent + "_", symbol + "_", 1):
                             value.replace('"' + parent + '_', '"' + symbol + '_')
                             for key, value in flattened(parent).items()})
            else:
                key = re.match(r'\s*\([\w_]+(?: "[^"]+")?', block)[0].strip()
                base[key] = block
        return base

    body = "\n".join(flattened(name).values())
    pins = {}
    for pin in re.finditer(r'^\t{3}\(pin [^\n]+\n(.*?)^\t{3}\)', body, re.M | re.S):
        x, y, facing = re.search(r'\(at ([^ ]+) ([^ ]+) ([^\)]+)\)', pin[1]).groups()
        number = re.search(r'\(number "([^"]+)"', pin[1])[1]
        pins[number] = (float(x), -float(y), int(facing))
    reference_at = re.search(r'\(property "Reference" [^\n]+\n\s*\(at ([^ ]+) ([^ ]+)', body)
    reference_offset = (float(reference_at[1]), -float(reference_at[2])) if reference_at else (0, -5.08)
    return f'(symbol {q(identifier)}\n{body}\n)', pins, reference_offset


def schematic():
    flags = [Part("#FLG01", "power:PWR_FLAG", "PWR_FLAG", (), ("+3V3",), (38.10, 33.02)),
             Part("#FLG02", "power:PWR_FLAG", "PWR_FLAG", (), ("GND",), (63.50, 33.02))]
    symbols = {item.symbol: library_symbol(item.symbol) for item in [*PARTS, *flags]}
    root = uid("sheet")
    content = [f'(kicad_sch (version 20260306) (generator "hp9556_generator")',
               f'(uuid {root}) (paper "A4")',
               '(title_block (title "Stage 11 ATtiny85 speaker — HP9556")'
               ' (comment 1 "Standalone 3.3 V test board | OLED supplies I2C pull-ups"))',
               "(lib_symbols", *(symbol[0] for symbol in symbols.values()), ")"]
    for part in [*PARTS, *flags]:
        ref = part.ref
        _, pins, offset = symbols[part.symbol]
        assert sorted(map(int, pins)) == list(range(1, len(part.nets) + 1)), (ref, pins)
        offset = {"J1": (3.81, -6.35), "U1": (-12.7, -17.78),
                  "D1": (0, -3.81), "C1": (5.08, -2.54), "C2": (5.08, -2.54),
                  "C3": (5.08, -2.54)}.get(ref, offset)
        ref_pos = shifted(part.at, offset)
        value_pos = shifted(ref_pos, (0, 7.62 if ref == "D1" else 1.70))
        footprint = f"{LIB}:{ref}" if part.holes else ""
        justify = " (justify left)" if offset[0] > 0 or ref == "U1" else ""
        for position, net in enumerate(part.nets, 1):
            x, y, angle = pins[str(position)]
            at = shifted(part.at, (x, y))
            if net is None:
                content.append(f'(no_connect (at {coords(at)}) (uuid {uid(ref + str(position))}))')
                continue
            dx, dy = {0: (-5.08, 0), 180: (5.08, 0), 90: (0, 5.08), 270: (0, -5.08)}[angle]
            end = shifted(at, (dx, dy))
            key = f"{ref}/{position}"
            content.append(f'(wire (pts (xy {coords(at)}) (xy {coords(end)}))'
                           f' (stroke (width 0) (type default)) (uuid {uid(key + "/wire")}))')
            alignment = "right bottom" if dx < 0 else "left bottom"
            content.append(f'(label {q(net)} (at {coords(end)} 0) (effects (font (size 1.05 1.05))'
                           f' (justify {alignment})) (uuid {uid(key + "/label")}))')
        hidden_ref = " (hide yes)" if not part.holes else ""
        content.append(f'(symbol (lib_id {q(part.symbol)}) (at {coords(part.at)} 0) (unit 1)'
                       f' (in_bom yes) (on_board yes) (dnp no) (uuid {uid(ref)})\n'
                       f' (property "Reference" {q(ref)} (at {coords(ref_pos)} 0)'
                       f' (effects (font (size 1.10 1.10)){justify}){hidden_ref})\n'
                       f' (property "Value" {q(part.value)} (at {coords(value_pos)} 0)'
                       f' (effects (font (size 1.10 1.10)){justify}))\n'
                       f' (property "Footprint" {q(footprint)} (at {coords(part.at)} 0)'
                       ' (hide yes) (effects (font (size 1.0 1.0))))\n'
                       f' (instances (project {q(NAME)} (path {q("/" + json.loads(root))}'
                       f' (reference {q(ref)}) (unit 1)))))')
    return "\n".join([*content, ")", ""])


def pcb_text(text, at, layer, size=0.9):
    mirror = " (justify mirror)" if layer == "B.Fab" else ""
    return f'(gr_text {q(text)} (at {coords(shifted(ORIGIN, at))}) (layer {q(layer)}) ' \
           f'(effects (font (size {size} {size}) (thickness 0.12)){mirror}))'


def drawing(kind, start, end, layer, *, board=False, width=0.18):
    prefix = "gr" if board else "fp"
    first = "center" if kind == "circle" else "start"
    fill = " (fill none)" if kind != "line" else ""
    return f'({prefix}_{kind} ({first} {coords(start)}) (end {coords(end)})' \
           f' (stroke (width {width}) (type solid)){fill} (layer {q(layer)}))'


def pad(number, at, net="", drill=0.95, npth=False):
    kind = "np_thru_hole" if npth else "thru_hole"
    layers = '"*.Cu" "*.Mask"' if npth else '"*.Cu" "B.Mask"'
    size = drill if npth else 1.8
    assignment = f' (net {q(net)})' if net else ""
    layer_flash = "" if npth else " (remove_unused_layers yes) (keep_end_layers no)"
    return f'(pad {q(str(number))} {kind} circle (at {coords(at)}) (size {size} {size})' \
           f' (drill {drill}) (layers {layers}){layer_flash}{assignment})'


def footprint(name, value, at, pads, graphics, *, board, extra=""):
    ref = name if board else "REF**"
    identifier = f"{LIB}:{name}" if board else name
    header = f'(at {coords(shifted(at, ORIGIN))})' if board else '(version 20260206) (generator "hp9556_generator")'
    attributes = "(attr through_hole)" if name != "HP1" else "(attr board_only exclude_from_bom exclude_from_pos_files)"
    lock = "(locked yes)" if board and name == "HP1" else ""
    association = ""
    if board and name != "HP1":
        association = f'(path {q("/" + json.loads(uid("sheet")) + "/" + json.loads(uid(name)))})'
    fields = [f'(property "Reference" {q(ref)} (at 0 0 0) (layer "F.Fab") (hide yes)'
              ' (effects (font (size 1 1) (thickness 0.12))))',
              f'(property "Value" {q(value)} (at 0 0 0) (layer "F.Fab") (hide yes)'
              ' (effects (font (size 1 1) (thickness 0.12))))']
    start = " ".join(filter(None, [f'(footprint {q(identifier)}', header, '(layer "F.Cu")',
                                   attributes, lock, association, extra]))
    return "\n".join([start, *fields, *graphics, *pads, ")"])


def body(part, anchor):
    start, end = (HOLES[hole] for hole in part.holes[:2])
    center = tuple((a + b) / 2 for a, b in zip(start, end))
    label = shifted(center, (0, -1.85))

    def local(point):
        return shifted(point, (-anchor[0], -anchor[1]))

    if part.ref == "J1":
        return [], None, None
    if part.ref == "U1":
        center = SOCKET_CENTER
        size = (10.1, 10.0)
        label = center
    elif part.ref == "Q1":
        center, size = TRANSISTOR_CENTER, (4.9, 4.2)
        label = center
    elif part.ref == "RV1":
        center, size = HOLES["O14"], (6.4, 6.4)
        label = (center[0], center[1] + 2.05)
    elif part.ref in {"R2", "R3"}:
        center, size = start, (2.5, 2.5)
        label = shifted(center, (0, -2))
    elif part.ref == "D1":
        center, size = start, (2.3, 2.3)
        label = shifted(center, (0, 1.8))
    elif part.ref == "LS1":
        center, radius = SPEAKER_CENTER, SPEAKER_RADIUS
        return [drawing("circle", local(center), (radius, 0), "F.Fab")], center, None
    elif part.ref.startswith("C"):
        size = (4.0, 2.0) if part.ref != "C3" else (5.0, 5.0)
    else:
        size = (2.4, 6.3) if start[0] == end[0] else (6.3, 2.4)
        if start[0] == end[0]:
            label = shifted(center, (2.2, 0))
    lower = shifted(center, (-size[0] / 2, -size[1] / 2))
    upper = shifted(center, (size[0] / 2, size[1] / 2))
    graphics = [drawing("rect", local(lower), local(upper), "F.Fab")]
    if part.ref == "U1":
        mark = shifted(SOCKET_CENTER, (-3.9, -4.0))
        graphics.append(drawing("circle", local(mark), local(shifted(mark, (0.35, 0))), "F.Fab"))
    if part.ref == "RV1":
        graphics.append(drawing("circle", local(center), local(shifted(center, (1.4, 0))), "F.Fab"))
    if part.ref in {"D1", "C3"}:
        label_pos = shifted(start, (0, -1.4 if part.ref == "D1" else -2.8))
        graphics.append(f'(fp_text user "{("K" if part.ref == "D1" else "+")}"'
                        f' (at {coords(local(label_pos))}) (layer "F.Fab")'
                        ' (effects (font (size 0.8 0.8) (thickness 0.12))))')
    return graphics, label, (center, size)


def pcb(netlist):
    assignments = {}
    placed = {}
    for part in PARTS:
        for number, (hole, expected) in enumerate(zip(part.holes, part.nets, strict=True), 1):
            net = netlist[part.ref, str(number)]
            assert expected is None or net == "/" + expected, (part.ref, number, net)
            # R2 and R3 deliberately share N7; every other part hole is unique.
            assert hole not in placed or {placed[hole][0], part.ref} == {"R2", "R3"}, (part.ref, hole)
            placed[hole] = (part.ref, number)
            assignments[hole] = net.replace("/", "{slash}") if expected is None else net
    for name, a, b, expected in LINKS:
        for hole in (a, b):
            assert hole not in placed, (name, hole)
            assert assignments.setdefault(hole, "/" + expected) == "/" + expected
    roots = group_map(FACTORY)
    assert len(set(roots.values())) == 74
    groups = {}
    for hole, net in assignments.items():
        assert groups.setdefault(roots[hole], net) == net, (hole, net, groups[roots[hole]])
    copper_nets = {hole: groups.get(group, "Stock_" + group) for hole, group in roots.items()}
    built = group_map([*FACTORY, *((a, b) for _, a, b, _ in LINKS)])
    by_net = defaultdict(set)
    for hole, net in copper_nets.items():
        by_net[net].add(built[hole])
    assert all(len(groups) == 1 for groups in by_net.values()), by_net

    lib = OUT / (LIB + ".pretty")
    lib.mkdir(exist_ok=True)
    items = [drawing("rect", ORIGIN, shifted(ORIGIN, (45, 65)), "Edge.Cuts", board=True, width=0.05)]
    for part in PARTS:
        at = SPEAKER_CENTER if part.ref == "LS1" else HOLES[part.holes[0]]
        graphics, label, envelope = body(part, at)
        if label:
            items.append(pcb_text(part.ref, label, "F.Fab", 1.02))
        if envelope:
            (x, y), (width, height) = envelope
            nearest = (max(abs(x - SPEAKER_CENTER[0]) - width / 2, 0),
                       max(abs(y - SPEAKER_CENTER[1]) - height / 2, 0))
            assert nearest[0] ** 2 + nearest[1] ** 2 > SPEAKER_RADIUS ** 2, part.ref
        for embedded in (False, True):
            pads = [pad(index, shifted(HOLES[hole], (-at[0], -at[1])), copper_nets[hole] if embedded else "")
                    for index, hole in enumerate(part.holes, 1)]
            fp = footprint(part.ref, part.value, at, pads, graphics, board=embedded)
            if embedded:
                items.append(fp)
            else:
                (lib / f"{part.ref}.kicad_mod").write_text(fp + "\n")

    jump_groups = defaultdict(set)
    physical_links = group_map([(a, b) for _, a, b, _ in LINKS])
    for name, a, b, _ in LINKS:
        jump_groups[physical_links[a]].update((a, b))
        start, end = HOLES[a], HOLES[b]
        items.append(drawing("line", shifted(ORIGIN, start), shifted(ORIGIN, end),
                             "User.1", board=True, width=0.28))
        middle = tuple((x + y) / 2 for x, y in zip(start, end))
        dx = 1.0 if start[0] == end[0] else 0
        items.append(pcb_text(name, shifted(middle, (dx, -0.65)), "F.Fab", 0.8))
    extra = "(jumper_pad_groups " + " ".join("(" + " ".join(map(q, sorted(group))) + ")"
                                             for group in jump_groups.values()) + ")"
    for embedded in (False, True):
        pads = [pad(hole, at, copper_nets[hole] if embedded else "")
                for hole, at in HOLES.items() if hole not in placed]
        pads += [pad("", m, drill=3.6, npth=True) for m in MOUNTS]
        model = ('(model "${KIPRJMOD}/HP9556Speaker.3dshapes/assembly.wrl"'
                 ' (offset (xyz 0 0 0)) (scale (xyz 0.3937007874 0.3937007874 0.3937007874))'
                 ' (rotate (xyz 0 0 0)))')
        fp = footprint("HP1", "HP9556 half — stock holes", (0, 0), pads, [model], board=embedded, extra=extra)
        if embedded:
            items.append(fp)
        else:
            (lib / "HP1.kicad_mod").write_text(fp + "\n")
    for a, b in FACTORY:
        assert copper_nets[a] == copper_nets[b]
        items.append(f'(segment (start {coords(shifted(ORIGIN, HOLES[a]))})'
                     f' (end {coords(shifted(ORIGIN, HOLES[b]))}) (width 0.8)'
                     f' (layer "B.Cu") (locked yes) (net {q(copper_nets[a])}))')
    for layer, x in (("F.Fab", 1.25), ("B.Fab", 43.75)):
        for column in COLUMNS:
            items.append(pcb_text(column, (HOLES[column + "1"][0], 6.9), layer))
        for row in ROWS:
            items.append(pcb_text(str(row), (x, HOLES[f"A{row}"][1]), layer))
        items.extend([pcb_text("101S-UCC END  •  ROW 1", (22.5, 3.1), layer),
                      pcb_text("SNAP EDGE", (22.5, 63.4), layer)])
    for at in HOLES.values():
        items.append(drawing("circle", shifted(ORIGIN, at), shifted(shifted(ORIGIN, at), (0.3, 0)),
                             "User.2", board=True, width=0.08))
    items.append(pcb_text("Ø30 mm speaker envelope", shifted(SPEAKER_CENTER, (0, 2.3)), "F.Fab"))
    for text, at in [("+3V3", (35.7, 15.4)), ("GND", (31.0, 16.0)),
                     ("SCL", (29.5, 13.0)), ("SDA", (29.5, 20.5)),
                     ("SPK−", (HOLES["J11"][0], HOLES["J11"][1] + 1.55)), ("SPK+", (39.01, 48.6))]:
        items.append(pcb_text(text, at, "F.Fab", 0.75))
    layers = ('(layers (0 "F.Cu" signal) (2 "B.Cu" signal) (1 "F.Mask" user) (3 "B.Mask" user)'
              ' (5 "F.SilkS" user) (7 "B.SilkS" user) (25 "Edge.Cuts" user)'
              ' (35 "F.Fab" user) (33 "B.Fab" user) (39 "User.1" user "Assembly links")'
              ' (41 "User.2" user "Hole centers"))')
    grid_origin = coords(shifted(ORIGIN, HOLES["A1"]))
    return "\n".join(['(kicad_pcb (version 20260206) (generator "hp9556_generator")',
                        '(general (thickness 1.6)) (paper "A4")', layers,
                        f'(setup (pad_to_mask_clearance 0) (grid_origin {grid_origin}))',
                        *items, ')', ''])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--model-only", action="store_true",
                        help="update the assembly model without rewriting the KiCad project")
    args = parser.parse_args()
    OUT.mkdir(exist_ok=True)
    models = OUT / (LIB + ".3dshapes")
    models.mkdir(exist_ok=True)
    (models / "assembly.wrl").write_text(assembly_model())
    if args.model_only:
        return
    schematic_path = OUT / f"{NAME}.kicad_sch"
    schematic_path.write_text(schematic())
    with TemporaryDirectory() as temporary:
        exported = Path(temporary) / "netlist.xml"
        subprocess.run(["kicad-cli", "sch", "export", "netlist", "--format", "kicadxml",
                        "-o", str(exported), str(schematic_path)], check=True)
        netlist = {(node.get("ref"), node.get("pin")): net.get("name")
                   for net in ET.parse(exported).findall("./nets/net") for node in net}
    (OUT / f"{NAME}.kicad_pcb").write_text(pcb(netlist))
    (OUT / "fp-lib-table").write_text(f'(fp_lib_table (version 7)\n'
        f'  (lib (name {q(LIB)}) (type "KiCad") (uri "${{KIPRJMOD}}/{LIB}.pretty") (options "") (descr ""))\n)\n')
    project = OUT / f"{NAME}.kicad_pro"
    if not project.exists():
        project.write_text(json.dumps({
            "meta": {"filename": project.name, "version": 1},
            "board": {"design_settings": {"defaults": {"board_outline_line_width": 0.05},
                                          "rule_severities": {"holes_co_located": "ignore"}}},
            "schematic": {"drawing": {"default_line_thickness": 6.0}},
        }, indent=2) + "\n")


if __name__ == "__main__":
    main()
