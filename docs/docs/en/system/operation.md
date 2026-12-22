# Operational boundaries

The Z80 executes directly from SRAM. The Pico 2 W loads memory at boot,
provides virtual peripherals and manages flash storage.

## Bus ownership

| State | Behavior |
| --- | --- |
| Loading | The Pico injects instructions under a slow clock; the Z80 addresses and writes SRAM. |
| Normal execution | The Z80 accesses SRAM directly. Both Pico data paths are isolated. |
| I/O | Hardware WAIT# holds the Z80 cycle while the Pico samples or supplies one byte. |
| Flash programming | The Pico requests the bus (BUSREQ#) and waits for BUSACK# before programming flash. |

The Pico never masters SRAM addresses or write strobes, even during a bus grant.
See [SRAM loading and bank switching](../hardware/address-interface.md).

## I/O timing { #61-hardware-wait-assisted-clock-stop-trap-protocol }

Hardware asserts WAIT# when IORQ# goes LOW and IO_RELEASE (GP9) is LOW.
The static CMOS Z80 permits CLK to stop while I/O is serviced.

Phases 9–10 use [PIO](../hardware/address-interface.md#pio-acceleration) to
complete every I/O cycle. Phases 6–8 use the GPIO interrupt and slow-stepped
clock sequence in [Phase 8](../implementation/phase-8-virtual-io.md).

### PIO I/O service

PIO holds CLK LOW, selects the appropriate data buffer and completes the
cycle before returning to execution. U10 receives OUT bytes and U9 drives IN
replies. For bank selection, PIO updates A16 directly. Other device commands
reach core 0 in bus order.

Invalid strobe combinations, unavailable PIO resources or a stalled cycle
(500 ms timeout) hold the CPU in reset. A stopped CPU's bus grant drains
pending I/O before storage quiescence is checked.

## Core ownership

| Owner | Responsibility |
| --- | --- |
| PIO0 / PIO1 | Clock generation, I/O cycle timing, bus buffers and bank selection |
| Core 0 | Z80 reset and loading, port services, bus grants and supervisor commands |
| Core 1 | USB, Wi-Fi, WebSocket, runtime flash programming and system services |

The cores exchange bounded queues, requests and atomic status. Core 0's I/O
handler must never wait for terminal space, network work or flash programming.
Core 1 never drives Z80 bus GPIO.

## Terminal I/O over Pico WebSocket { #62-terminal-io-over-pico-websocket }

CP/M uses the virtual console ports `00h` and `01h`. USB CDC provides the
console in Phase 9. Phase 10 serves a browser terminal over Wi-Fi, with USB
as fallback.

One browser owns the console at a time. A new browser connection replaces
the active session. USB supervisor commands remain available via Ctrl-]
even when the browser owns CP/M.

The 4 KiB output queue preserves byte order. A full queue drops new output
and counts overflow; disconnected output is discarded. Transport handover
clears console queues. The browser acknowledges output after xterm consumes
it, and input waits for queue space.

See the [terminal port contract](io-ports.md#terminal-ports) and
[WebSocket protocol](../implementation/phase-10-websocket.md#acknowledged-terminal-protocol-version-5).

## Onboard flash CP/M disk storage { #63-onboard-flash-cpm-disk-storage }

The Pico's 4 MiB flash contains firmware, a boot image, persistent settings
and four read/write CP/M disks.

| Region | Flash offset | Size |
| --- | --- | ---: |
| Firmware | `0x000000` | 1.8125 MiB |
| Write journal | `0x1D0000` | 64 KiB |
| Boot partition | `0x1E0000` | 128 KiB |
| ENV (within boot partition) | `0x1FE000` | 8 KiB |
| Drive A | `0x200000` | 512 KiB |
| Drive B | `0x280000` | 512 KiB |
| Drive C | `0x300000` | 512 KiB |
| Drive D | `0x380000` | 512 KiB |

The BIOS reads and writes 128-byte records. Core 0 serves reads from
memory-mapped flash or SRAM read-ahead; core 1 caches writes in two 4 KiB
blocks. Directory writes flush both blocks in order. Other writes flush on
eviction, explicit request, warm boot or 250 ms of inactivity.

Before replacing a flash sector, firmware journals the replacement and
verifies it. The CPU is parked, I/O drained and multicore flash lockout
engaged during programming. Startup recovers committed, CRC-valid journal
entries before loading CP/M.

See [disk geometry](cpm-execution.md#disk-format),
[flash implementation](../implementation/phase-9-flash-storage.md#flash-disk-image-loader-final-phase-9-integration)
and [provisioning](firmware-build.md#72-flash-provisioning).
Flash erase endurance is finite.

## Performance and qualification { #64-system-performance-envelope-constraints }

Phase 10 offers [20 MHz breadboard, 26 MHz SMT and experimental 30 MHz SMT builds](firmware-build.md#phase-10-pio-banking).

Breadboard SRAM has 55 ns access time and SMT SRAM has 35 ns access time.
Qualify each board from 1 MHz, checking CLK, WAIT#, buffer turnaround and
SRAM setup/hold at the receiving pins. See the
[frequency qualification plan](../implementation/frequency-qualification.md).
