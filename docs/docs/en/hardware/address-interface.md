# SRAM loading and bank switching

The Z80 drives all SRAM addresses and write strobes. The Pico supplies
instructions during loading and controls SRAM bank selection at runtime.

## Loader sequence

1. Isolate both data paths, stop CLK and reset the Z80.
2. Inhibit SRAM reads and inject `LD HL,nn` and `LD (HL),n` instructions.
   The Z80 writes each byte.
3. Inject `LD A,(HL)` to verify every byte, enabling SRAM reads and the receive
   buffer for the read cycle.
4. On success, reset to PC zero, isolate both Pico data paths and start normal
   execution. On failure, hold RESET# LOW and stop CLK.

The slow loader clocks include settling delays. See
[SRAM loading and tests](../implementation/phase-6-sram.md),
[sram.c](https://github.com/gloveboxes/Z80ROMlessSBC/blob/main/src/common/sram.c)
and [cpu.c](https://github.com/gloveboxes/Z80ROMlessSBC/blob/main/src/common/cpu.c).

## Banked 128 KiB SRAM

The AS6C1008 exposes two 64 KiB banks. GP8 drives address line A16 through
U4 (AHCT244), with R24 pulling A16 LOW at startup.

| Port operation | Behavior |
| --- | --- |
| `OUT (07h),A` | Select bank using bit 0 of A; requires verified bank hardware and active PIO |
| `IN A,(07h)` | `B4h` = bank 0 ready, `B5h` = bank 1 ready, `00h` = unavailable |

Switching banks changes code, data, stack and interrupt vectors together.
Use the [BIOS transfer API](../system/cpm-execution.md#banked-memory-bios-extension-abi-10)
for safe cross-bank access.

The loader verifies isolation, initializes bank-1 system memory and returns
to bank 0. If banking checks fail, the base 64 KiB system can still run.
A fresh image load initializes banked memory; warm boot preserves it.

Wiring is covered by [Phase 3 control and port monitoring](../implementation/phase-3-address-generator.md#wiring-control-and-port-monitor)
and [Phase 4 bank select](../implementation/phase-4-address-bus.md#sram-bank-select).
GP8 is dedicated to A16 and is absent from J2.

## PIO acceleration

Phases 9–10 use the RP2350's programmable I/O (PIO) peripherals for timing.

| Block | Assignment |
| --- | --- |
| PIO0 | Z80 clock (4 instructions), shared with OLED I2C |
| PIO1 | I/O engine (29 instructions), owns GP6–GP17 |
| PIO2 | CYW43 Wi-Fi SPI |

PIO1 holds PIO0's CLK LOW through IRQ flag 1 using `IRQ PREV`. The
SN74HCT32N (breadboard) or SN74AHCT32DR (SMT) asserts WAIT# in fixed logic.

- **OUT:** enable U10, settle for eight PIO1 ticks and sample data. Port
  `07h` drives A16 while SRAM is deselected. Other writes enter the four-word
  RX FIFO. A full FIFO holds WAIT#.
- **IN:** queue the request and wait for core 0's reply. Drive D0–D7 through
  U9, settle for at least eight ticks, release WAIT# and run exactly two
  clocks. Isolate U9 and return data pins to inputs before resuming CLK.

Core 0 drains FIFO entries in bus order so an IN observes every earlier OUT.
If PIO cannot start, RESET# remains LOW. When bank 1 is unavailable, GP8
remains on SIO and PIO still serves ordinary I/O.

See [PIO pin mappings and FIFO format](../system/cpm-execution.md#pio-io-engine-reference)
and the maintained [PIO program](https://github.com/gloveboxes/Z80ROMlessSBC/blob/main/src/common/banked_io.pio).

## Board verification and recovery

Repeated 20 MHz PIO boots and `BANKED.COM` have passed on the project board,
including 32 KiB copies, allocation bounds, reuse and exhaustion. Electrical
margins and transfer throughput require separate measurements.

After boot, run `BANKED` and use **Ctrl-] s** to check
`[pio] active=1 running=1`. See [frequency qualification](../implementation/frequency-qualification.md).
