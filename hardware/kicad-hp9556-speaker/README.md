# HP9556 speaker board

Open [hp9556_speaker.kicad_pro](hp9556_speaker.kicad_pro) in KiCad 10. The [PCB](hp9556_speaker.kicad_pcb) models a stock 45 × 65 mm HP9556 half on a 2.54 mm grid, with the ATtiny85 centered near the top and the driver below and to its right. The 30 mm speaker envelope is centered at the bottom and overhangs the snap edge by 7.5 mm. Dry-fit and secure the actual speaker frame without touching the diaphragm or shorting copper. The board outline is nominal, and the hole diameters and mounting-hole positions are estimated from the product photo. [Jaycar HP9556](https://www.jaycar.com.au/ultra-mini-experimenters-board/p/HP9556)

Use the half with the snap edge beside the COREVA logo. Keep the 101S-UCC end up. The columns run **A–P** on the component side and **P–A** when viewed from the copper side. Row 1 is the continuous +3.3 V bus. The ground bus runs across B–O on row 20.

In PCB Editor, select the 2.54 mm grid. The grid origin is at A1. View `F.Fab`, `User.1` and `User.2` together from the top for component outlines, jumper connections and hole centers. The straight `User.1` lines indicate connections, not the physical wire paths. View `B.Cu` from below to inspect the factory copper. The factory copper is used without cuts.

Open the **3D Viewer** in PCB Editor or see the [3D assembly view](hp9556-speaker-3d.png). It shows approximate component bodies and raised, color-coded jumpers. Use the hole coordinates for assembly and dry-fit the speaker, socket and leads before soldering. The volume pot mounts off the board, alongside the Pico and OLED connections.

KiCad's jumper-pad groups assume that every listed jumper is installed: a clean DRC does not establish that the real wires are present or that they fit. [KiCad jumper pads](https://docs.kicad.org/10.0/en/pcbnew/pcbnew.html#jumper-pads)

## Component placement

| Part | Holes |
| --- | --- |
| U1 · ATtiny85 DIP-8 socket | Pins 1–4 in `G2`, `G3`, `G4`, `G5`; pins 5–8 in `J5`, `J4`, `J3`, `J2`. Notch toward row 1. |
| R1 · 10 kΩ RESET pull-up | `A2` to `F2`. Lay the body flat between the holes along row 2. |
| R2 · 220 Ω base resistor | `O5` to `N7`. Stand the body at `O5`. |
| R3 · 10 kΩ base pull-down | Base end `N7`, ground end `L8`. Stand the body at `N7` and put its lead in the same hole as R2's lead. Sleeve the ground lead; it passes close to C2 at `M6`/`L6`. |
| R4 · 47 Ω, 0.5 W (yellow-violet-black) series resistor | `A10` to `F10`. Lay the body flat along row 10. |
| Q1 · 2N3904 | The black three-legged transistor below and right of U1. Emitter `L9`, base `N9`, collector `N10`. Form and insulate its leads to suit the offset holes. See the [Q1 location and pin diagram](q1-transistor.svg). |
| D1 · UF4004 (DO-41) | Banded cathode `P11`, anode `O11`. Stand the body at `P11` with the band toward the board. Sleeve the formed anode lead. [Vishay UF4004 datasheet](https://www.vishay.com/docs/88755/uf4001.pdf) |
| C1 · 100 nF socket bypass | `I6` to `H6` |
| C2 · 100 nF driver bypass | `M6` to `L6` |
| C3 · 10 µF driver reservoir | Positive `M13`, negative `L13`. Use a compact radial body up to 5 mm diameter. |
| RV1 · 100 Ω linear wirewound pot, at least 1 W | Mount off-board and use short insulated wires. Input track end `N13`, wiper `O14`, other track end `N15`. Use a pot rated for at least 81 mA through both wiper and track in series operation. |
| LS1 · 8 Ω, 0.25 W speaker | Positive `O16`, negative `J11`. Mount at the lower edge within the 30 mm envelope; the frame overhangs the board. |
| J1 · Wires to Pico and OLED | `M3` to 3.3 V, `L3` to GND, `K5` to SDA and `K3` to SCL. Branch each lead to the Pico and OLED. |

See the [test guide](../../src/stage11_extension_board/test_ATTiny85/README.md#wiring-and-power) for Pico header pins and power. The [schematic](hp9556_speaker.kicad_sch) shows the electrical connections.

For the [onsemi 2N3904](https://www.onsemi.com/pdf/datasheet/2n3904-d.pdf), the marked flat face points toward row 20; viewed facing that side, the leads are emitter, base, collector from left to right. The 3D lead bends are illustrative. Verify the manufacturer and pinout of the actual transistor before fitting it.

## Wiring by component

Every lead, the net it carries and how that net reaches the other parts. "Pair" is the stock two-hole copper pair on the same row (`B–C`, `F–G`, `J–K`, `N–O`); a strip is a stock column (+3.3 V: `A`, `E`, `I`, `M`, `P`; GND: `D`, `H`, `L`). Links are listed in the [jumper table](#top-side-jumpers).

| Part | Lead | Hole | Net | Reaches |
| --- | --- | --- | --- | --- |
| U1 | Pin 1 RESET | `G2` | RESET | Pair `F2`: R1 |
| U1 | Pin 2 | `G3` | Unused | Leave `F3` empty |
| U1 | Pin 3 | `G4` | Unused | Leave `F4` empty |
| U1 | Pin 4 GND | `G5` | GND | Pair `F5`, W1 to `D5` (GND strip) |
| U1 | Pin 5 SDA | `J5` | SDA | Pair `K5`: J1 SDA |
| U1 | Pin 6 PWM | `J4` | PWM | Pair `K4`, W0 to `N5`, pair `O5`: R2 |
| U1 | Pin 7 SCL | `J3` | SCL | Pair `K3`: J1 SCL |
| U1 | Pin 8 +3.3 V | `J2` | +3V3 | Pair `K2`, W2 to `M2` (+3.3 V strip) |
| J1 | 3.3 V | `M3` | +3V3 | `M` strip: W2, C2, C3 |
| J1 | GND | `L3` | GND | `L` strip: R3, Q1, C2, C3 |
| J1 | SDA | `K5` | SDA | Pair `J5`: U1 pin 5 |
| J1 | SCL | `K3` | SCL | Pair `J3`: U1 pin 7 |
| R1 | Pull-up end | `A2` | +3V3 | `A` strip: R4 |
| R1 | RESET end | `F2` | RESET | Pair `G2`: U1 pin 1 |
| R2 | Input end | `O5` | PWM | Pair `N5`, W0 to `K4`, pair `J4`: U1 pin 6 |
| R2 | Base end | `N7` | BASE | Shared hole with R3; pair `O7`, W3 to `O9`, pair `N9`: Q1 base |
| R3 | Base end | `N7` | BASE | Shared hole with R2 |
| R3 | Ground end | `L8` | GND | `L` strip |
| R4 | Supply end | `A10` | +3V3 | `A` strip |
| R4 | Output end | `F10` | TRIM_IN | Pair `G10`, W5a to `J10`, pair `K10`, W5b to `N12`, pair `O12`, W5c to `O13`, pair `N13`: RV1 input |
| Q1 | Emitter | `L9` | GND | `L` strip |
| Q1 | Base | `N9` | BASE | Pair `O9`, W3 to `O7`, pair `N7`: R2 and R3 |
| Q1 | Collector | `N10` | COLLECTOR | Pair `O10`, W6 to `N11`, pair `O11`: D1 anode; B2 to `K11`, pair `J11`: LS1 negative |
| D1 | Cathode | `P11` | +3V3 | `P` strip |
| D1 | Anode | `O11` | COLLECTOR | Pair `N11`: W6 and B2 |
| C1 | Positive | `I6` | +3V3 | `I` strip |
| C1 | Negative | `H6` | GND | `H` strip |
| C2 | Positive | `M6` | +3V3 | `M` strip |
| C2 | Negative | `L6` | GND | `L` strip |
| C3 | Positive | `M13` | +3V3 | `M` strip |
| C3 | Negative | `L13` | GND | `L` strip |
| RV1 | Input track end | `N13` | TRIM_IN | Pair `O13`, W5c to `O12`, pair `N12`, W5b, W5a, to R4 |
| RV1 | Wiper | `O14` | SPK_POS | Pair `N14`, B3 to `O15`, pair `N15`: RV1 other track end |
| RV1 | Other track end | `N15` | SPK_POS | Pair `O15`: B3 and B4; B4 to `N16`, pair `O16`: LS1 positive |
| LS1 | Positive | `O16` | SPK_POS | Pair `N16`, B4 to `O15`, pair `N15`: RV1 other track end and, via B3, the wiper |
| LS1 | Negative | `J11` | COLLECTOR | Pair `K11`, B2 to `N11`: Q1 collector and D1 anode |

## Top-side jumpers

All W and B links are insulated wires on the component side. Solder their ends to the underside pads. W2 crosses the grounded `L2` hole, W0 passes over ground column `L` and the +3.3 V column `M`, and W5a crosses ground at `H10` and +3.3 V at `I10`. Keep their insulation intact over those holes. Route W5b above B2 where they cross near `M11`, with insulation and clearance between them. Sleeve the long formed leads of the upright resistors and diode, and keep them clear of other nets. Install W5c, B3 and B4 before connecting the volume pot. Route crossing wires at different heights and insulate all exposed conductor.

The base net has three stock copper pairs but only one free hole in each, so R2 and R3 share `N7` (two component leads) and one wire, W3, joins `O7` to `O9`. `N11` and `O15` each join two jumpers; if two leads do not fit their hole, make an insulated splice above the board with one short lead through the hole. Do not bridge pads on the underside. Dry-fit all wires and components before soldering; the 3D wire paths are illustrative.

| Link | Pads | Function |
| --- | --- | --- |
| W0 | `K4` to `N5` | PWM to the 220 Ω base resistor's factory copper pair |
| W1 | `F5` to `D5` | Socket GND |
| W2 | `K2` to `M2` | Socket 3.3 V |
| W3 | `O7` to `O9` | Base resistor and pull-down to Q1 base |
| W5a | `G10` to `J10` | Series resistor to the row 10 factory pair |
| W5b | `K10` to `N12` | Row 10 pair to the row 12 factory pair |
| W5c | `O12` to `O13` | Row 12 pair to RV1 |
| W6 | `O10` to `N11` | Q1 collector to the diode and speaker junction |
| B2 | `N11` to `K11` | Collector to the speaker negative at `J11` (`K11` and `J11` are one factory pair) |
| B3 | `N14` to `O15` | Tie the spare RV1 track end to its wiper |
| B4 | `O15` to `N16` | Trimmed output to the speaker positive lead |

With power disconnected, first verify the stock copper pattern on your half. Check continuity from `A1` to `I6`, `D20` to `H6`, `J10` to `K10` and `N12` to `O12`, and isolation from `A1` to `D20`, `B6` to `B7`, `J10` to `J11` and `N12` to `N13`. Identify the volume pot wiper with a meter. After soldering, confirm that socket pin 4 (`G5`) goes to GND and pin 8 (`J2`) goes to 3.3 V. With the ATtiny85 removed, measure about 220 Ω between pin 6 (`J4`) and the transistor base (`N9`). With the speaker disconnected, measure from `M3` to `O16` while turning RV1. Expect 47 Ω to 147 Ω nominal. Start at the high-resistance end. Check the rails for shorts before connecting USB, then follow the [speaker driver bench checks](../../src/stage11_extension_board/test_ATTiny85/README.md#current-limited-dynamic-speaker-driver).

Regenerate the KiCad files and 3D model from the repository root with `python3 scripts/build-hp9556-speaker-kicad.py`. Use `--model-only` to update the 3D model without rewriting the board. Set `KICAD_SYMBOL_DIR` to the KiCad 10 symbols directory if it differs from the macOS application path. Regenerate the image with `kicad-cli pcb render --output hardware/kicad-hp9556-speaker/hp9556-speaker-3d.png --width 1800 --height 1400 --rotate '35,0,20' --zoom 0.8 --background opaque hardware/kicad-hp9556-speaker/hp9556_speaker.kicad_pcb`.
