# CP/M execution and banked memory

The Z80 runs CP/M 2.2 directly from 128 KiB SRAM. The Pico handles boot,
bank selection, console and disk I/O.

## Two banks, one address window

[![Bank-0 and bank-1 memory regions and the mirrored gateway](../images/cpm-banked-memory.svg)](../images/cpm-banked-memory.svg)

A16 selects which 64 KiB bank occupies `0000h–FFFFh`.

- **Bank 0:** CP/M programs load at `0100h` with 58,624 bytes of TPA.
- **Bank 1:** a fixed-address library can use 50,944 bytes at `0100h–C7FFh`.
  A separate 5,632-byte allocation pool occupies `C800h–DDFFh`.

Both application budgets include code, initialized data, BSS (zero-initialized
data), heap and stack. Bank-1 libraries choose a 256–2,048 byte stack.

The gateway at `FF00h` and trampoline at `FB40h` are mirrored in both banks,
allowing instruction fetches to continue across changes to A16.

DCC supports [fixed-address bank-1 libraries](https://davidly.github.io/dcc/02-build-and-link/#fixed-address-bank-1-libraries).
A bank-0 `.COM` calls a bank-1 `.LIB` through generated wrappers and BANKSDK.
Arguments are copied into bounded frames and calls are synchronous.
See [LIBDEMO](https://github.com/gloveboxes/Z80ROMlessSBC/tree/main/examples/LIBDEMO)
and the [library specification](../cpm-dcc/bank1-library-spec.md).

## From a CP/M call to physical I/O

[![CP/M software path, PIO and core ownership](../images/cpm-pio-execution.svg)](../images/cpm-pio-execution.svg)

1. A program calls BDOS through `0005h`.
2. The bank-0 shim at `EE06h` handles console calls locally and forwards
   file operations to the authoritative BDOS in bank 1.
3. BDOS calls BIOS at `FC00h`. For bank-0 file reads and writes, the BIOS
   switches banks around the transfer so records reach the caller's buffer.
4. BIOS uses IN/OUT instructions. PIO completes the cycles, core 0 handles
   device requests and core 1 performs storage and network work.

Bank-1 libraries use their local BDOS vector. Disk transfers use 128-byte
records via ports `10h–14h`; console I/O uses `00h–01h`.

## Boot, warm boot and flash commits

| Event | Behavior |
| --- | --- |
| Cold boot | Recover journal, validate boot package and load/verify 64 KiB in bank 0 plus 8,960 bytes of bank-1 system memory. Start PIO after verification. |
| CP/M entry | BIOS installs page-zero vectors and enters CCP at `E600h`. |
| Application launch | CCP calls the `FB68h` trampoline to reclaim the shared pool, invalidate any loaded library and initialize the new application's contexts and tokens. |
| Warm boot | Select bank 0, flush writes and reload 44 system records from Drive A. |

Deploy firmware, boot package and Drive A system records as a matching set.
See [flash operations](operation.md#63-onboard-flash-cpm-disk-storage).

## CP/M memory map reference

??? info "Exact address ranges"

    | Address | Bank 0 | Bank 1 |
    | --- | --- | --- |
    | `0000h–00FFh` | Page zero (vectors, FCBs, DMA, command tail) | Page zero |
    | `0100h–C7FFh` | TPA | Library image, BSS, heap, stack |
    | `C800h–DDFFh` | TPA | Shared allocation pool |
    | `DE00h–E5FFh` | TPA | Resident loader and service workspace |
    | `E600h–EDFFh` | CCP | Extent allocator |
    | `EE00h–FB3Fh` | BDOS shim (private stack at F600h–F7FFh) | BDOS |
    | `FB40h–FB7Fh` | Mirrored trampoline | Mirrored trampoline |
    | `FB80h–FBFFh` | BIOS directory buffer | BIOS directory buffer |
    | `FC00h–FEFFh` | BIOS core (through FEFDh) | BIOS core |
    | `FF00h–FFFFh` | Mirrored gateway | Mirrored gateway |

See the [library memory layout](../cpm-dcc/bank1-library-spec.md#library-memory-layout)
for exact bank-1 allocations.

## PIO I/O engine reference

Runtime memory cycles go directly to SRAM. The PIO engine handles I/O
as described in [SRAM loading and bank switching](../hardware/address-interface.md#pio-acceleration).
PIO0 flag 1 holds CLK for I/O, and flag 2 holds it for core 0.

??? info "PIO pin mappings and FIFO format"

    | Mapping | Pins |
    | --- | --- |
    | IN | GP10 upwards: data, port address and strobes |
    | OUT | GP8–GP17: A16, IO_RELEASE, D0–D7 |
    | SET | GP6–GP7: UP_OE#, DOWN_OE# |
    | Side-set | GP9: IO_RELEASE |
    | JMP PIN | GP27: RD# |

    RX snapshot: data bits 0–7, A0/A1/A2/A4 bits 8–11, RD# bit 17, WR# bit 18.
    TX reply: pin levels for GP8–GP17 in bits 0–9, driving pin directions in
    10–19, idle directions in 20–29. Bank-select OUTs bypass the FIFO.

### IN cycle

```mermaid
sequenceDiagram
    participant Z as Z80
    participant P1 as PIO1 I/O engine
    participant P0 as PIO0 clock
    participant C0 as Core 0
    Z->>P1: IORQ# + RD# LOW (WAIT# already LOW)
    P1->>P0: IRQ PREV: hold CLK LOW
    P1->>C0: Request snapshot (RX FIFO, IRQ)
    C0->>P1: Reply byte + pin directions (TX FIFO)
    P1->>Z: Drive D0-D7, enable UP_OE#, release WAIT#
    P1->>P0: Run exactly two clocks
    Z->>Z: TW sees WAIT# HIGH, T3 samples data
    P1->>P1: IORQ# HIGH: isolate bus, data pins to inputs
    P1->>P0: Release hold: next instruction fetch
```

PIO isolates the data bus before resuming the next opcode fetch. Timing is
defined by [banked_io.pio](https://github.com/gloveboxes/Z80ROMlessSBC/blob/main/src/common/banked_io.pio)
and [banked_pio.c](https://github.com/gloveboxes/Z80ROMlessSBC/blob/main/src/common/banked_pio.c).

**Ctrl-] s** reports PIO state, device handler cost and disk read-ahead hits.
A measured 20 MHz workload achieved 225,000–266,000 INs/s. Qualify electrical
timing separately using the [frequency plan](../implementation/frequency-qualification.md).

## Custom BIOS reference

The board implements the CP/M 2.2 17-entry BIOS jump table.

??? info "BIOS jump-table operations"

    | Operations | Behavior |
    | --- | --- |
    | BOOT / WBOOT | Initialize or reload CP/M |
    | CONST / CONIN / CONOUT | Poll console, read 7-bit input, write output byte (checks for room once per 64 characters) |
    | HOME / SELDSK / SETTRK / SETSEC / SETDMA | Select drive, track, record and software buffer |
    | READ / WRITE / SECTRAN | 128-byte record transfer, linear sector order |
    | READER / LIST / PUNCH / LISTST | EOF, discard output, list not ready |

Source: [z80_bios.asm](https://github.com/gloveboxes/Z80ROMlessSBC/blob/main/src/cpm/z80_bios.asm).

### Disk format

Each native disk has 128 tracks × 32 records × 128 bytes (512 KiB).
Two tracks hold system records. The remaining 252 blocks of 2 KiB include
one directory block (64 entries), yielding 502 KiB file capacity.
Sectors are sequential with no skew.

The [geometry](https://github.com/gloveboxes/Z80ROMlessSBC/blob/main/src/disks/geometry.py)
is shared by the Pico, emulator and cpmtools.

### Banked-memory BIOS extension (ABI 1.0)

Check `BMX1` at `FF09h`, major 1 at `FF0Dh`, minor 0 at `FF0Eh`, and INFO success before using the mirrored extension:

| Address | Entry | Contract |
| --- | --- | --- |
| `FF00h` | READ | HL=bank-0 buffer, DE=bank-1 address, BC=length |
| `FF03h` | WRITE | HL=bank-0 buffer, DE=bank-1 address, BC=length |
| `FF06h` | INFO | HL=`0100h`, DE=`C800h`, BC=`1600h` on success |
| `FF10h` | Service | E selects the operation below |

Applications should use BANKSDK's checked handles and transfer wrappers.

| Transfer | Requirements |
| --- | --- |
| Raw READ/WRITE | Length multiple of 16, both ranges end at or below `FF00h` (exclusive), no wrap |
| Byte helpers `F800h` / `F803h` | Arbitrary length, same register convention and range limits; bank-0 buffer at or above `0100h` for positive lengths |
| Checked `F806h` / `F809h` | Also pass A=handle page; validate live extent and bounds before copying |

A=0/carry clear indicates success; A=2 is an invalid range and A=3 an
invalid handle (carry set). Zero length succeeds without dereferencing.
The helpers preserve neighbouring bytes, IX/IY, SP and interrupt state.

#### Allocation and direct entry calls

??? info "BIOS service operations"

    | E | Operation | Arguments and result |
    | --- | --- | --- |
    | 0 | ALLOC | HL=requested bytes; returns a 256-byte-aligned handle or zero |
    | 1 | FREE | HL=handle; returns 1 on success |
    | 2 | SIZE | HL=handle; returns rounded size or zero |
    | 3 | AVAILABLE | Returns free bytes, initially 5,632 |
    | 4 | RESET | Invalidates general-pool handles and restores the free extent |
    | 5 | CALL | HL=live code handle, BC=distinct live stack handle, IX=entry offset, IY=context; returns code's HL |
    | 6 | BDOS proxy | Resident bank-0 BDOS shim service: C=function, HL=argument, IY=DMA, B nonzero for a bank-0 record DMA; returns the BDOS HL |
    | 7 | CAPABILITIES | Returns bank-1 address of a 48-byte versioned descriptor, or zero |
    | 8 | LIB CONTROL | HL=discovered request address; returns status independently of results |
    | 9 | LAST STATUS | Returns last resident-service status without clearing it |
    | 10 | APPLICATION START | CCP-only lifecycle service: invalidates the previous module, reclaims the pool and begins a fresh application token namespace; returns 1 |

Each CCP launch resets application state. SDK initialization only checks
capabilities. RESET (E=4) reclaims the pool while preserving the loaded
library and its heap. Direct program chaining must manage cleanup.

#### Capability and library control records

??? info "Descriptor, request record and result codes"

    After INFO, `bank_bios_query()` discovers the 48-byte little-endian descriptor:

    | Word | Meaning |
    | --- | --- |
    | 0-3 | Size (48), descriptor revision (1), ABI (`0100h`), feature mask (`003Fh`) |
    | 4-7 | Pool start, capacity, allocation unit, raw burst size |
    | 8-11 | Byte READ/WRITE entries, library request address and size |
    | 12-15 | Export table address, image origin, pinned code and stack handles |
    | 16-19 | Call-token address, maximum body bytes, exports and signature characters |
    | 20-23 | Call revision (1), checked READ/WRITE entries, one reserved zero word |

    Feature bits 0–5 indicate byte transfers, library control, detailed status, DMA/search contexts, generation/epoch validation and checked transfers. Operation 8 uses the following 32-byte request:

    | Byte offset | Meaning |
    | --- | --- |
    | 0, 2 | Request size (32), revision (1) |
    | 4, 6 | Action (0 LOAD, 1 INVALIDATE, 2 QUERY, 3 CALL), output status |
    | 8, 10 | Expected/current module generation, zero-based export index |
    | 12, 14 | Live FCB staging/frame handle, per-call token |
    | 16, 18, 20 | Ready flag, export count, entry size |
    | 22, 24, 26, 28 | Image bytes, export table address, image origin, stack handle |
    | 30 | Expected/current pool epoch |

    LOAD uses a live 48-byte padded FCB. CALL requires a live 512-byte frame,
    a body length of 1–256 bytes, a typed export and matching generation/epoch.
    QUERY returns descriptors; INVALIDATE makes a module uncallable.
    Generation and epoch exhaustion is reported before counters wrap.

    BIOS status codes are:

    | Code | Status |
    | --- | --- |
    | 0 | OK |
    | 1 | UNAVAILABLE |
    | 2 | ARGUMENT |
    | 3 | HANDLE |
    | 4 | MEMORY |
    | 5 | PINNED |
    | 6 | DISPATCH |
    | 7 | FORMAT |
    | 8 | IO |
    | 9 | STALE |
    | 10 | EXHAUSTED |

    Function results are separate from BIOS status. The C library also exposes
    its own `BL_*` codes in [BANKLIB.H](https://github.com/gloveboxes/Z80ROMlessSBC/blob/main/examples/BANKSDK/BANKLIB.H).

#### Stack switch and return

The gateway saves bank-0 interrupt state and SP. CALL validates distinct
live code and stack handles and switches to the bank-1 stack. IY supplies the
16-bit DCC argument. Return restores bank 0, SP, IX/IY and interrupt state,
with HL holding the function result.

Calls are synchronous and non-reentrant. Host/library DMA and search
contexts are separate; drive, user and disk allocation state are shared.
See the [bank-1 library specification](../cpm-dcc/bank1-library-spec.md#typed-calls-and-object-ownership)
for typed calls and ownership rules.

## Maintained source

- [CP/M image construction and BIOS](https://github.com/gloveboxes/Z80ROMlessSBC/tree/main/src/cpm)
- [Banked transfer gateway](https://github.com/gloveboxes/Z80ROMlessSBC/blob/main/src/common/banked_transfer.asm)
  and [resident services](https://github.com/gloveboxes/Z80ROMlessSBC/blob/main/src/common/banked_extensions.asm)
- [BANKSDK](https://github.com/gloveboxes/Z80ROMlessSBC/tree/main/examples/BANKSDK)
  and [LIBDEMO](https://github.com/gloveboxes/Z80ROMlessSBC/tree/main/examples/LIBDEMO).
