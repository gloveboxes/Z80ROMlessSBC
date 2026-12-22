# PCB Hardware Overview

Z80-Nexus is a ROMless Z80 computer on a **108.8 x 60 mm**, four-layer PCB.
JLCPCB assembles the surface-mount parts, and you hand-solder the rest.
The PCB runs stably at an overclocked Z80 frequency of 30 MHz.

![KiCad render of the board with the Pico module, DIP Z80, SOIC logic, SOP SRAM, USB-C receptacle, OLED socket and onboard speaker](../images/z80_romless_sbc_smt-pcb.png)

## Main parts

| Ref | Part | Role | Fitted by |
| --- | --- | --- | --- |
| U1 | Z84C0020PEC Z80 | CPU; sole driver of the address bus | Hand |
| A1 | Raspberry Pi Pico 2 W | Clock, reset, boot loading, I/O, USB, Wi-Fi and disk storage | Hand |
| U2 | IS62C1024AL SRAM | 128 KiB, as two 64 KiB banks | JLCPCB |
| U3 | SN74AHCT32 OR gates | SRAM output enable, Z80 WAIT# and Pico-to-Z80 data enable | JLCPCB |
| U4 | SN74AHCT244 buffer | 5 V clock, bus request, bank select and SRAM controls | JLCPCB |
| U7 | SN74LVC244 buffer | Z80 control and port-address signals down to 3.3 V | JLCPCB |
| U9 | SN74AHCT245 transceiver | Pico-to-Z80 data | JLCPCB |
| U10 | SN74LVC245 transceiver | Z80-to-Pico data | JLCPCB |
| J1 | USB-C receptacle | 5 V power only | JLCPCB |
| A2 | SSD1315 OLED | Network address and status | Hand |
| U11, LS1 | ATtiny85 and speaker | Sound | Hand |
| J2 | 4-pin header | 3.3 V I²C expansion | Hand |

## How it works

- **ROMless boot:** under a slow clock, the Pico feeds the Z80 instructions
  that write and verify the boot image in SRAM. The Z80 is then reset and runs
  from RAM. See the [loader sequence](../hardware/address-interface.md#loader-sequence).
- **Memory:** the Z80 connects directly to the SRAM address and data buses.
  The Pico never drives the address bus or writes SRAM; it only
  [selects the 64 KiB bank](../hardware/address-interface.md#banked-128-kib-sram).
- **I/O:** U3 holds WAIT# on each Z80 `IN` or `OUT` until the Pico releases it.
  The Pico reads the port from A0, A1, A2 and A4, and transfers data through U9
  or U10, never both at once.

## Power and voltage domains

J1 supplies +5 V to the Z80, SRAM, U3, U4 and U9, and to the Pico through
diode D1. The Pico supplies 3.3 V to U7, U10, the OLED, speaker and J2. Every
5 V signal entering the Pico passes through U7 or U10.

!!! warning "Power order"
    Apply +5 V at J1 before connecting Pico USB, and disconnect USB before
    removing +5 V. See [power and startup safety](smt-design-considerations.md#power-and-startup-safety).

## Build one

1. [Order the board and assembly](smt.md) from JLCPCB.
2. [Fit the remaining parts](smt-inventory.md#hand-fitted-parts).
3. [Build and flash the firmware](../system/firmware-build.md), and
   [qualify the board](smt-design-considerations.md#hardware-qualification)
   starting at 1 MHz.
4. [Set it up and run CP/M](../getting-started.md).

The [schematic PDF](https://github.com/gloveboxes/Z80ROMlessSBC/blob/main/hardware/kicad-smt/exports/z80_romless_sbc_smt.pdf)
shows every connection. To build the circuit on breadboards instead, follow the
[breadboard implementation](../implementation/index.md).
