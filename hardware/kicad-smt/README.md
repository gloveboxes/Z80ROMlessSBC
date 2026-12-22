# Partial-SMT PCB (JLCPCB assembly variant)

This is the four-layer, 108.8 × 60 mm partial-SMT board. JLCPCB assembles
69 top-side SMT parts. Six parts are hand-soldered.

| Ref | Part | Assembly |
| --- | --- | --- |
| A1 | Raspberry Pi Pico 2 W | Hand-soldered on two 1×20 male headers, 2.54 mm pitch |
| U1 | Z84C0020PEC, DIP-40 | Hand-soldered |
| A2 | 0.91 in SSD1315 OLED on a 1×4 2.54 mm female header, 5.0 mm body | Hand-soldered |
| J2 | Left-edge 3.3 V I²C header, 1×4 | Hand-soldered |
| U11 | ATtiny85-20PU, DIP-8 | Program with the Stage 11 firmware before hand-soldering |
| LS1 | GSPK1508P-8R1W 8 Ω speaker, 15 mm diameter | Hand-soldered on 10 mm centres, 1.20 mm plated holes |

The JLCPCB assembly uses these parts.

- SOIC logic and SOP-32 SRAM.
- 0603 resistors and capacitors, with an 0805 speaker bypass capacitor and a 2512 current-limit resistor.
- SS14 diodes, MMBT3904 speaker driver and Bourns PVG3A102C01R00 trimmer.
- Two SMT electrolytic capacitors.
- Power-only USB-C receptacle with 5.1 kΩ CC pull-downs.

C9 provides local +5 V bulk capacitance (22 µF, 35 V, LCSC C150379).
C11 provides supply-entry bulk capacitance (100 µF, 16 V, LCSC C346929).

## Speaker assembly

LS1 and its driver sit to the left of the Pico. U11 uses the OLED's 3.3 V
I²C bus at `0x42`, with GP22/SDA and GP26/SCL. Keep the OLED installed to
provide the bus pull-ups. RV1 attenuates the PB1 drive to Q1. R46 limits
speaker current in Q1's emitter path, and D2 clamps flyback with its
cathode on +3.3 V.

J2 is accessible from the left edge beside U11. Pins read **SDA, SCL, 3V3, GND**
from top to bottom. The 3V3 pin is a Pico supply output; use only 3.3 V
I²C peripherals.

Program U11 with the [Stage 11 ISP procedure](../../src/stage11_extension_board/flash_ATTiny85/README.md)
before fitting it. Match LS1's positive lead to the `+` mark. The measured
speaker pin spacing is 10 mm. The footprint provides 1.20 mm plated holes
for the 0.90 mm leads in the [1508 mechanical drawing](https://atta.szlcsc.com/upload/public/pdf/source/20250325/5389AAAD1C093A023784495379AA272B.pdf#page=7).
Turn RV1 fully counterclockwise for minimum volume, then adjust it while
playing a tone.

## Sources

- `scripts/build-kicad-smt-schematic.py` generates the schematic, symbols and
  `reports/net_manifest.json`. Each component declares its assembly method,
  `jlc` or `hand`. JLC parts must carry an LCSC number.
- `scripts/build-kicad-smt-pcb.py` generates placement, rules, keepouts,
  labels and 3D models. `reports/z80_romless_sbc_smt.ses` holds the accepted
  Freerouting result.
- `scripts/export-jlc-assembly.py` writes the JLCPCB BOM and CPL from the
  manifest and the routed board.

## Build and validate

Save and close the project in KiCad, then run from the repository root:

```sh
PYTHON=.venv-kicad/bin/python npm run kicad:smt
```

The pipeline publishes `exports/`, `fabrication/` and `reports/` only after all
of these pass:

- ERC and netlist/manifest parity.
- Shared breadboard wiring checks against the SMT manifest.
- PCB/DSN reproduction and zone-refilled DRC.
- Route-length budgets.
- The Gerber silk-to-mask audit (≥ 0.18 mm, target 0.20 mm).
- Every track ≥ 0.155 mm from any solder-mask opening it does not connect
  to. JLCDFM rates more than 0.15 mm as good.
- The JLC BOM/CPL consistency check.

Generated outputs remain within this SMT project.

### JLCDFM design rules

- Solder-mask openings are 0.05 mm per side larger than the copper. J1's
  0.5 mm-pitch pads use 0.04 mm. JLCDFM flags 1:1 (zero-expansion) openings.
- J1's signal pads are trimmed 0.05 mm narrower than the stock footprint.
  This widens their copper gaps to 0.25 mm and leaves mask bridges of
  0.17 mm. JLCDFM rates bridges of 0.15 mm or more as good; the generator
  enforces 0.16 mm or a merged opening.
- After the routing session is imported, the generator straightens
  Freerouting's 45° pad exits. A run then cannot skim its own pad's mask
  opening.
- JLCDFM measures vias against rectangular pads as if the corners were
  square. A via sitting diagonally off a rounded SOIC corner therefore
  reports about 0.05 mm closer than it is. After import, the generator
  nudges each such via (and its track ends) until it is ≥ 0.16 mm from
  every square-cornered mask opening.
- A1 uses KiCad's `RaspberryPi_Pico_Common_THT` footprint with 40 plated
  1.0 mm holes in two rows 17.78 mm apart. Its library antenna keepout and
  USB cable envelope align with the antenna window and bottom board edge.
  Front silkscreen marks the module outline, its `USB` end and a pin-1 dot.
  A1's GND pads keep the planes' thermal reliefs for hand soldering; other
  GND/+5V pads connect solidly.
- J1's stacked USB-C pad pairs (A1/B12, A4/B9, A9/B4, A12/B1) keep both
  copper pads but emit one mask and paste opening each.
- SMT pads sit at least 3.07 mm from other parts' through-hole pads,
  including A1. JLCDFM rates more than 3.05 mm as good. J1's shell legs
  and signal pads are part of the same footprint.
- J1's plated shell slots are widened to 0.85 mm (1.9 mm and 1.75 mm long)
  with a 0.2 mm annular ring. Each slot is moved 0.125 mm outward so its
  inner edge stays at the stock position. JLCDFM rates slots wider than
  0.81 mm as good; the generator enforces 0.82 mm and at least 2:1.
  Dry-fit the purchased C393939 before ordering.

## Fabrication package

| File | Upload to |
| --- | --- |
| `fabrication/z80_romless_sbc_smt-gerbers.zip` | PCB order (Gerbers + PTH/NPTH drills) |
| `fabrication/assembly/z80_romless_sbc_smt-jlc-bom.csv` | PCBA "BOM file" |
| `fabrication/assembly/z80_romless_sbc_smt-jlc-cpl.csv` | PCBA "CPL file" |

The ZIP contains:

- Front, GND plane, +5 V plane and back copper.
- Front paste, used for the assembly stencil.
- Both solder masks and both silkscreens.
- The outline, including the enclosed Pico antenna window.
- The job file.
- Separate millimetre Excellon files at the ZIP root. `Drill_PTH_Through.DRL`
  declares `TYPE=PLATED` and `Drill_NPTH_Through.DRL` declares
  `TYPE=NON_PLATED`.

`Drill_NPTH_Through.DRL` contains two 0.65 mm USB-C locator holes and four
2.70 mm mounting holes. JLCDFM's web viewer can list this file under plated
drill layers and flag each hole on both copper faces as `Pth without pad`.
Use the [NPTH drill map](fabrication/drill/z80_romless_sbc_smt-NPTH-drl_map.pdf)
to match those findings and confirm all six holes are non-plated in JLCPCB's
production data before approving it.

The full BOM (`z80_romless_sbc_smt-bom.csv`, including hand-soldered parts),
the KiCad position file, IPC-D-356 netlist, drill maps and report sit next to
the ZIP; they are not uploaded.

## JLCPCB order settings

PCB:

- FR-4, **4 layers**, 1.6 mm, 108.8 × 60 mm overall.
- Layer order: front, GND, +5 V, back.
- 1 oz outer and 0.5 oz inner copper.
- LeadFree HASL, green mask and white silk.
- The antenna window is an enclosed through-cutout, not a slot to the edge.
  A 4 mm FR-4 bridge keeps the top edge continuous.
- The smallest drill is the 0.4 mm via; the USB-C shell uses four 0.85 mm
  plated slots.

PCBA:

- **Top side only**.
- Use Economic PCBA (fixed 255 ± 5 °C reflow). RV1 is a Bourns PVG3A, built
  to the Murata PVG3 specification: 260 °C peak and at most 40 s above
  230 °C. The current Bourns datasheet states only "reflow". Its stock at
  JLC is low (C5791694, Extended part), so check it in the quote.
- Upload the JLC BOM and CPL listed above. Source the six hand-soldered
  parts separately, including the Pico 2 W and its two pin headers.

## Before ordering

- **Check every part's rotation in JLCPCB's placement preview.** The CPL
  applies the community kicad-jlcpcb-tools correction table:
  - SOIC/SOP: +270°.
  - `CP_Elec`: 0°. The community +180° rule reversed C150379/C346929 in
    JLC's preview.
  - HRO-pattern USB-C: 0°, placed at its copper pad centre (1.5 mm inboard
    of the KiCad origin). The community +180° rule turned C393939's mouth
    inward in JLC's preview.
  - SMA, chip passives and RV1 C5791694: 0°.
  - Q1 C20526: +180°, based on the vendor land pattern.

  Specifically confirm:
  - Pin 1 on U2, U3, U4, U7, U9 and U10.
  - The `+` leads on C9 and C11.
  - The cathode bands on D1 toward Pico VSYS and D2 toward +3.3 V.
  - Q1 pin 1 and RV1 wiper terminal 2.
  - The USB-C mouth on J1, which faces the board edge.
- Dry-fit the Pico 2 W and headers with its micro-USB connector facing the
  bottom edge and its antenna over the enclosed window, matching the
  silkscreen `USB` label and pin-1 dot.
- Confirm stock for U2 (IS62C1024AL-35QLI, C397875, Extended and low stock)
  and the other Extended parts at order time.
- Confirm JLCPCB quotes J1's shell legs as part of the SMT assembly.
- Dry-fit the purchased OLED header. It must accept the module's square pins
  and fit the 1.0 mm holes.
- Physical bring-up starts at 1 MHz. Fabrication acceptance is not 20 MHz
  timing qualification.
