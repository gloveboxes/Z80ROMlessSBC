# Phase 10 - WebSocket Terminal Console

<div data-checklist="phase-10" data-checklist-label="Phase 10" markdown="1">

**Goal:** use CP/M in a web browser over the Pico 2 W's Wi-Fi. USB remains the fallback terminal.

<button type="button" class="md-button" data-checklist-clear hidden>Clear checklist</button>
<p data-checklist-status role="status" aria-live="polite"></p>

- <input type="checkbox" data-checklist-id="prerequisite" aria-label="Phase 9 passed"> **Start here:** complete the [Phase 9 automatic CP/M loader](phase-9-flash-storage.md).
- **Clocks** — choose a [firmware target](../system/firmware-build.md#phase-10-pio-banking)
  for stable 20 MHz breadboard operation or stable overclocked 30 MHz
  SMT PCB operation. Both use the same BIOS and disk layout. See
  [frequency qualification](frequency-qualification.md) for testing a new assembly.
- **Hardware:** onboard Wi-Fi, the [3.3 V SSD1315 status OLED](#ssd1315-status-oled)
  and optional [ATtiny85 speaker](#attiny85-speaker) and
  [HT16K33 LED display](#ht16k33-led-display).

## First connection and Wi-Fi setup

See [shared application disks](../system/firmware-build.md#shared-application-disks)
to rebuild the apps from the submodule before deploying the disks.

### 1. Deploy Phase 10

!!! warning "Before any update"
    Save CP/M work. Apply external **+5 V before USB** and keep it applied.
    Never power the populated board from USB alone. Disk updates overwrite
    selected drives **without backups**.

Choose the matching firmware, CP/M system or disk operation
from the [task catalog](../agent-skills-and-tasks.md#vs-code-tasks). Firmware and
disk operations force-update without a previous-firmware handshake. They verify
written bytes and request reboot. Disk operations do not rebuild firmware or
applications; install updated applications into the source disk first.

<input type="checkbox" data-checklist-id="firmware-first-connection" aria-label="Phase 10 built and provisioned"> Phase 10 firmware deployed.

??? example "First checkout or manual build"

    Initialize the WebSocket submodule before building or running the firmware task:

    ```sh
    git submodule update --init --recursive
    cmake -S . -B build -G Ninja -DPICO_BOARD=pico2_w
    cmake --build build --target z80_stage10_websocket_terminal \
      z80_stage10_websocket_terminal_10mhz \
      z80_stage10_websocket_terminal_30mhz -j
    ```

    Output: one UF2 per target in `build/src/stage10_websocket_terminal/`.
    These commands build only; they do not deploy. Flash verification proves
    written bytes, not a successful CP/M boot.

### 2. Set up Wi-Fi

**Without a USB serial session:** If no Wi-Fi SSID is stored, the Pico starts
the **Z80-Nexus-Setup** access point a few seconds after CP/M starts. The OLED
shows the setup network and its IP address while the portal is active. Join
the network and open the sign-in prompt, or go to **`http://192.168.4.1/`**.
Enter the 2.4 GHz network name and password, use **Show password** to check
your entry, then select **Save and connect**. The Pico
stores both values in ENV, closes the setup network and joins your Wi-Fi
without rebooting. Rejoin your Wi-Fi and find the Pico's IP in the router's
device list. Incorrect saved credentials do not reopen the portal; correct
them over USB.

!!! warning "Use the portal in a trusted location"
    The setup network is open and the form uses unencrypted HTTP. Use USB
    instead if nearby devices must not be able to see your credentials.
    Opening a USB serial session closes the setup network; a USB power
    connection by itself does not.

**Over USB:**

1. Open the USB terminal. CP/M starts without waiting for Wi-Fi or a browser.
2. Press **Ctrl-] c** to open configuration. Missing/invalid Wi-Fi credentials open it automatically.
3. Select **1 - Wi-Fi**, then **C**. Enter your SSID and password.
4. Press **Q** to return to the main menu, then **Q** again to exit.

**Saved changes trigger a safe reboot.** No changes means no reboot.
A storage error cancels reboot and is reported. Save application work first:
flushing disks cannot save unsaved application RAM.

### 3. Open the browser terminal

1. Find the Pico's address in your router's device list, or press **Ctrl-] s** on USB.
2. Open **`http://<pico-ip>/`**. HTTP and WebSocket share default port **80**.
3. Press **Enter** for a fresh CP/M prompt, then try `DIR`.

- <input type="checkbox" data-checklist-id="conditional-network-diagnosis" aria-label="Network address verified"> Pico address verified and terminal page opened.
- <input type="checkbox" data-checklist-id="functional-tests-trusted-network" aria-label="Trusted local network selected"> Use a **trusted local network only**. The terminal has no authentication or TLS; never expose port 80 to the Internet.
- The browser needs Internet access on first use to load xterm.js dependencies.
- Reload the terminal page after firmware updates.

## Unified system configuration

**Ctrl-] c** opens setup over USB, even while a browser owns the terminal.
It saves the same [environment variables](#system-environment-variables) that
you can edit from CP/M with **`C:ENV`**.

| Menu | Use it for |
| --- | --- |
| **1 - Wi-Fi** | **C** sets SSID/password; **U** clears them |
| **2 - Remote filesystem** | Stores `FS_SERVER` only; remote file access is not implemented or required for Wi-Fi |
| **3 - Ollama chat** | Wizard: server IPv4 address, model picked from the server's list, token limit and temperature |
| **4 - OpenWeatherMap** | **C** sets API key, location and units |
| **5 - Timezone** | **C** sets POSIX `TZ`; for example, `AEST-10` means UTC+10 |

| Key | Action |
| --- | --- |
| **Enter** | Keep the existing value |
| **-** | Clear the value; clearing the Wi-Fi password selects an open network |
| **ESC** | Cancel the current unsaved edit |
| **S** | Show settings, with secrets masked |
| **Q** | Return to the main menu; at the main menu, exit |

**Settings persist in plaintext onboard flash, not encrypted storage.**
Passwords and API keys are hidden during entry and masked on display.

??? info "Validation, saved changes and service settings"

    - **Wi-Fi:** SSID up to 32 bytes; WPA2 password 8-63 bytes or a 64-digit hexadecimal key.
    - **Saving:** each key is atomic, but a multi-field edit is not. After a failed save, reopen setup and retry affected fields. Unrelated keys are preserved.
    - **Disconnect:** unsaved edits are discarded; saved edits still require reboot when exiting setup. Viewing settings does not count as a change.
    - **ENV:** values are stored literally. Network ENV edits apply on reboot or setup reload; saved Wi-Fi edits can reconnect immediately.
    - **Chat:** enter the Ollama server's IPv4 address (port 11434); the wizard then lists its models. Saving chat settings needs no reboot. See [CHAT configuration](../system/io-ports.md#chat-application-ollama).
    - **Weather:** location can be `Sydney,AU` or `lat=-33.8&lon=151.2`; units are `metric`, `imperial` or `standard`.
    - **Timezone:** empty means UTC; `AEST-10AEDT,M10.1.0,M4.1.0/3` includes daylight saving. Use `TZ`, not `UTC_OFFSET`.

## Troubleshooting

| Symptom | Check or action |
| --- | --- |
| No Pico address | **Ctrl-] s** shows `ip=unavailable`; check Wi-Fi settings. USB prints why a join failed, such as a rejected password or missing network. A join times out after 30 seconds and retries after 5 seconds. |
| Page opens, but no prompt | Press **Enter**. Old output is not replayed to a new browser. |
| CP/M still does not respond | Use **Ctrl-] s** to inspect boot evidence, disk errors, queue drops and browser ownership. A working web page does not prove Z80 operation. |
| USB ignores normal typing | A browser owns CP/M. Close it to return to USB; USB supervisor commands still work. |
| Previous browser disconnects when another connects | Last connection wins: the new browser owns the terminal and the previous socket is disconnected. |
| Browser disappears | USB ownership returns on disconnect/Wi-Fi loss, or after three consecutive missed pongs; pings are sent every 30 seconds. The Z80 keeps running. |
| Wrong address | Use the Pico's address, not `FS_SERVER`. HTTP/WebSocket use default port 80; `?altair=<pico-ip>` changes the host only. |
| Configuration save fails | Reopen **Ctrl-] c**, inspect saved values and retry affected fields. |

<input type="checkbox" data-checklist-id="conditional-boot-diagnosis" aria-label="Boot and network failures distinguished"> Confirm boot and network faults separately.

**Ctrl-] s** also shows uptime, reset causes and OLED status without injecting
periodic diagnostics into CP/M output.

## SSD1315 status OLED

The 0.91-inch, monochrome 128x32 I2C OLED shows two status dots at the
top-right, followed by uptime and Wi-Fi signal strength, Wi-Fi network name,
and IP address.

- **Heartbeat:** the rightmost 2x2 dot toggles once per second while the Z80
  runs. It shows display-service activity, not CP/M application health or a
  latency measurement.
- **Web terminal:** the 2x2 dot to the left blinks with the heartbeat while a
  browser owns the web terminal. The display reads the console router's
  connected flag only on lit ticks, so a connect or disconnect shows within
  two seconds.
- **Uptime:** the first text line starts at the left edge with `UP: HH:MM`
  for the first day (up to `UP: 23:59`), then days, for example
  `UP: 4d 05:23`. The uptime is redrawn once per uptime minute; only changed
  column spans are sent. The default HTTP port needs no display label.
  The `UP:` label fits throughout the 64-bit microsecond range.
- **Wi-Fi signal:** up to four bars, rising in two-pixel steps from the uptime
  baseline and aligned to the right.
  Core 1 reads RSSI on connection and every 15 seconds. The display changes
  the bars only when the level changes: four at -50 dBm or stronger, three
  at -60 dBm or stronger, two at -70 dBm or stronger, and one below -70 dBm.
  The bars are blank when disconnected or if RSSI is unavailable.
- **Wi-Fi network:** `ID: ` followed by up to 18 characters of the connected
  network name. This line is blank when disconnected.
- **IP address:** `IP: 192.168.1.10`, checked once per second through a lock-free
  change counter and redrawn only when the address changes. With no address it
  shows `IP: OFFLINE`.

The boot, Wi-Fi setup and status screens use the same 5x7 font. A full IPv4
address fits on one line with its `IP:` label.

Contrast is reduced to `0x40` from the controller's `0x7f` reset level to slow
burn-in of the static layout. The display holds its last image while the
supervisor stops the Z80, loads SRAM or pauses storage work.

| OLED marking | Pico connection | J2 pin |
| --- | --- | --- |
| VCC | 3V3, physical pin 36 | 3 |
| GND | Common GND | 4 |
| SCK (I2C SCL) | GP26, physical pin 31 | 2 |
| SDA | GP22, physical pin 29 | 1 |

Follow the module's printed labels, not connector order; the module prints
`SCK` for the I2C clock. **Small I2C OLED modules do not share a pin order:**
this module starts `GND, VCC`, while many others start `VCC, GND`. Swapping
them reverses the supply and the display does not answer its address. The
external module is schematic **A2**, with no PCB
footprint. The module carries its own 3.3 V regulator and 4.7 kOhm I2C
pull-ups, which must go to 3.3 V, never 5 V: with the module powered, check
that SDA and SCK idle no higher than 3.3 V before connecting them to the Pico.
Powered from J2's 3.3 V, the module shares the Pico regulator's remaining
current budget. Disconnect power safely before rewiring. PCB migration remains
deferred.

[oled_display.cpp](https://github.com/gloveboxes/Z80ROMlessSBC/blob/main/src/stage10_websocket_terminal/oled_display.cpp)
runs on core 0 after speaker service and scans only `0x3c` and `0x3d`; this
module answers at `0x3c`. Do not attach another device at either address. The
SSD1315 uses the SSD1306 command set: initialization selects a 32-row
multiplex, sequential COM pins and the internal charge pump. The panel stays
off until all four initial RAM pages have been acknowledged.

Before SRAM loading and verification, core 0 initializes the OLED and sends a
centered **BOOTING** heading with **Z80 | CPM | 128K** beneath it. The bottom
line shows load and verify progress for each SRAM bank: bank 0 every 4 KiB, for
example `LOAD B0 12/64K`, then bank 1 every 1 KiB, for example `VERIFY B1  8/9K`. Each step completes one short write of the
changed columns before loading continues. The IP/uptime display returns when
loading finishes. An absent or failed OLED does not prevent boot.

If either bank fails to load, the Z80 stays in reset. The heading becomes
**BOOT FAILED** and the bottom line gives the reason until reboot, for example
`VERIFY B0 @1A2F` (the failing address), `B1 MEMORY FAULT` or `BAD BOOT IMAGE`.
USB serial has the full details.

Two persistent 512-byte bitmaps hold desired and confirmed pixels. Uptime and
signal strength occupy pages 0-1, the network name page 2, and the IP address
page 3. The cached IP field is
not rasterized on every tick, and only a changed field's pages are compared;
each dirty page sends only its first-to-last changed column span. Each page is
**one I2C transaction**: three `Co=1` control/command pairs set the page and
column, then a `0x40` control byte starts the pixel data. A tick with no change
reads only the address-change counter, taking no lock and copying no text, and
sends only the heartbeat: one 9-byte transaction
carrying **two pixel-data bytes** (13 bytes carrying six when the web-terminal
dot also changes). The dots sit in rows 0-1, above the
uptime field, and change only their own pixel bits. When a page completes, the next page
starts in the same core-0 pass. Core 0 owns the I2C bus, so display work never
waits on network or flash work; it adds only a bounded check to the main loop
and no work to the Z80 I/O path.

The service code is kept short on core 0. The display and I2C service paths run
from RAM, so an XIP cache miss never lengthens a pass. An idle pass makes one
32-bit timer read (the speaker makes none) and returns. Glyphs are pre-scaled
column masks that are shifted and OR-ed into two pages, fields clear with masked
word writes, and numbers are formatted by hand. Uptime counts ticks, so the
64-bit division runs only when the clock resynchronises. A page's changed
column range is found once, four bytes at a time, when it is rendered. The I2C
transfer configures its DMA channels once, starts with four register writes,
checks only the RX channel and verifies every ACK with one OR-accumulated word.

Every display write, from the address scan through page data, is asynchronous:
it starts the transmit and receive DMA channels and returns, and a later pass
collects the result without waiting. The CPU never writes the PIO FIFO. On the
idle passes between ticks, which are almost every core-1 pass, the service
reads the RAM-resident timer once and returns; it makes no transport call,
takes no lock and publishes no status. The network side likewise compares the
binary IPv4 address each second and formats text only when it changes.

New transactions require a running CPU and no flash pause. An in-flight
transfer is drained through STOP while paused, but further pages wait until
updates are allowed. Missed ticks coalesce to the current status; the service
does not queue a catch-up burst. **Ctrl-] s** reports the OLED address, baud,
fault, and transfers without periodic terminal logging.
`transfers` counts acknowledged I2C transactions.

??? info "PIO/DMA I2C transport and host test"

    [display_i2c.cpp](https://github.com/gloveboxes/Z80ROMlessSBC/blob/main/src/stage10_websocket_terminal/display_i2c.cpp)
    owns one PIO0 state machine and one TX/RX DMA pair. One DMA channel feeds
    encoded command words to PIO; the second collects each byte ACK and the
    final STOP result. No heap allocation, DMA interrupt, per-byte CPU service
    or busy-wait is used. A new transaction cannot start, and the persistent
    command/result buffers cannot be reused, until the owning service consumes the
    completion result. TX completion alone does not confirm STOP; RX must also
    finish and contain the STOP result.

    A display NACK disables the OLED and records the error. Unavailable PIO/DMA
    resources, missing ACK/STOP results, or a DMA timeout also release the
    state machine, DMA channels and pins. The timeout is 5 ms plus 120 us per
    byte, several times the 400 kHz byte time, so slave clock stretching and a full
    135-byte page transaction fit.
    No Z80 bus GPIO or core-0 handshake is used.

    [display_i2c.pio](https://github.com/gloveboxes/Z80ROMlessSBC/blob/main/src/stage10_websocket_terminal/display_i2c.pio)
    uses open-drain pins with clock stretching. The bus has one fixed rate,
    400 kHz Fast-mode, for the OLED and the speaker. Each data bit uses seven
    PIO cycles LOW and five HIGH, giving nominal 1.46 us LOW and 1.04 us HIGH.
    Verify rise time at the module is at most 300 ns with the fitted pull-ups
    and wiring.

    ```sh
    cmake --build build/host-control --target oled_display_test -j
    ctest --test-dir build/host-control --output-on-failure -R '^oled_pio_SSD1315$'
    ```

    Native tests execute the assembled PIO program and verify both scanned
    addresses, the 400 kHz data-bit rate, Fast-mode SCL HIGH/LOW and bus-free
    timing, the 128x32 initialization
    (multiplex, COM pins, charge pump, contrast), initial RAM writes before
    display-on, single-transaction page writes, same-pass chaining, cached IP
    rendering, the idle fast path (one timer read, no lock, no status
    re-publish), counter-gated address reads, exact two-byte heartbeat writes that preserve neighbouring
    pixels and survive uptime redraws, the web-terminal dot (one-write
    blinking, lit-tick-only browser reads, disconnect clearing and pause),
    full-width uptime formatting, minute-only uptime writes limited to
    pages 0-1, the longest IPv4 address, pause gating, NACKs on every byte
    of a maximum-length write, and transport timeout/resource failures with
    cleanup.

    On the bench, this SSD1315 module answered at `0x3c`, completed
    initialization and every page write, and displayed the IP address and
    uptime. Host tests do not qualify physical waveform margins, module
    electrical compatibility, or core-0 latency.

## ATtiny85 speaker

The optional Stage 11 ATtiny85 sound engine shares the OLED bus at 7-bit
address **0x42** and generates tones on PB1 independently of the Pico and Z80.
For the onboard circuit, see [SMT speaker assembly](../pcb/smt-design-considerations.md#onboard-speaker).

For a wired speaker module, disconnect all power before connecting the
programmed ATtiny85 DIP-8.

| ATtiny85 pin | Connection |
| --- | --- |
| 1 / PB5 RESET | 10 kohm pull-up to 3.3 V |
| 4 / GND | SBC common ground |
| 5 / PB0 SDA | GP22 (Pico physical 29), OLED SDA / J2 pin 1 |
| 6 / PB1 OC1A | Through 220 ohms to the 2N3904 base |
| 7 / PB2 SCL | GP26 (Pico physical 31), OLED SCL / J2 pin 2 |
| 8 / VCC | Pico 3V3(OUT); 100 nF bypass to pin 4 close to the chip |

Leave PB3/PB4 unconnected. Use **3.3 V power and SDA/SCL pull-ups only**.
The OLED module provides bus pull-ups; if absent, fit 4.7 kohm from each bus
line to 3.3 V. Do not copy the standalone test's GP20/GP21 assignment: those
are Z80 address inputs on the SBC. Connect PB1 only to the control input of the 3.3 V
[Stage 11 speaker driver](https://github.com/gloveboxes/Z80ROMlessSBC/blob/main/src/stage11_extension_board/test_ATTiny85/README.md#current-limited-dynamic-speaker-driver)
with the 47 ohm series resistor, volume pot and UF4004 flyback diode.
Restore SBC power with
external +5 V first and USB second; disconnect USB first.

At supervisor startup, after the clock and core 1 readiness checks, core 0
probes `0x42` for a matching protocol status and queues a cheerful C6-E6-G6-C7
chime. The bounded probe and command transfer finish before SRAM loading;
on NACK, the startup presence probe retries every 5 ms for up to 250 ms so a
controller still starting after power-on can respond. A ready controller needs
no fixed delay. If it stays absent, a diagnostic reports the skipped chime and
boot continues. PLAY commands are sent once. The ATtiny85 times playback
independently during loading. The chime plays once
per supervisor boot. After a successful Z80 clock/reset start, core 0 probes
again and queues two 1760 Hz, 80 ms pips with 500 ms of silence between them.
The pips follow any chime still playing. Both cues have priority zero so
application sounds can replace them. An absent controller skips the cue
without preventing boot; there is no idle polling. This detects the ATtiny85, not the physical speaker
connection.

The [speaker bridge](https://github.com/gloveboxes/Z80ROMlessSBC/blob/main/src/stage10_websocket_terminal/speaker_io.cpp)
implements [port `0x15`](../system/io-ports.md#speaker-port) with unchanged
DXSVC packets. Core 0 collects bounded packets and reads latched RAM snapshots.
Core 0 owns every I2C operation, for the speaker and the OLED. Commands are
fire and forget: each is written once, with no read-back, retry or fault, and
writes are paced 500 µs apart because the ATtiny85 has a single command slot.
A command it refuses (NACK) or that finds the bridge queue full is dropped and
counted. A status request reads the device, re-reading while a command is still
pending, and releases the waiting Z80 IN with that status. The transfers are PIO and
DMA, so runtime service is nonblocking, and core 1's network and flash work cannot
delay a deferred reply. PIO keeps WAIT asserted while the reply is outstanding. A reply
still outstanding after 100 ms is released with an invalid status and sound is
disabled with a `[speaker] FAIL: bridge service stalled` message, well inside
the 500 ms I/O watchdog.

The bus uses one shared PIO0 state machine and TX/RX DMA pair, with no IRQ
flags. Its 26 instructions fit beside the four-instruction Z80 clock.
OLED and speaker transfers both run at 400 kHz with slave clock stretching. Each service consumes only its own transfer completion,
and bus buffers remain owned through STOP. Pending speaker work drains
before a stop is accepted. Core 0 keeps servicing the speaker and the
deferred IN reply while it waits for BUSACK; without that, a disk flush could
wait on a Z80 cycle held for a reply that nothing was completing. A flush
that locks core 0 out extends the transfer's deadline by the time lost. No device scan or periodic sound poll
runs when sound is unused; a missing speaker does not prevent CP/M or OLED use.

Build the Phase 10 target, then use the normal authorized firmware and disk
deployment procedures. `C:SOUND` exercises all primitives, 63 presets and
feedback through the same SDK used in the emulator. **Ctrl-] s** reports
speaker fault, transfer and dropped-command counts. A bus failure, protocol
mismatch or stalled bridge disables sound with an explicit diagnostic; restart
firmware after correcting the fault.

Native tests execute the PIO instructions (read ACK/NACK, timing and clock
stretching), exercise bridge packets against the real ATtiny85 engine, and
check deferred replies, queue bounds, snapshot consistency, bus sharing and
flash-pause routing. These are host results: shared-bus electrical margins,
audible playback and Z80 wait latency require bench validation.

## HT16K33 LED display

An optional 0.54-inch, four-character, 14-segment HT16K33 backpack shares the
OLED bus at 7-bit address **0x70** (all address jumpers open). The module uses
the HT16K33-compatible VK16K33 controller, which supports 3.3 V operation.
Every Phase 10 target includes the driver.

| Backpack marking | Connection |
| --- | --- |
| VCC | 3.3 V, J2 pin 3 |
| GND | Common GND, J2 pin 4 |
| SDA | GP22, J2 pin 1 |
| SCL | GP26, J2 pin 2 |

Follow the printed labels. Use **3.3 V only**: the backpack's pull-ups go to
its supply, and GP26 is not 5 V tolerant. If the module has a separate I2C
voltage pin, connect it to 3.3 V as well.

At startup core 0 probes the display up to five times over 20 ms. If it does not
answer, its port writes and service passes return immediately until reboot.
It stays blank until an application writes to it.

[led_display.cpp](https://github.com/gloveboxes/Z80ROMlessSBC/blob/main/src/stage10_websocket_terminal/led_display.cpp) collects
[port `16h`](../system/io-ports.md#led-display-port) packets in the PIO
interrupt, which only stores the newest value. The core 0 main loop converts it
and starts one 9-byte DMA transfer when the bus is free, at most every 10 ms.
Unchanged values are not resent. The runtime code and font run from SRAM.
**Ctrl-] s** reports presence, transfers and dropped updates.

## Network time and CLOCK services

- Wi-Fi enables automatic time sync with `pool.ntp.org`; until then, calendar queries return `CLOCK_UNSYNCED`.
- Set `TZ` to `AEST-10` for UTC+10 without daylight saving. Use the USB menu or [C:ENV literal insert](#update-from-cpm). Direct ENV changes apply on the next request; empty means UTC.
- Look up [time-zone abbreviations and UTC offsets on Wikipedia](https://en.wikipedia.org/wiki/List_of_time_zone_abbreviations), or use this [city-to-POSIX TZ lookup](https://github.com/nayarsystems/posix_tz_db/blob/master/zones.csv) for complete rules. Enter the **POSIX string**, not the city name; its offset sign is reversed (`-10` means UTC+10).

<span id="openweathermap-weather"></span>

## System environment variables

**One settings store, three ways to edit it:**

- **USB configuration:** press **Ctrl-] c** and choose a menu. It validates and saves the ENV values below.
- **CP/M settings:** run **`C:SETTINGS`** for validated Wi-Fi, Ollama, weather, timezone and `FT` base URL settings. Secrets are masked. Select **12. Reboot system** and confirm to apply Wi-Fi changes.
- **CP/M command line:** run **`C:ENV`** to list settings, or **`C:ENV NAME=VALUE`** to update one.

| Used by | ENV variables | Purpose / values |
| --- | --- | --- |
| Wi-Fi | `WIFI_SSID`, `WIFI_PASSWORD` | Network name and password; empty password selects an open network |
| Remote filesystem | `FS_SERVER` | Server IPv4 address; stored only, remote file access is not implemented |
| Ollama chat | `CHAT_SERVER_IP`, `CHAT_MODEL`, `CHAT_MAX_TOKENS`, `CHAT_TEMPERATURE` | Server IPv4 address, model name, positive token limit and temperature `0`-`2` or `default`; the USB menu offers `2048` and `0.5` when unset |
| Weather | `OWM_KEY`, `OWM_LOCATION`, `OWM_UNITS` | API key, city/country or coordinates, and `metric` (default), `imperial` or `standard` |
| Local time | `TZ` | [POSIX timezone string](#network-time-and-clock-services); empty means UTC |

### Update from CP/M

In **`C:SETTINGS`**, **5. Maximum reply tokens** accepts `1`-`4096`.

In **`C:SETTINGS`**, select **9. Weather units**. If unset, choose `metric`,
`imperial` or `standard` from the numbered list, or select **0** to leave it unset.

For **10. Timezone**, enter `+0` for UTC or a signed offset such as `+11`
or `-03:30`. Fixed offsets do not adjust for daylight saving. For
daylight saving, enter a complete POSIX timezone string instead.
SETTINGS displays the saved value in POSIX form: `+11` is shown as `UTC-11`.

```text
C:ENV -H
C:ENV OWM_UNITS
C:ENV OWM_UNITS=metric
```

These show help, read one value and update it. **ENV listings may reveal
passwords and API keys.** Both interfaces save to plaintext onboard flash.

**Values containing `+` or `-`:** prefer the USB menu, which saves literal
text. The ENV app can interpret ordinary assignments as arithmetic. Use
`C:ENV -I NAME=VALUE` for a literal insert; if the key already exists, delete
it first with `C:ENV -D NAME`. This matters for keys, model names, coordinates
and timezone rules.

### When changes take effect

- **USB menu:** exiting after saved changes safely reboots; save CP/M work first.
- **C:ENV Wi-Fi settings:** reboot or reload the configuration shell.
- **C:ENV timezone/weather:** timezone applies on the next request; weather reloads on the ENV commit, without reboot.
- **Chat settings:** `CHAT_SERVER_IP` applies on the next request; restart CHAT after changing model, token limit or temperature.

Weather needs Wi-Fi and synchronized time; missing settings do not stop CP/M.
For service-specific setup and errors, see [chat](../system/io-ports.md#chat-application-ollama),
[weather](../system/io-ports.md#openweathermap-weather) and the
[ENV command reference](../system/io-ports.md#persistent-environment-api).

## Test plan

**Tick only after recording hardware results.** A successful build or host test is not hardware qualification.

- <input type="checkbox" data-checklist-id="no-client-test" aria-label="USB fallback and headless boot tested"> **Boot:** test USB-only, then no USB/no Wi-Fi. Reconnect USB; confirm BIOS/CCP evidence and no fatal error.
- <input type="checkbox" data-checklist-id="client-status-test" aria-label="Exclusive browser routing tested"> **Ownership:** run browser `DIR`; no duplicate USB output. USB **Ctrl-] s** still works. Connect a second browser: the first disconnects and the second owns CP/M. Repeat rapidly; old input/output must not replay and late closes must not disconnect the newest browser.
- <input type="checkbox" data-checklist-id="tx-order-overflow" aria-label="Ordered output and bounded queues tested"> **Traffic:** sustain output and paste over 128 bytes. Check order, zero drops/faults and no duplicate output when ACKs pause.
- <input type="checkbox" data-checklist-id="rx-ready-controls" aria-label="CP/M keys and status tested"> **Keys:** test Ctrl+C, Ctrl+Z, Ctrl+M/Enter, ESC, arrows, Insert/Delete and Page Up/Down. Ctrl+M is carriage return. On a tablet, test the **Keys** pad: the arrows send the same WordStar cursor codes (Ctrl-E/S/D/X), held keys repeat, taps do not raise the on-screen keyboard, and the floating pad can be dragged by any non-key part of the panel and keeps its position after rotation.
- <input type="checkbox" data-checklist-id="cpm-storage-acceptance" aria-label="Combined terminal and disk operations tested"> **Disks:** repeat [Phase 9 sentinel, A-D, warm-boot and copy tests](phase-9-flash-storage.md#pass-gate) through the browser.
- <input type="checkbox" data-checklist-id="reconnect-races" aria-label="USB fallback and Wi-Fi recovery tested"> **Recovery:** disconnect browser/Wi-Fi during output and writes; verify USB fallback and no stale replay. Suspend the browser computer; verify missed-pong counting and fallback after the third consecutive missed response. Without a browser, Wi-Fi changes must preserve USB queues.
- **Settings:** with ENV readable and the SSID unset, check that USB serial
  suppresses or closes the setup AP. Close serial, join the AP and save Wi-Fi;
  verify that the AP closes, the Pico joins Wi-Fi and settings survive reboot.
  Reject invalid/overlong values, hide secrets and report failed saves.
- **Weather:** run CLOCK with Wi-Fi/time ready; verify conditions, units and forecast while typing and using disks. Drop Wi-Fi: cached values remain readable with increasing age. Test invalid/missing keys and recovery without reboot.
- **Performance:** compare CLOCK redraws and active-play BREAKOUT response. Record bytes/second, key-to-echo latency and maximum network-poll gaps during reads, cached writes and flash commits.

??? info "What host tests establish"

    - Console tests cover concurrent 256 KiB transfers, handover and queue bounds.
    - Terminal tests cover last-connection-wins takeover, stale callbacks, ordering, rejection of repeated or out-of-order frames, sequence wrap, backpressure without retransmission, cumulative ACKs, fixed and adaptive batching, consecutive compression misses and the eight-frame window.
    - With `PICO_SDK_PATH`, WebSocket tests use the actual server with fake lwIP and real Mbed TLS, including callbacks that send, close or abort and the absence of per-message heap use; weather tests also verify the firmware TLS configuration and bundled CA.
    - Weather tests cover all 15 fields, caching, cancellation, malformed responses and failures.
    - These prove software behavior, not wireless throughput or hardware latency. See [firmware testing](../system/firmware-testing.md).

## Pass gate

- <input type="checkbox" data-checklist-id="gate-responsive" aria-label="Combined Phase 10 operation qualified"> Browser remains responsive at the baseline clock.
- <input type="checkbox" data-checklist-id="gate-rx-ready" aria-label="Readable terminal status"> Status matches queued bytes and active transport.
- <input type="checkbox" data-checklist-id="gate-cpm" aria-label="CP/M acceptance passed"> Interactive commands, warm boot and A-D copies pass.
- <input type="checkbox" data-checklist-id="gate-core-ownership" aria-label="Core ownership preserved"> No HTTP, WebSocket or Wi-Fi work runs on core 0.
- <input type="checkbox" data-checklist-id="gate-counters" aria-label="No unexplained faults"> No unexplained drops, trap faults or storage errors.
- <input type="checkbox" data-checklist-id="gate-storage-final" aria-label="Storage acceptance complete"> Complete [Phase 9 final acceptance](phase-9-flash-storage.md#pass-gate).

## Core ownership and terminal routing

**Developer reference:** expand only when changing or diagnosing firmware.

??? info "Core responsibilities and terminal ownership"

    - **Core 0:** Z80 GPIO/clock/traps, journal recovery, validated SRAM loading, queued supervisor requests, shared OLED/speaker I2C and flash quiescence. No USB endpoint calls.
    - **Core 1:** USB, runtime storage, ENV, services, Wi-Fi and HTTP/WebSocket. Disk work runs before network work; networking uses `pico_cyw43_arch_lwip_poll`.
    - **Disk commits:** all core-1 disk service calls share one dirty 4 KiB block commit between CYW43 polls. The allowance renews after the poll, including when the terminal alone runs during a stop. If the radio cannot initialize, each network service attempt lets disk work progress.
    - **Queues:** 128-byte console RX, lock-free 4 KiB TX, four supervisor entries and a 4 KiB diagnostic ring (128-byte drain/pass). Short locks and atomic state publication separate cores.
    - **Ownership:** one browser replaces ordinary USB I/O; USB supervisor/setup stays available. Last connection wins: a new WebSocket disconnects the previous browser and starts a fresh protocol session. Switching transports or browsers clears queued input/output; old output and unconfirmed input are not replayed. Wi-Fi changes alone do not clear USB-owned queues.
    - **Disconnected:** output is discarded and TX-ready stays set. Intentional discards are distinct from reported queue overflows.
    - **Ports:** `0x00` data; `0x01` bit 0 RX-ready, bit 1 TX-room (at least 128 bytes free)/disconnected, bit 7 active transport. BIOS CONOUT reads it once per 64 characters. Storage/service ports and safe stop/flush are unchanged.

### Module boundaries

??? info "Which module owns what?"

    | Module | Responsibility |
    | --- | --- |
    | `wireless.c` | CYW43 start, restart and onboard LED |
    | `network_runtime.cpp` | Wi-Fi lifecycle, CYW43 polling, IPv4 publication and SNTP; no terminal queues |
    | `web_terminal.cpp` | HTTP/WebSocket sessions, heartbeat and flow control; no Wi-Fi configuration |
    | `network_services.c` | Schedules network, weather and chat services |
    | `chat.c`, `chat_stream.c`, `chat_network.cpp` | Bounded chat ABI, Ollama model listing, HTTP/SSE parsing and asynchronous TCP; core boundary is the service mailbox |
    | `terminal_queue.c` | Transport-neutral queues and ownership |
    | `usb_console.c` | Core-1 USB/alarm initialization and bounded stdout routing |

    Wi-Fi power saving is off from the first join. A lost link rejoins after
    250 ms; a failed join retries every 5 seconds. Losing only the IPv4 address
    keeps the link while DHCP recovers. A radio that stops answering commands is
    power cycled by `wireless.c`, which restores the LED. Chat never touches
    terminal queues, USB input or Z80 GPIO.

### Acknowledged terminal protocol, version 6

??? info "Protocol and buffer limits"

    Use the served browser page, not a raw-byte WebSocket client. A page
    speaking any other version is rejected. Messages start with a one-byte type
    and four-byte little-endian sequence; data sequences start at 1 and wrap
    modulo 2^32. TCP delivers every frame once and in order, so nothing is
    retransmitted: a repeated, skipped or unexpected frame is a protocol error
    that disconnects the browser.

    | Type | Direction | Sequence / payload |
    | --- | --- | --- |
    | 5 HELLO | Pico to browser | Version 6 / none |
    | 6 READY | Browser to Pico | Version 6 / none |
    | 1 OUTPUT | Pico to browser | Output sequence / 1-1024 bytes |
    | 9 OUTPUT_LZ4 | Pico to browser | Output sequence / 2-byte little-endian decoded length and independent LZ4 block |
    | 3 OUTPUT_ACK | Browser to Pico | Last consumed output sequence / none |
    | 2 INPUT | Browser to Pico | Input sequence / 1-64 bytes |
    | 4 INPUT_ACK | Pico to browser | Accepted input sequence / none |
    | 7 REBOOT | Browser to Pico | Zero / none |
    | 8 REBOOT_STATUS | Pico to browser | Status code / none |

    **Reboot Z80-Nexus:** the toolbar button asks for confirmation, then sends a control
    frame directly to the Pico supervisor, independently of CP/M input and its
    queue. The supervisor drains outstanding disk/service work, flushes storage,
    holds RESET and stops the clock, then reboots the Pico after one second.
    Terminal networking stays active while disk/application workers are paused,
    so restart and error statuses can still be delivered. Before reboot, the
    supervisor sends the restarting status and explicitly closes the WebSocket;
    this starts browser reconnection without waiting for a TCP timeout.
    Startup reloads and verifies CP/M. Wi-Fi disconnects briefly; the browser
    automatically reconnects for this operation and clears reboot progress as soon
    as the terminal handshake completes and controls are re-enabled. The supervisor
    reports CP/M ready after observing BIOS and CCP boot markers. Unsaved application data is
    lost; flushing preserves only writes already received by the Pico.

    The browser distinguishes **Waiting for Pico supervisor** (request not yet
    acknowledged) from **Flushing disks** (the supervisor has begun the stop).
    Neither message proves that flash is currently being written.

    Storage failure cancels automatic reboot. Core 0 cancels a stop/restart after
    30 seconds. Independently, core 1 expires an unfinished request after 35 seconds,
    including when core 0 stops servicing its loop. That deadline survives browser
    disconnects; retries cannot extend it. An expired request cannot later start or
    resume automatic reboot. Any orderly stop already begun remains pending.
    Timeout is retained until the board restarts; the button stays disabled so
    reconnecting cannot queue another reboot. Inspect USB supervisor status/logs
    before manual recovery. No deadline forces reset through unfinished writes.

    The browser also reports unconfirmed progress after 40 seconds, including when
    a newly opened page receives an existing request. It never resends reboot
    automatically. Ordinary disconnects still require manual connection.

    Status codes: 0 idle, 1 requested, 2 flushing, 3 restarting, 4 storage error,
    5 timeout, 6 rejected (busy/stopped/storage failure), 7 CP/M ready.
    Requests during an active reboot are idempotent. Controls require the active
    connection and completed version-6 handshake. Update firmware and any
    separately hosted terminal page together.

    - **Output:** at most eight frames (8 KiB) are in flight, within lwIP's 8 × MSS send buffer. The browser ACKs after xterm consumes bytes, with one cumulative ACK for all frames parsed in the same task. TCP owns a frame once it accepts it; the Pico holds only the next frame, which keeps filling to 1024 bytes while the window is full. An ACK frees the window and the same service pass refills it. No ACK progress for 5 minutes releases the browser.
    - **Compression:** core 1 tries LZ4 on output of at least 256 bytes and sends the block if it saves at least 16 payload bytes including its length field. The browser validates block boundaries and decodes into at most 1024 bytes before passing output to xterm. Each eligible frame gets one attempt. TCP retries reuse the compressed block or raw fallback.
      The Cortex-M33 encoder runs from Pico SRAM and reuses the 32-bit hash input for the match comparison when searching a block with 16-bit hash-table offsets.
    - **Batching:** isolated and full frames send immediately. The next partial frame has a 1 ms deadline from the last send. With `Z80_WEB_ADAPTIVE=ON` (default), a frame that grows to at least 128 bytes across multiple polls before that deadline waits for 768 bytes or 2.5 ms from the same send, whichever comes first. The next service pass sends the frame. Flash pauses may delay service. A burst is flushed once; a failed flush is retried by the transport without queueing the frames again.
    - **Input:** the browser sends one frame and waits for its ACK. ACK means queued, not executed. A frame that does not fit waits for RX space and is admitted on a later service pass; an ACK that TCP cannot take is offered again each pass. The browser caps pending input at 64 KiB, rejects an overflowing paste entirely and warns when disconnect discards input.
    - **Dispatch:** the server calls the terminal from the lwIP receive callback on core 1. Those callbacks only record state: input is queued for the Z80 at once, and every frame is sent by the service pass that follows `cyw43_arch_poll()` in the same core-1 loop. Sending from the receive path can exhaust the CYW43 driver's transmit credit while received frames are still queued in the chip, and the driver discards frames it reads while waiting for credit. Incoming messages are limited to 69 bytes; a larger one disconnects.
    - **Memory:** one 1029-byte staged frame, one 1029-byte compression buffer and an LZ4 workspace with a 1 KiB hash table; the server reuses one frame buffer and one message buffer per connection, with no heap use per message. Eight uncompressed frames use 8,264 of 11,680 TCP send-buffer bytes. Core-1 stack is 8 KiB in main RAM. These are not total memory-use measurements.
    - **Latency:** every received segment is ACKed immediately (`TF_ACK_NOW`) rather than on lwIP's 250 ms delayed-ACK timer, so a browser that coalesces small writes never holds a keystroke behind an unacknowledged frame. Nagle is disabled for sends. The page uses xterm.js 6.0.0 and renders with its WebGL addon and falls back to the DOM renderer if WebGL is unavailable or its context is lost.
    - **Cleanup:** one-second close grace; callback-safe abort also runs offline. Heartbeat pings every 30 seconds with a 20-second pong timeout; the third consecutive miss without browser activity releases ownership.

### Terminal diagnostics

??? info "Read the Ctrl-] s counters"

    | Fields | Meaning |
    | --- | --- |
    | `[web] flush_failures` | Burst flushes the transport had to retry |
    | `[web] ack_timeouts`, `pong_timeouts` | Sessions released by stalled output, and missed heartbeats |
    | `[web] last_disconnect` | Why the terminal last released the browser |
    | `[webclose] reason`, `lwip_error` | The transport's reason for the last socket close, when it gave one |
    | `[webbuf] out_frames`, `peak` | Output frames in flight and their high-water mark |
    | `[webcompression] raw`, `wire`, `frames` | Accepted original bytes, transmitted payload bytes (including decoded-length fields), compressed frame count |
    | `[webcompression] attempts`, `fallbacks` | LZ4 attempts and attempts that did not save enough bytes |
    | `[webframes] total`, `small`, `medium`, `large`, `near`, `full` | Accepted frames and counts by original size in bytes (1–255, 256–511, 512–767, 768–1023, 1024) |
    | `[webperf] compression_us`, `avg_us`, `max_us` | Cumulative, average per attempt, and maximum elapsed microseconds spent in the compressor, including fallbacks; average is 0.0 before the first attempt |
    | `[webperf] would_block`, `poll_gap_max_us` | Output enqueue attempts blocked by TCP and maximum microseconds between online CYW43 polls (includes other core-1 work) |
    | `[poll] ge5ms`, `ge10ms`, `ge50ms`, `ge100ms` | Online poll gaps at least as long as each threshold. A 100 ms gap increments all four counters. |
    | `[poll] blocks_max` | Maximum dirty disk blocks committed in one completed online poll interval since boot. Expect 1 after a disk commit and never more than 1. |
    | `[webbuf] staged` | Output bytes waiting to be framed |
    | `[consolebuf] rx`, `tx`, `peak` | Console occupancy, capacity and high-water marks |

    A full window with a rising `staged` count means the browser or network is
    slower than the Z80's output. Occupancy clears on handover; peaks survive
    it. Web and poll counters reset on reboot; cumulative 32-bit counters wrap. Console peaks reset on initialization.
    Fields are individual atomic snapshots, not one transaction.

    To check disk scheduling, compare **Ctrl-] s** reports before and after
    saving a changed file in EDIT with the browser connected. Check
    `blocks_max`, the changes in the gap counters and `poll_gap_max_us`.
    A single block can take over 100 ms to commit.

??? example "Measure terminal batching and LZ4"

    1. Build the same Stage 10 target twice with `-DZ80_WEB_ADAPTIVE=OFF` and `-DZ80_WEB_ADAPTIVE=ON`. OFF uses a fixed 1 ms deadline. Save each UF2 separately. Use the same board, clock, browser and Wi-Fi conditions.
    2. With the browser connected and output drained (`out_frames=0`, `staged=0`, console `tx=0`), record a USB **Ctrl-] s** report. Time a repeatable workload such as `TYPE` on a large text file from command submission until the prompt renders. Record another drained report in the same boot.
    3. Save just the two reports in one text file. Run `python3 scripts/measure-web-terminal.py run.txt --seconds 12.34` with the measured duration. The script subtracts cumulative counters modulo 2³². Payload excludes protocol and network headers. Poll gap peaks cover the whole boot.
    4. Compare medians of at least five runs with identical raw byte counts. Repeat for an ANSI redraw workload. Check typing separately with a high-frame-rate recording of keypress to visible echo. Check console drops, ACK timeouts, poll gaps and disk responsiveness during concurrent I/O.

## Required Integration Order

??? info "Preserve the Phase 9 startup sequence"

    1. Initialize safe GPIOs and console/control queues.
    2. Start core 1; initialize its alarm pool, USB and flash lockout.
    3. With RESET held, recover the journal, load SRAM and independently verify it.
    4. Initialize storage/service queues before enabling workers; enable the trap and selected run clock.

    Boot/core-1 failure leaves RESET asserted. Core 0 continually services flash
    ownership requests. Stop drains disk/service/provisioning work before holding
    RESET; reboot reloads CP/M. Use dedicated builds for RAM/clock qualification.

### Maintained source

Phase 10 compiles the Phase 9 application with `Z80_STAGE09_AUTOBOOT=1` and
`Z80_STAGE10_NETWORK=1`; it does not maintain a separate loader.
The [Phase 9 source layout](phase-9-flash-storage.md#maintained-source)
separates core-0 control, core-1 workers and their coordination boundary.

- [Phase 10 build configuration](https://github.com/gloveboxes/Z80ROMlessSBC/blob/main/src/stage10_websocket_terminal/CMakeLists.txt)
- [Browser page and update tool](https://github.com/gloveboxes/Z80ROMlessSBC/tree/main/src/stage10_websocket_terminal/Terminal) (CMake compresses changes automatically)
- [WebSocket server fork](https://github.com/gloveboxes/pico-ws-server) (publish submodule changes to the fork before updating the parent gitlink)

??? example "Core 0 - automatic loader and I2C scheduling"

    ```c
    {% include "../../../../src/stage09_flash_storage/core0.c" %}
    ```

??? example "Core 1 - USB, storage and network scheduling"

    ```c
    {% include "../../../../src/stage09_flash_storage/core1.c" %}
    ```

??? example "Shared terminal queues and transport handover"

    ```c
    {% include "../../../../src/common/terminal_queue.c" %}
    ```

??? example "Core-1 network lifecycle"

    ```cpp
    {% include "../../../../src/stage10_websocket_terminal/network_runtime.cpp" %}
    ```

??? example "Web terminal session and flow control"

    ```cpp
    {% include "../../../../src/stage10_websocket_terminal/web_terminal.cpp" %}
    ```

</div>
