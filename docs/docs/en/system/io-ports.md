# I/O ports and services

The Pico implements virtual Z80 peripherals. C applications can use
`DXSVC.H` for the service protocol.

## Port allocation

Four address bits (A0, A1, A2, A4) select 16 ports.

| Hex port | Function |
| --- | --- |
| `00` | Terminal bytes (IN/OUT) |
| `01` | Terminal status (IN) |
| `02` | Service command (OUT), status (IN) |
| `03` | Service request (OUT) |
| `04` | Service response (IN) |
| `05–06` | BIOS and hardware diagnostics |
| `07` | [SRAM bank selection/status](../hardware/address-interface.md#banked-128-kib-sram) |
| `10` | Disk command/status |
| `11` | Disk drive |
| `12–13` | Disk record address, low/high bytes |
| `14` | Disk record data |
| `15` | [Speaker](#speaker-port) |
| `16` | [LED display](#led-display-port) |
| `17` | [Timers and stopwatches](#independent-timer-port) |

### Why A4 is monitored but A3 is not

I/O addresses are masked with `0x17`, so for example `08h` aliases
`00h` and `30h` aliases `10h`. A4 distinguishes disk ports from console ports.
All address bits remain connected for memory access.

### Terminal ports

`IN 00h` returns the next input byte (zero if empty); `OUT 00h` sends output.
`IN 01h` reports bit 0 = receive ready, bit 1 = transmit room or disconnected,
bit 7 = transport connected. Transmit room means at least 128 bytes are free:
one reply lets BIOS CONOUT send 64 characters without reading the port again,
and the BIOS copy in each bank can hold one such grant. A program that writes
port `00h` directly must read bit 1 before every byte. See [terminal routing](operation.md#62-terminal-io-over-pico-websocket).

See the [disk record protocol](../implementation/phase-9-flash-storage.md#flash-disk-image-loader-final-phase-9-integration).
BIOS reports cold entry (`B0h`) and CCP handoff (`C0h`) via `05h`.

## Shared service interface

### Framing and recovery

ROMLESS-SVC/1 allows one outstanding transaction at a time.

1. OUT `02h,01h` resets an unknown parser state.
2. Write the group to port `02h`.
3. Write the two-byte little-endian length to `03h`, then 1–2048 payload
   bytes, including the operation byte.
4. Poll `02h` with a client-side timeout.
5. For RESPONSE_READY, read the two-byte length and exactly that many bytes
   from `04h`. The last byte returns the channel to READY.
6. For COMPLETE, ACK with `OUT 02h,00h`. For ERROR, read the length and
   one-byte error code, then ACK. RESET if the parser is poisoned.

??? info "Status values"

    | IN 02h | Status |
    | --- | --- |
    | `00h` | READY |
    | `01h` | COMPLETE |
    | `02h` | RESPONSE_READY |
    | `03h` | COLLECTING |
    | `04h` | BUSY |
    | `FFh` | ERROR |

Command `02h` (IDENTIFY) returns `ROMLESS-SVC/1` without a request.
Text responses omit trailing NUL. RESET discards pending replies without
undoing service side effects or resetting timers. Core 1 runs the workers
asynchronously; core 0 serves the ports.

The status and error constants are in
[io_ports.h](https://github.com/gloveboxes/Z80ROMlessSBC/blob/main/src/common/include/z80sbc/io_ports.h).

### Groups and operations

All multi-byte integers are little-endian.

??? info "Service group and operation bytes"

    | Group | Operations and payloads | Result |
    | --- | --- | --- |
    | Timers `0x10` | `[0, id, duration_u32]` starts/replaces; `[1, id]` queries | COMPLETE or one byte, 1 running / 0 expired |
    | Stopwatches `0x11` | `[0, id]` resets; `[1, id]` reads seconds; `[2, id]` reads milliseconds | COMPLETE or unsigned 32-bit elapsed count |
    | Clock `0x20` | `[0]` uptime seconds; `[1]` UTC ISO 8601; `[2]` local ISO 8601; `[3]` long local date; `[4]` DATE-style local date/time | Text |
    | Utility `0x21` | `[0]` random; `[1, selector]` system info; `[2, 0xA5]` confirmed reboot; `[3]` version; `[4, state]` set onboard LED; `[5]` read LED state | Two random bytes, text, COMPLETE, or one LED-state byte |
    | Environment `0x30` | Operations below | Text or COMPLETE |
    | Weather `0x40` | `[0, field_id]` reads text; `[1]` reads status | Cached weather |
    | Chat `0x50` | Reset/append/submit/status/chunk operations below | Streaming Ollama |
    | Sense HAT `0x60` | Recognized group without a Pico driver | UNAVAILABLE |
    | HTTP(S) `0x70` | `[1, name...]` open; `[3]` read; `[4]` close | COMPLETE or `[state, up to 256 file bytes]`; [details](#http-and-https-file-transfer) |

Phase 10 provides network services. Phase 9 reports weather/chat unavailable
and HTTP transfer errors. Sense HAT and the ESP32 interrupt-timer interface
are unavailable on this board.

## Independent timer port

Four countdown timers (0–2: 0–65,535 ms, 3: 0–255 whole seconds) and three
stopwatches (0–2) are shared with groups `10h` and `11h`. Port `17h` works
independently even while a shared transaction is BUSY.

??? info "Timer port commands"

    | OUT command | Subsequent transfers |
    | --- | --- |
    | `0x00` | Reset only this parser; running timers remain unchanged |
    | `0x10`-`0x12` | Two OUT bytes, low then high: start millisecond timer 0-2 |
    | `0x13` | One OUT byte: start whole-second timer 3 |
    | `0x20`-`0x23` | IN returns selected timer's running flag |
    | `0x30` | IN returns running bitmask, bits 0-3 |
    | `0x40`-`0x42` | Reset stopwatch 0-2 |
    | `0x50`-`0x52` | Four IN bytes: latched stopwatch seconds, little-endian |
    | `0x60`-`0x62` | Four IN bytes: latched stopwatch milliseconds, little-endian |

Timer 3 starts at the current whole-second boundary. Stopwatch reads latch
32-bit counts and leave the stopwatch running. Recover parser errors with
IN `17h`, then OUT `17h,00h`.

## Clock and utility services

Phase 10 synchronizes time through SNTP. Calendar calls return
CLOCK_UNSYNCED until synchronization; uptime and timers work offline.
Set POSIX timezone syntax through ENV, for example `TZ=AEST-10` (UTC+10).

Utility selectors 0–3 return hostname, Wi-Fi IPv4 address, board ID and
configured Z80 clock in whole MHz. Reboot requires confirmation byte
`A5h` and a successful disk flush. Onboard LED operations use core 1.

## HTTP and HTTPS file transfer

Set `HTTP_BASE_URL` in SETTINGS or ENV and run `FT -G FILE.TXT` for text or
`FT -GB APP.COM` for binary. Full URLs work without a base. HTTPS requires
synchronized time and a trusted certificate and hostname.

Group `70h` accepts:

??? info "HTTP request bytes"

    | Request payload | Result |
    | --- | --- |
    | `[1, filename/URL bytes]` | Open/replace the session; COMPLETE, then ACK |
    | `[3]` | BUSY until a chunk or EOF; RESPONSE_READY with `[state, file bytes...]` |
    | `[4]` | Cancel/close; COMPLETE, then ACK |

Names are 1–767 bytes without NUL. Responses contain state (0 more, 2 EOF)
plus up to 256 bytes. Drain each response completely before the next
request. Open/close replaces the session; shared RESET cancels a pending
read. Downloads stream on core 1 with a 30-second network stall timeout.

## CHAT application: Ollama

CHAT uses group `50h` for streaming replies from a local Ollama server.
The application owns JSON, history and its system prompt.

??? info "Chat request bytes"

    | Payload | Result |
    | --- | --- |
    | `[0]` | Cancel any previous request and clear request assembly; COMPLETE |
    | `[1, json_bytes...]` | Append 1-2047 bytes; COMPLETE, or explicit CAPACITY/BUSY/invalid-input error |
    | `[2]` | Cancel the connection and clear queued response/error text; COMPLETE; assembled request is retained |
    | `[3]` | Submit the assembled request asynchronously; COMPLETE, or BUSY/empty-request error |
    | `[4]` | One status byte: `0` EOF, `1` WAITING, `2` DATA_READY, `3` FAILED |
    | `[5, maximum_u16]` | `[status, count_u16, text_bytes...]`, with status **after** removing the returned bytes |
    | `[6]` | Start asynchronous model discovery using `CHAT_SERVER_IP`; returns BUSY if chat or discovery is active |
    | `[7]` | `[state, truncated, text...]`; state 0 idle, 1 waiting, 2 ready, 3 failed. Text is comma-separated model names when ready or a diagnostic on failure |

Requests assemble up to 8,191 bytes; each chunk read requests 1–2,045 bytes.
Core 1 streams through a 4 KiB response ring, with a 120-second deadline.
Errors appear as text followed by FAILED. Operation 0 cancels and clears
the request; operation 2 cancels while retaining the assembled request.

### Ollama configuration

Run `C:SETTINGS`, choose option 3 for the server IPv4 address and option 4
to discover/select a model. Alternatively use **Ctrl-] c → 3 Ollama chat**.

| ENV key | Example |
| --- | --- |
| `CHAT_SERVER_IP` | `192.168.1.26` |
| `CHAT_MODEL` | `phi4-mini:3.8b` |
| `CHAT_MAX_TOKENS` | `1024` |
| `CHAT_TEMPERATURE` | `0.7` |

Ollama uses HTTP on port 11434; keep it on a trusted LAN. Restart CHAT to
apply changes to model or generation settings.

## OpenWeatherMap weather

Group `40h` returns cached data. Operation `[1]` reports 0 NONE, 1 FETCHING,
2 READY or 3 ERROR; `[0, field_id]` returns text.

??? info "Weather field identifiers"

    | Field | Text |
    | ---: | --- |
    | 0 | City |
    | 1 / 2 | Current condition / description |
    | 3 / 13 | Current temperature / feels-like temperature |
    | 4 / 5 | Humidity percent / wind speed |
    | 6 / 7 | Forecast condition / description |
    | 8 / 14 | Forecast temperature / feels-like temperature |
    | 9 | First forecast block time, as supplied by OWM in UTC |
    | 10 | Seconds since the last successful current-data refresh |
    | 11 | Temperature units: `C`, `F`, or `K` |
    | 12 | Last error or forecast warning; empty after a fully successful refresh |

Configure `OWM_KEY`, `OWM_LOCATION` and `OWM_UNITS` in SETTINGS or ENV.
Units are metric (default), imperial or standard. Keys and locations
allow 40 and 64 bytes respectively. Use ENV literal insertion
(`-I`) for locations containing arithmetic characters.

Core 1 fetches over verified HTTPS after Wi-Fi/SNTP and refreshes every
20 minutes. A failed fetch retains cached data and reports its age/error.

## Persistent environment API

ENV stores up to 128 case-insensitive keys (1–16 bytes) with values of
0–255 bytes, within a 3,840-byte snapshot. Each successful mutation is
durable; empty and absent values are distinct.

Group `30h` supports:

??? info "ENV operation bytes"

    | Operation | Payload | Result |
    | --- | --- | --- |
    | 0 reset / 1 initialize | `[operation]` | COMPLETE |
    | 2 get | `[2, key_length_u8, key_bytes]` | Value text |
    | 3 set | `[3, key_length_u8, key_bytes, value_length_u16, value_bytes]` | COMPLETE, durable before success |
    | 4 delete | `[4, key_length_u8, key_bytes]` | COMPLETE or NOT_FOUND |
    | 5 list | `[5]` | `KEY=VALUE` lines with CRLF |
    | 6 count | `[6]` | Decimal count text |
    | 7 clear | `[7]` | COMPLETE, durable before success |
    | 8 exists | `[8, key_length_u8, key_bytes]` | COMPLETE or NOT_FOUND |
    | 9 execute ENV command | `[9, command_text]`, at most 511 command bytes | Text |

The ENV command parser supports assignment, listing, deletion, numeric
arithmetic and literal insertion. Run `ENV -H` in CP/M for usage.

Two CRC-checked 4 KiB snapshots at `1FE000h` and `1FF000h` alternate;
the header is committed last. Flash programming uses the bus-grant and
multicore lockout protocol. Unchanged values skip writes. ENV is plaintext.

!!! warning "Preserving settings"
    Firmware-only and exact boot-package updates preserve ENV. Full-flash
    provisioning, mass erase and padded boot-partition writes erase it.

## Speaker port

Port `15h` forwards packets to the Stage 11 ATtiny85 sound engine via the
[shared I2C bus](../implementation/phase-10-websocket.md#attiny85-speaker).
Games use the `snd_*` API; the ATtiny85 generates the sound independently.

| Transfer | Meaning |
| --- | --- |
| IN | Abort partial packet; read next status byte (then `FFh`) |
| OUT packet | Submit a sound |
| OUT `00h` between packets | Request 19-byte status snapshot |

Start every request with IN `15h` to serialize packets. The four-packet
bridge queue feeds the two-sound playback queue. Refused or overflowing
commands are counted as drops; I2C or protocol failure disables sound until
reboot. See [SOUND](https://github.com/gloveboxes/Z80ROMlessSBC/tree/main/examples/SOUND).

## LED display port

Port `16h` drives the optional
[HT16K33 display](../implementation/phase-10-websocket.md#ht16k33-led-display).
Applications use the `led_*` API in `DXSVC.H`.

| Transfer | Meaning |
| --- | --- |
| IN | Restart framing; returns 1 if a display answered at startup, otherwise 0 |
| OUT `[1, value_i16]` | Decimal -999 to 9999, right aligned |
| OUT `[2, value_u16]` | Four hexadecimal digits |
| OUT `[3, four ASCII bytes]` | Text; bit 7 lights that character's decimal point |
| OUT `[4, level_u8]` | Brightness 0 to 15 |

Words are little-endian. Writes never wait for the display: the newest value
replaces one not yet shown. Out-of-range values, and all writes with no display
attached, are ignored.

## Maintained implementation

- [Port framing and timers](https://github.com/gloveboxes/Z80ROMlessSBC/blob/main/src/common/io_ports.c),
  [service worker](https://github.com/gloveboxes/Z80ROMlessSBC/blob/main/src/common/io_service.c)
- [Clock and utilities](https://github.com/gloveboxes/Z80ROMlessSBC/blob/main/src/common/io_service_platform.c),
  [ENV store](https://github.com/gloveboxes/Z80ROMlessSBC/blob/main/src/common/environment_store.c)
- [Source index](../reference/source-index.md) for network and storage modules.
