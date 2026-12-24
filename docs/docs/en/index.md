# Z80-Nexus a Z80 ROMless SBC

![Z80-Nexus: Z80 ROMless SBC project banner](images/banner.svg)

**Repository:** [github.com/gloveboxes/Z80ROMlessSBC](https://github.com/gloveboxes/Z80ROMlessSBC)

## Overview

Z80-Nexus pairs a Z80 processor with a Raspberry Pi Pico 2 W to run
CP/M without a ROM chip.

Have a board ready? [Get started](getting-started.md) with the terminal,
explore the apps on drives A-D, or build your own.

### Who this project is for

For retro-computing enthusiasts who want to learn how agentic AI can support
hardware and software design. Explore the full process: building and testing
a computer, developing firmware and CP/M applications, and designing a PCB
for manufacturing.

## Start building

Try [CP/M with Docker](toolchain.md) on macOS, Linux or Windows without
hardware. To build the hardware, choose one of two designs:

- **PCB:** start with the [hardware overview](pcb/index.md) and order the
  assembled board from JLCPCB.
- **Breadboard:** check the [parts inventory](hardware/inventory.md), then
  follow the [implementation plan](implementation/index.md) in order.

<!-- Follow the [manual toolchain setup](manual-toolchain.md) and the
[firmware build and flashing guide](system/firmware-build.md) to build and load
the firmware. Use the [glossary](reference/glossary.md) for unfamiliar terms. -->

## How does it boot without ROM?

The Pico feeds the Z80 instructions that make it write and verify its own
boot image in SRAM. After verification, the Z80 is reset and starts executing
that image from RAM. The Pico never drives the memory address bus or writes
SRAM directly. Keeping the Pico out of the memory path avoids added bus
loading and contention, helping the 20 MHz-rated Z80 achieve stable overclocked
operation at 30 MHz on the PCB.

See the [loader sequence](hardware/address-interface.md#loader-sequence) for
the protocol and timing, and [Phase 6](implementation/phase-6-sram.md) for
the implementation and hardware checks.

## System architecture

The Pico 2 W is a multicore I/O controller: core 0 configures the Z80 clock
and owns assisted SRAM loading and Z80 I/O. Phases 9 and 10
generate the clock and complete every Z80 I/O cycle in PIO, including SRAM
bank selects. Core 1
owns USB, runtime storage, Wi-Fi and network clients. Bounded console rings
and request/result mailboxes separate the two cores. The Z80 itself writes
SRAM during loading and executes CP/M directly from SRAM after verification
and reset. USB supervisor commands request Z80 actions through a bounded queue;
USB interrupts and endpoint operations remain on core 1.

The [web terminal](system/operation.md#62-terminal-io-over-pico-websocket)
uses xterm.js over WebSocket with adaptive LZ4 output compression. A
4-hour, 24-minute soak test at 30 MHz saved 34.9% of terminal payload bytes,
with a mean compression time of 54 µs per attempt.

[![Hardware, multicore firmware and ROMless boot architecture](images/system-architecture.svg)](images/system-architecture.svg)

[Open or download the full-size SVG](images/system-architecture.svg).
The diagram follows the maintained Phase 10 implementation, which compiles
the Phase 9 automatic-loader application with networking enabled.

## Physical implementations

Z80-Nexus has been manufactured as a PCB and built on breadboards.

### JLCPCB-manufactured SMT PCB

The [SMT PCB design](pcb/smt.md) has been manufactured by JLCPCB and is
stable at an overclocked Z80 frequency of 30 MHz.

[![Z80 ROMless SBC PCB manufactured by JLCPCB](images/z80-nexus-pcb.jpeg)](images/z80-nexus-pcb.jpeg)

### Working and tested breadboard implementation

The breadboard implementation shown below runs stably at 20 MHz with
CP/M executing from SRAM. It brings together the Z80, Pico 2 W, SRAM, and
interface logic across three BB830 breadboards.

[![Working and tested Z80 ROMless SBC breadboard implementation](images/breadboard-z80.jpeg)](images/breadboard-z80.jpeg)

Follow the [staged implementation plan](implementation/index.md) to reproduce
the build and validate each stage, from power and clock checks through ROMless
boot loading, terminal access, and persistent disk I/O.

## Explore further

- [USB CP/M terminal and flash storage](implementation/phase-9-flash-storage.md) -
  load CP/M, reach the prompt, and test persistent disk I/O.
- [System operation](system/operation.md) -
  virtual I/O, flash storage, and runtime coordination.
- [I/O ports and services](system/io-ports.md) -
  the terminal and disk interface, plus ROMLESS-SVC/1 timers, clock, utilities
  and persistent environment variables.
- [CP/M documentation](cpm-dcc/index.md) -
  boot-image construction, disk media, and software compatibility.
- [Firmware testing](system/firmware-testing.md) -
  host tests, Z80 emulation, and hardware validation boundaries.
- [Pico flashing and USB supervisor tools](system/firmware-build.md#device-selection-and-diagnostics) -
  device selection, verified updates, clean stop, and journal diagnostics.
- [Source index](reference/source-index.md) -
  maintained firmware, tools, and implementation guides.
