# Partial-SMT PCB Inventory and Assembly

These parts are for `hardware/kicad-smt/`, not the
[DIP / through-hole inventory](inventory.md). The
[full SMT BOM](https://github.com/gloveboxes/Z80ROMlessSBC/blob/main/hardware/kicad-smt/fabrication/z80_romless_sbc_smt-bom.csv)
owns fitted references, values and footprints. The
[JLC assembly BOM](https://github.com/gloveboxes/Z80ROMlessSBC/blob/main/hardware/kicad-smt/fabrication/assembly/z80_romless_sbc_smt-jlc-bom.csv)
contains only factory-assembled parts.

## JLC-assembled semiconductors and power connector

| Ref | Exact part | Package / mounting | LCSC |
| --- | --- | --- | --- |
| U2 | IS62C1024AL-35QLI | SOP-32, 450 mil, 1.27 mm pitch; 128K x 8, 35 ns | C397875 |
| U3 | SN74AHCT32DR | SOIC-14, 3.9 mm body | C7490 |
| U4 | SN74AHCT244DWR | Wide SOIC-20, 7.5 mm body | C2675568 |
| U7 | SN74LVC244ADWR | Wide SOIC-20, 7.5 mm body | C507250 |
| U9 | SN74AHCT245DWR | Wide SOIC-20, 7.5 mm body | C94773 |
| U10 | SN74LVC245ADWR | Wide SOIC-20, 7.5 mm body | C571201 |
| D1 | SS14 | SMA Schottky; cathode toward Pico VSYS | C2480 |
| D2 | SS14 | SMA speaker flyback diode, cathode to +3.3 V | C2480 |
| Q1 | MMBT3904 | SOT-23, pins 1 base, 2 emitter, 3 collector | C20526 |
| J1 | TYPE-C 16PIN power receptacle | HRO-pattern USB-C footprint; power only | C393939 |

Do not substitute HCT, AHCT or LVC families, narrow SOIC packages, or the
TSOP SRAM variant. Verify stock and the exact part against the uploaded
BOM.

## Resistors

| References | Qty | Value / package | LCSC |
| --- | ---: | --- | --- |
| R1-R40 | 40 | 10k, 1%, 0603 | C25804 |
| R41, R42 | 2 | 5.1k, 1%, 0603 | C23186 |
| R43, R45 | 2 | 10k, 1%, 0603, ATtiny reset pull-up and speaker base pull-down | C25804 |
| R44 | 1 | 220 Ω, 1%, 0603, speaker base drive | C23345 |
| R46 | 1 | RTT25470JTE, 47 Ω, 5%, 1 W, 2512, speaker current limit | C105119 |
| RV1 | 1 | Bourns PVG3A102C01R00, 1 kΩ, 0.25 W, sealed, top adjust, 260 °C reflow | C5791694 |

The 40 startup/bus pulls have the same electrical roles as the breadboard
and DIP board, but use individual SMT resistors rather than bussed arrays:

| References | Role | Pull rail |
| --- | --- | --- |
| R1-R16 | A0-A15 address pull-ups | +5V |
| R17-R24 | Pico D0-D7 pull-downs | GND |
| R25-R32 | BUSREQ#, BUSACK#, MREQ#, IORQ#, RD#, WR#, INT#, NMI# pull-ups | +5V |
| R33-R36 | GP4/GP5/GP6/GP7 startup pull-ups | +3V3 |
| R37-R40 | GP2/GP3/GP9/GP8 startup pull-downs | GND |
| R41, R42 | Separate USB-C CC1/CC2 sink pull-downs | GND |

SMT references R17-R24 are data pulls, **not** the breadboard's R17-R24
startup resistors. Match by signal and rail, not by resistor reference.
The CC resistors are additional to the 40 bus/startup pulls.

## Capacitors

| References | Fitted qty | Value / rating | Package | LCSC |
| --- | ---: | --- | --- | --- |
| C1-C7 | 7 | 100 nF, 50 V, X7R | 0603 | C14663 |
| C9 | 1 | 22 uF, 35 V | SMT electrolytic, 6.3 x 5.4 mm footprint | C150379 |
| C11 | 1 | 100 uF, 16 V | SMT electrolytic, 6.3 x 5.4 mm footprint | C346929 |
| C12, C13 | 2 | 100 nF, 50 V, X7R | 0603 | C14663 |
| C14 | 1 | 10 µF, 25 V, X5R | 0805 | C15850 |

C1-C4/C6 bypass the +5V devices; C5/C7 bypass the +3V3 LVC devices.
C9 provides local +5V bulk capacitance and C11 provides bulk capacitance at
the supply entry. On both capacitors, positive pad 1 is +5V and negative
pad 2 is GND.

## Hand-fitted parts

| Ref | Part to fit after PCBA | Requirement |
| --- | --- | --- |
| A1 | Raspberry Pi Pico 2 W and two straight 1x20 male headers | 2.54 mm pin pitch, 17.78 mm row spacing, 1.0 mm plated holes |
| U1 | Z84C0020PEC Z80 | DIP-40, 15.24 mm pin-row spacing; hand-soldered directly to this board |
| A2 | 0.91-inch SSD1315 128x32 OLED and female socket | 38 x 12 mm module; 1x4, 2.54 mm socket, 5.0 mm body; 3.3 V |
| J2 | Left-edge 3.3 V I²C header | 1x4, 2.54 mm; top to bottom: GP22/SDA, GP26/SCL, 3.3 V output, GND |
| U11 | ATtiny85-20PU | DIP-8, 7.62 mm row spacing. Program with the Stage 11 firmware before fitting. |
| LS1 | GSPK1508P-8R1W, 8 Ω, 0.5 W rated (1 W max) | 15 mm round body, 10 mm pin pitch, 1.20 mm plated holes. Match the positive lead to the `+` mark. |

Solder the headers to the Pico 2 W and then to the carrier PCB. Face the
micro-USB port toward the bottom edge and position the antenna over the cutout.
The silkscreen module outline, `USB` label and pin-1 dot beside the square
pad show this orientation. Fitted the other way round, +5 V reaches a Pico GPIO.
The Pico GND pins connect to the GND plane through thermal spokes.

The OLED socket order is **GND, VCC, SCK/SCL, SDA**, bottom-to-top viewed
from above. Verify socket-tail fit in the 1.0 mm holes and the module's
clearance above the low-profile SMT parts. Do not assume the layout
reserves space for a Z80 socket; qualify any change to the specified
direct-solder assembly separately.

## Mechanical hardware and equipment

- One four-layer, 1.6 mm FR-4 PCB, **108.8 x 60 mm** overall, with its enclosed
  antenna cutout.
- Four M2.5 standoffs for the 2.7 mm NPTH holes, spaced **102.4 x 53.6 mm**.
- An insulating OLED support if required by the purchased socket/module.
- A regulated, preferably current-limited +5V source and the shared
  [bench instruments](../hardware/index.md).

Power the board through J1 before connecting Pico USB. Disconnect Pico USB
before removing J1 power. See [power and startup safety](smt-design-considerations.md#power-and-startup-safety).
