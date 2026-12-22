# PCB Fabrication and Ordering

The board's KiCad sources and fabrication files are in `hardware/kicad-smt/`.

## Design status and boundaries

The SMT schematic has **75 components, 79 real nets and 349 connected
endpoints**, excluding ERC-only power markers. The PCB includes those
75 footprints and four additional mechanical mounting-hole footprints.
The assembly BOM includes **69 JLC-assembled parts**.

The schematic and routed board pass the maintained connectivity,
ERC/DRC and generation checks. **This is not hardware qualification.**
Start assembled-board bring-up at **1 MHz** and qualify the 30 MHz run clock
separately.

## Editable sources and drawings

| Artifact | Purpose |
| --- | --- |
| [KiCad project](https://github.com/gloveboxes/Z80ROMlessSBC/blob/main/hardware/kicad-smt/z80_romless_sbc_smt.kicad_pro) | SMT design rules and project configuration |
| [Native schematic](https://github.com/gloveboxes/Z80ROMlessSBC/blob/main/hardware/kicad-smt/z80_romless_sbc_smt.kicad_sch) | Exact connections, parts and LCSC numbers |
| [Routed PCB](https://github.com/gloveboxes/Z80ROMlessSBC/blob/main/hardware/kicad-smt/z80_romless_sbc_smt.kicad_pcb) | SMT placement, copper, outline and silkscreen |
| [Schematic PDF](https://github.com/gloveboxes/Z80ROMlessSBC/blob/main/hardware/kicad-smt/exports/z80_romless_sbc_smt.pdf) | Electrical drawing |
| [PCB SVG](https://github.com/gloveboxes/Z80ROMlessSBC/blob/main/hardware/kicad-smt/exports/z80_romless_sbc_smt-pcb.svg) / [PDF](https://github.com/gloveboxes/Z80ROMlessSBC/blob/main/hardware/kicad-smt/exports/z80_romless_sbc_smt-pcb.pdf) | Layer and assembly drawings |
| [ERC report](https://github.com/gloveboxes/Z80ROMlessSBC/blob/main/hardware/kicad-smt/reports/z80_romless_sbc_smt-erc.json) / [DRC report](https://github.com/gloveboxes/Z80ROMlessSBC/blob/main/hardware/kicad-smt/reports/z80_romless_sbc_smt-drc.json) | Generated electrical and layout checks |

## Source ownership and regeneration

`scripts/build-kicad-smt-schematic.py` owns the schematic, symbols, exact
pin/net assignments, component details and manifest.
`scripts/build-kicad-smt-pcb.py` owns the SMT placement, geometry, rules,
keepouts, models and board checks. `scripts/export-jlc-assembly.py`
generates the JLC BOM and component placement list (CPL).

The accepted route is
`hardware/kicad-smt/reports/z80_romless_sbc_smt.ses`; its normalized
unrouted input is `z80_romless_sbc_smt.dsn` in the same directory.
Use only files generated from this SMT project.

With the project saved and closed in KiCad, run from the repository root:

```sh
PYTHON=.venv-kicad/bin/python npm run kicad:smt
```

Follow the [SMT project build instructions](https://github.com/gloveboxes/Z80ROMlessSBC/blob/main/hardware/kicad-smt/README.md)
for prerequisites. The pipeline checks ERC, manifest parity, PCB/DSN
reproduction, zone-refilled DRC, route budgets, solder-mask/silkscreen
clearances and JLC BOM/CPL consistency before publishing the outputs.
The pipeline uses only sources in `hardware/kicad-smt/`.

## Fabrication and assembly files

All files in this table belong to **the SMT design**.

| File | Use |
| --- | --- |
| [Gerber/drill ZIP](https://github.com/gloveboxes/Z80ROMlessSBC/blob/main/hardware/kicad-smt/fabrication/z80_romless_sbc_smt-gerbers.zip) | Upload for the PCB order |
| [JLC assembly BOM](https://github.com/gloveboxes/Z80ROMlessSBC/blob/main/hardware/kicad-smt/fabrication/assembly/z80_romless_sbc_smt-jlc-bom.csv) | Upload as the PCBA BOM |
| [JLC CPL](https://github.com/gloveboxes/Z80ROMlessSBC/blob/main/hardware/kicad-smt/fabrication/assembly/z80_romless_sbc_smt-jlc-cpl.csv) | Upload as the PCBA component placement file |
| [Full BOM](https://github.com/gloveboxes/Z80ROMlessSBC/blob/main/hardware/kicad-smt/fabrication/z80_romless_sbc_smt-bom.csv) | Purchase/assembly reference including hand-soldered parts; not the JLC upload BOM |
| [KiCad positions](https://github.com/gloveboxes/Z80ROMlessSBC/blob/main/hardware/kicad-smt/fabrication/z80_romless_sbc_smt-positions.csv) | Complete placement reference; use the corrected JLC CPL for PCBA |
| [IPC-D-356 netlist](https://github.com/gloveboxes/Z80ROMlessSBC/blob/main/hardware/kicad-smt/fabrication/z80_romless_sbc_smt.ipc) | Electrical manufacturing-test netlist |

The ZIP contains four copper layers, front paste, both solder masks and
silkscreens, the outline/antenna window, job file and separate drill files
with explicit plated and non-plated classifications.

## JLCPCB order settings

- **PCB:** FR-4, four layers, 1.6 mm, **108.8 x 60 mm** overall.
- **Layer order:** front, GND, +5V, back; 1 oz outer and 0.5 oz inner copper.
- **Finish:** LeadFree HASL, green solder mask and white silkscreen.
- **Cutout:** enclosed Pico antenna window, with the top FR-4 bridge retained.
- **PCBA:** Economic, top side only. Every assembled part, including the
  [RV1 trimmer](https://github.com/gloveboxes/Z80ROMlessSBC/blob/main/hardware/kicad-smt/README.md#jlcpcb-order-settings),
  is rated for its fixed 255 ± 5 °C reflow.
- Upload the matching SMT ZIP, JLC BOM and JLC CPL, then review every
  component's [rotation and polarity](smt-design-considerations.md#assembly-preview-and-mechanical-checks).
- Check current stock for the factory-assembled parts in the quote.

The five-board bare-PCB batch and the PCBA assembly quantity are separate;
check both in the quote, including assembly and component-loading charges.
