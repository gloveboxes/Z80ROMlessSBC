# Partial-SMT PCB Design Considerations

These constraints apply to the **108.8 x 60 mm** board in
`hardware/kicad-smt/`. Do not apply the
[DIP layout's](design-considerations.md) package, socket or mounting
dimensions to it. Both boards implement the same assisted-loader circuit,
but require separate physical qualification.

## Replacement SRAM and voltage domains

U2 is **IS62C1024AL-35QLI**, a 128K x 8, 35 ns SRAM in a 450-mil
SOP-32 package. The [ISSI datasheet](https://github.com/gloveboxes/Z80ROMlessSBC/blob/main/datasheets/IS62C1024AL.pdf)
covers the exact QLI part. Its SOP pin assignment matches the
AS6C1008-55PCN DIP SRAM used on the other board:

| SRAM pin | Connection |
| --- | --- |
| 1, NC | Unconnected |
| 2, A16 | U4.3, buffered bank select from Pico GP8 through U4.17 |
| 16, GND | Common GND |
| 22, CE1# | U4.12, buffered Z80 MREQ# |
| 24, OE# | U3.3, buffered RD# OR buffered boot-read-disable |
| 29, WE# | U4.9, buffered Z80 WR# |
| 30, CE2 | +5V, permanently HIGH |
| 32, VDD | +5V |

The ISSI supply range is **4.5-5.5 V**. Its TTL-compatible inputs specify
HIGH at 2.2 V minimum and LOW at 0.8 V maximum; the Alliance SRAM uses
a 0.7 x VCC HIGH threshold. Existing AHCT buffering on A16 and memory
controls is retained. Do not connect Pico GPIOs directly to the 5V buses.

The 35 ns SRAM has different access, output-enable and hold times from
the 55 ns part. In particular, minimum output hold after an address change
is 3 ns rather than 10 ns. A faster access specification is not proof of
read/write turnaround, CPU setup/hold margin or 20 MHz operation.

U1/U2/U3/U4/U9 use +5V. U7/U10 use Pico-derived +3V3, with 5.5 V-tolerant
inputs facing the Z80 bus and 3.3 V outputs facing the Pico. U9 DIR is HIGH
(Pico to bus); U10 DIR is LOW (bus to Pico). The shared
[pin map](../hardware/pin-mapping.md) gives the complete signal assignments.

## Layer stack and routing

| Layer | Role |
| --- | --- |
| F.Cu | Signals and via-free clock routes |
| In1.Cu | GND plane, no signal tracks |
| In2.Cu | +5V plane, no signal tracks |
| B.Cu | Signals |

The board uses a 1.6 mm FR-4 stack, with 1 oz outer and 0.5 oz inner copper.
Default signals are 0.30 mm with 0.20 mm clearance; the clock clearance is
0.30 mm. The +5V/VSYS power netclass uses 0.60 mm tracks and +3V3 uses
0.40 mm. USB-C CC tracks use 0.15 mm. Signal vias use 0.40 mm drills and
0.80 mm pads. The `PICO_RD_N` via beside U7 pins 6 and 7 uses a 0.70 mm
pad to clear their solder-mask openings.

The Pico 2 W sits on two plated through-hole header rows. Its micro-USB
end faces the bottom edge and its antenna lies above an enclosed cutout.
A **4 mm FR-4 bridge** retains the top edge, with a copper keepout.
Do not route across the antenna void or place metal, wiring or enclosure
walls in its reserved space. Geometry does not qualify Wi-Fi performance.

Low-profile SMT parts may sit below the OLED. Verify the assembled
module and socket height.

## Onboard speaker

The speaker and its driver sit to the left of the Pico. U11 runs the
[Stage 11 sound engine](../implementation/phase-10-websocket.md#attiny85-speaker)
at I²C address `0x42`, sharing GP22/SDA and GP26/SCL with the OLED and J2.
Keep the OLED installed to provide the bus pull-ups to +3.3 V. C12 bypasses
U11, and C13/C14 bypass the driver supply.

RV1 divides the PB1 PWM signal before R44 feeds Q1's base. R46 limits the
current through Q1 to less than 81 mA at 3.6 V using its 5% tolerance and
ignoring voltage drops. D2 clamps the collector to one diode drop above the
3.3 V rail when Q1 switches off.

LS1 uses the speaker's measured 10 mm terminal pitch. Dry-fit LS1, the Pico
and the intended J2 plug together. Program U11 before soldering and start
with RV1 fully counterclockwise. With the OLED and
speaker active, check the 3.3 V rail and SCL/SDA rise times, then adjust
RV1 while playing a tone. Repeat the rail check during Wi-Fi activity and
the 400 kHz bus check with the intended cable and peripherals fitted to J2.

## Routed path lengths

The [SMT route report](https://github.com/gloveboxes/Z80ROMlessSBC/blob/main/hardware/kicad-smt/reports/route-lengths.json)
records planar copper paths and layer changes, not measured flight times.

| Source/receiver group | Path range |
| --- | ---: |
| Z80 to SRAM address | 25.22-92.46 mm |
| Z80 to SRAM data | 23.76-44.45 mm |
| Pico-write transceiver to SRAM | 42.11-92.45 mm |
| SRAM to Pico-read transceiver | 35.22-77.96 mm |
| Pico to U9 | 9.62-61.24 mm |
| Pico to U10 | 10.08-41.08 mm |

The Z80 clock path is 39.5 mm and via-free. SRAM CE#/OE#/WE# paths
are 36.5/31.3/38.6 mm. During qualification, inspect A12 from the Z80 to
SRAM at 92.5 mm and D0/D1 from U9 to SRAM at 92.4/89.7 mm with four and six
layer changes, respectively.
Passing layout budgets is not timing or signal-integrity qualification.

## Assembly preview and mechanical checks

Use the generated **JLC CPL**, not the uncorrected KiCad positions file.
Its corrections are specific to the selected JLC component models:

| Package / part | CPL rotation correction | Check in JLC preview |
| --- | --- | --- |
| SOIC/SOP ICs | +270 degrees | U2/U3/U4/U7/U9/U10 pin 1 |
| SMT electrolytics | 0 degrees | C9 and C11 positive leads on +5V |
| USB-C C393939 | 0 degrees, pad-centred position | Mouth toward board edge; CPL position 1.5 mm inboard of KiCad origin |
| SMA diodes and chip passives | 0 degrees | D1 cathode toward VSYS, D2 cathode toward +3.3 V |
| Q1 MMBT3904 C20526 | +180 degrees | Base leads to R44, collector leads to LS1 negative |
| RV1 Bourns PVG3A C5791694 | 0 degrees | The lone wiper terminal lands on pad 2 |

Dry-fit the purchased USB-C receptacle before ordering. Its four plated
shell slots are 0.85 mm wide, with 1.9 mm or 1.75 mm lengths.
Confirm that the quote includes these shell legs in the SMT assembly.
Verify the OLED's socket-tail fit and 5.0 mm socket body.
Check Pico header fit and micro-USB cable access with the module seated.

Use the [SMT mounting-hole spacing](smt-inventory.md#mechanical-hardware-and-equipment)
for enclosure hardware. Check underside lead lengths and support height.

The generator enforces solder-mask bridges, track-to-mask clearance,
silkscreen and through-hole-to-SMT spacing. Follow the detailed
[JLCDFM rules](https://github.com/gloveboxes/Z80ROMlessSBC/blob/main/hardware/kicad-smt/README.md#jlcdfm-design-rules)
and do not waive DRC warnings to accept a route.

## Power and startup safety

J1 is a power-only USB-C receptacle, not a regulator or USB-PD trigger.
CC1 and CC2 each have a 5.1k sink resistor to GND. VBUS feeds the +5V rail;
SS14 D1 feeds Pico VSYS with its cathode toward VSYS. Pico VBUS is not
connected to the main-board supply.

Use a regulated 5 V USB supply at J1. Pico's regulator supplies +3V3 to
U7/U10, the startup pulls, OLED and speaker circuit.

!!! warning "No USB-only operation"
    Apply +5V at J1 before connecting Pico USB, and disconnect Pico USB
    before removing J1 power. U9's AHCT245 data pins lack power-off
    isolation; the VSYS diode does not isolate GPIOs. All fitted 5V ICs
    must be powered together.

Both data paths default disabled and boot-read inhibit defaults HIGH.
Clock, reset, bank select and I/O release default LOW. Inspect the
factory assembly, supply rails, reset/inhibit/enables and pin-1/polarity
before running SRAM tests.

## Hardware qualification

With C9 and C11 fitted, check +5V at the power entry, Z80 and SRAM during
cold boot, memory loops, disk writes and Wi-Fi traffic. Use the
[supply-integrity limits](../hardware/oscilloscope.md#four-channel-connections-and-expected-results) of
4.75–5.25 V and at most 250 mV droop.

Start at **1 MHz**, then qualify higher rates separately for this PCB.
Check the actual address-valid, CE#/OE#/WE#, read-sampling and write-end
edges against the ISSI SRAM and CPU specifications, buffer/gate delays
and receive-pin waveforms.

Test both SRAM banks, bank switching, assisted loading, reset/recovery,
I/O WAIT, clock stop/resume, CP/M disk traffic and sustained USB/network
operation. Use the [DHO814](../hardware/oscilloscope.md) for analogue levels
and timing, and the [DSLogic Plus](../hardware/logic-analyzer.md) for bus
ordering. The breadboard's incremental chip-installation procedure is
not an assembly sequence for this populated SMT board.
