---
name: kicad-pcb
description: 'Use for KiCad schematic/PCB/project files, footprints and placement, four-layer routing, Pico USB/antenna geometry, pcbnew, DSN/SES/Freerouting, ERC/DRC, trace-length analysis and fabrication validation.'
argument-hint: "Describe the KiCad schematic, PCB, routing, fabrication, or validation task"
user-invocable: true
---

# Z80 ROMless SBC SMT PCB

For nets, parts, pins, voltage, power or timing changes, also use
[firmware/hardware engineering](../z80-romless-sbc/SKILL.md) and its architecture
gates. Commands run from the repository root.

## Current PCB Sources

| Owner | Source |
| --- | --- |
| Connectivity, parts and net manifest | `scripts/build-kicad-smt-schematic.py` |
| Placement, rules, models and board checks | `scripts/build-kicad-smt-pcb.py` |
| Routed board and accepted routing session | `hardware/kicad-smt/z80_romless_sbc_smt.kicad_pcb` / `hardware/kicad-smt/reports/z80_romless_sbc_smt.ses` |
| Transactional validation and exports | `scripts/build-kicad-smt.sh` |
| Design guide | `hardware/kicad-smt/README.md` |

## Workflow

1. Read the [SMT project guide](../../../hardware/kicad-smt/README.md) before
   changing connectivity, placement, routing or fabrication outputs.
2. Change maintained generators, not generated connectivity or copper.
   Preserve the accepted routing session and require the project checks to pass.
3. Run `PYTHON=.venv-kicad/bin/python npm run kicad:smt`; require successful
   ERC, manifest checks, DRC, route budgets, assembly checks and fabrication
   generation. Never suppress a DRC warning just to finish a route.
4. For PCB site-documentation changes, follow [MkDocs documentation](../mkdocs-docs/SKILL.md). For manufacturer files,
   DFM, BOM/CPL or order review, use [JLCPCB manufacturing](../jlcpcb-gerbers/SKILL.md).
5. Report local checks separately from physical qualification; bring-up starts
   at 1 MHz, and a component rating is not a board qualification.
