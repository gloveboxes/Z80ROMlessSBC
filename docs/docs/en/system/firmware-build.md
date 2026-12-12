# 7. Reference Firmware Implementations

Build from the repository’s [maintained sources](../reference/source-index.md).
The [phase pages](../implementation/index.md) include current code directly
from the checkout. For native tests, Z80 emulation, and SDK cross-builds, see
[Building and Testing Pico C Firmware](firmware-testing.md).

## Breadboard-first, shared Pico firmware

Firmware targets the breadboard circuit. Match firmware to the installed
hardware; early walking-output diagnostics require their specified population.

SDK startup uses a 144 MHz system clock and independent 48 MHz USB clock.
Phase 9 runs at 120 MHz Pico / 20 MHz Z80. Phase 10 has 120/20 MHz and
156/26 MHz targets; both use six PIO ticks per Z80 cycle. The 26 MHz target
exceeds the RP2350's 150 MHz system-clock rating and the Z84C0020PEC's
20 MHz rating. See [frequency qualification](../implementation/frequency-qualification.md).

Phases 9 and 10 generate the Z80 clock and complete every I/O cycle in PIO.
Without PIO resources, CP/M start fails closed. Without verified bank
hardware, I/O continues but runtime banking is unavailable. The diagnostic Phase 9
image starts CP/M on command; its automatic-loader variant and Phase 10 start
on reset without waiting for USB.

## Choose the image for your current phase

**Pico firmware** supervises the board; **Z80 programs** execute from SRAM
loaded through injected Z80 instructions. Build only the phase matching your
installed circuit. Phase 0 is a checklist with no firmware target.

| Phase | Source directory | CMake target |
| ---: | --- | --- |
| 1 | `src/stage01_supervisor/` | `z80_stage01_supervisor` |
| 2 | `src/stage02_buffers_clock/` | `z80_stage02_buffers_clock` |
| 3 | `src/stage03_mcp23s17/` | `z80_stage03_control_inputs` |
| 4 | `src/stage04_address_bus/` | `z80_stage04_address_bus` |
| 5 | `src/stage05_data_bus/` | `z80_stage05_data_bus` |
| 6 | `src/stage06_sram_dma/` | `z80_stage06_sram_loader` |
| 6 bus grants | `src/stage06_sram_dma/` | `z80_stage06_bus_grant` |
| 8 | `src/stage08_virtual_io/` | `z80_stage08_virtual_io` |
| 9 | `src/stage09_flash_storage/` | `z80_stage09_flash_storage` |
| 9 automatic loader | `src/stage09_flash_storage/` | `z80_stage09_cpm_loader` |
| 10, 20 MHz | `src/stage10_websocket_terminal/` | `z80_stage10_websocket_terminal` |
| 10, 26 MHz | `src/stage10_websocket_terminal/` | `z80_stage10_websocket_terminal_26mhz` |

Build the target in the table for your phase. Its UF2 is written to
`build/src/<source-directory-name>/<target>.uf2`; for example, Phase 3 uses
`build/src/stage03_mcp23s17/z80_stage03_control_inputs.uf2`.

## VS Code deployment options

Open **Tasks: Run Task**. Task names below match
[.vscode/tasks.json](https://github.com/gloveboxes/Z80ROMlessSBC/blob/main/.vscode/tasks.json).
This section covers every task, grouped by function. Build-only tasks do not
deploy; tasks containing **Flash** or **Build and run Pico** access hardware.

### System and storage deployment

| Task | Effect |
| --- | --- |
| **01 - Build and flash Pico - Phase 10 26 MHz firmware (PCB)** | Update PCB 26 MHz PIO firmware only |
| **02 - Build and flash Pico - Phase 10 26 MHz firmware and disks (PCB)** | Replace all flash with the PCB 26 MHz firmware, including disks and ENV |
| **03 - Build and flash Pico - CP/M system and Drive A** | Rebuild and replace matching boot package and Drive A; preserve firmware, B–D, journal, and ENV |
| **04 - Flash Pico - All disks (A-D)** | Validate `src/disks/native/`, rebuild A's current system, and replace all disks plus matching boot package; preserve firmware and ENV |
| **05 - Flash Pico - Drive A** | Regenerate native system disk; check installed boot compatibility; replace A only |
| **06 - Flash Pico - Drive B** | Replace B from the native BDS C disk |
| **07 - Flash Pico - Drive C** | Replace C from the native Escape disk |
| **08 - Flash Pico - Drive D** | Replace D from the native blank disk |
| **16 - Build and flash Pico - Phase 10 20 MHz firmware (Breadboard)** | Update Breadboard 20 MHz PIO firmware only |
| **17 - Build and flash Pico - Phase 10 20 MHz firmware and disks (Breadboard)** | Replace all flash with the Breadboard 20 MHz firmware, including disks and ENV |

Firmware-only tasks preserve the boot package, disks, journal, and ENV.
Pico tasks automatically create `.venv-flash` and install its requirements
through the hidden **Setup Pico flash environment** prerequisite.
Deployment tasks force entry without a running-firmware stop handshake;
finish active work and follow the
[task requirements](../system/firmware-build.md#deployment-task-requirements).
Disk and full-flash replacements create no backups.

### Shared application disks

| Task | Effect |
| --- | --- |
| **12 - Build CP/M application disks** | Build the apps in `Apps/` and replace their user-0 files on drives A–D in `src/disks/native/`. Other files and system tracks are preserved. |

Stop the emulator and save any session edits you want to keep. Open
**Tasks: Run Task → 12 - Build CP/M application disks**. The terminal equivalent
from the repository root is:

=== "Linux"

    ```sh
    python3 Apps/build-cpm-app-disks.py -d src/disks/native
    ```

=== "macOS"

    ```sh
    python3 Apps/build-cpm-app-disks.py -d src/disks/native
    ```

=== "Windows"

    ```powershell
    py -3 Apps/build-cpm-app-disks.py -d src/disks/native
    ```

Pass `-d` with the directory containing the four existing disk images.
See the [disk media README](https://github.com/gloveboxes/Z80ROMlessSBC/blob/main/src/disks/README.md#building-application-disks)
for submodule setup and tool requirements. Run **10 - Refresh CP/M container and
session disks** to use the rebuilt apps in an emulator session. The Pico disk
tasks read the same native images when preparing disks for deployment.

### Host emulator

These tasks use Apple Container on Apple silicon macOS and do not access the
Pico. DCC builds run on the host; Z80 tools and execution run in the container.

| Task | Effect |
| --- | --- |
| **09 - Run interactive CP/M emulator** | Use and debug CP/M by hand. Performs the same refresh, then starts CP/M with console/browser I/O and audio. Ctrl+] in the task terminal stops it; Ctrl+C goes to CP/M. |
| **10 - Refresh CP/M container and session disks** | Prepare the interactive emulator without starting it: build the shared container and host audio client; assemble this checkout's CP/M, BDOS and BIOS; replace emulator disks in `build/cpm-session/`. |
| **11 - Test CP/M system and banked memory in emulator** | Automated pass/fail regressions: CP/M and production boot, bank-1 BDOS, banked memory/BANKSDK, emulator instructions and FT transfer. Run after changing Z80 code, BIOS/BDOS, banked services, port drivers or the emulator. Builds fixtures with host DCC and runs the tests in an isolated workspace; session disks are untouched. |

Stop the emulator and save wanted session changes before refreshing or starting:
both replace session disks from `src/disks/native/`. Drive A gets current system
records and AUTORUN; other application files come from the native sources.
The container image's bundled sources alone are not the current SBC system.
See [interactive use and C debugging](../cpm-dcc/interactive.md) and
[execution-test requirements](firmware-testing.md#4-z80-execution-tests).

### Stage 11 sound-engine boards

These tasks build, flash and open the USB console on a **separate Pico**, not
the Z80 supervisor. They interrupt its running firmware after confirmation.
Identify the board and check wiring/power before accepting the prompt.

| Task | Effect |
| --- | --- |
| **13 - Build and run Pico - Stage 11 ATtiny85 ISP** | Deploy the Pico 2 W ISP programmer; type `P` in its console to program the connected ATtiny85. |
| **14 - Build and run Pico - Stage 11 ATtiny85 test** | Deploy the Pimoroni Pico Plus 2 W I2C test; the sound/status test starts automatically. Do not attach ISP wiring to this board. |

Follow the maintained [ISP wiring and programming procedure](https://github.com/gloveboxes/Z80ROMlessSBC/tree/main/src/stage11_extension_board/flash_ATTiny85)
and [sound-test procedure](https://github.com/gloveboxes/Z80ROMlessSBC/tree/main/src/stage11_extension_board/test_ATTiny85).

### PCB fabrication

| Task | Effect |
| --- | --- |
| **15 - Build KiCad - SMT JLCPCB fabrication and assembly** | Validate the partial-SMT board (ERC, netlist, DRC, route lengths and silk) and rebuild the Gerber ZIP, JLC BOM and CPL in `hardware/kicad-smt/fabrication/`. Does not change the DIP board or submit an order. |

Save and close the SMT project in KiCad first. See the
[SMT build procedure](../pcb/smt.md).

## 7.1 Firmware and CP/M Build

Phase 10 combines flash disks, the CP/M loader, and WebSocket terminal.
The image target also assembles the optimized CCP/BDOS and board BIOS.

Install and configure the prerequisites using [Toolchain](../toolchain.md).
Use the [VS Code tasks above](#vs-code-deployment-options) to build/deploy;
the tasks select the toolchain and configure CMake automatically.

Phase 10 opens USB configuration when Wi-Fi credentials are missing; use
**Ctrl-] c** later. Settings are stored in ENV, including `WIFI_SSID`,
`WIFI_PASSWORD`, and optional `FS_SERVER`; keep credentials out of build
arguments. USB CP/M remains available without Wi-Fi. The shell also configures
chat, weather, and timezone. Quitting after saved changes flushes disks and
reboots; save application work first. See [Phase 10 setup](../implementation/phase-10-websocket.md).
Remote-FS I/O remains deferred.

### Building the full image set

From the configured repository root:

```sh
cmake --build build --target z80_cpm_images -j
```

On macOS, CMake uses Apple Container for Z80 assembly and CP/M image tools;
the Pico SDK and Arm compiler run on the host. Other hosts require `z80asm`
and `cpmtools` on the host.

The `z80_cpm_images` target builds Phase 10 and writes these files to `build/cpm/`:

| Artifact | Purpose |
| --- | --- |
| `z80boot.pkg` | Header, CRCs, and reset-ready 64 KiB Z80 image |
| `drive_a_cpm63k-z80.img` | Native CP/M system disk with the Z80 SBC BIOS and native AUTORUN |
| `AUTORUN.COM` | Native auto-run configuration utility, also installed on drive A |
| `drive_b_bdsc.img` through `drive_d_blank.img` | Unchanged copies of the 512 KiB native source disks |
| `z80romless-flash.bin` | Complete 4 MiB initial-provisioning image |
| `manifest.json` | Geometry, addresses, sizes, and SHA-256 values |

AUTORUN supports cold-only, warm-only, both, and disabled modes. Fresh Drive A
images disable it; settings occupy the final reserved system record. See
[native auto-run](../implementation/phase-9-flash-storage.md#native-cpm-auto-run).

For USB-only Phase 9, choose one of these targets:

| Target | Output directory | Startup |
| --- | --- | --- |
| `z80_stage09_cpm_images` | `build/cpm-stage09/` | Ctrl+] `l` loads/verifies SRAM; Ctrl+] `g` starts CP/M |
| `z80_stage09_cpm_loader_images` | `build/cpm-stage09-loader/` | Automatically loads/verifies SRAM and starts CP/M on reset |

Both produce the same artifact names with their respective Phase 9 firmware.
The manual variant’s Ctrl+] `t` disk test requires a reboot and fresh load before
CP/M. See the [Phase 9 workflows](../implementation/phase-9-flash-storage.md#controlled-usb-workflow).

Run the [CP/M image-construction checks](firmware-testing.md#5-validate-cpm-image-construction)
inside the container on macOS, or with installed host tools on other platforms.

### macOS console with picocom

Install a serial terminal using [Toolchain](../toolchain.md#install-the-host-tools).
With the phase firmware running (not BOOTSEL), list its serial ports:

```sh
ls /dev/cu.usbmodem*
```

Identify the port belonging to the Pico, then start the terminal, replacing
the example device name with the one listed on your computer:

```sh
picocom --baud 115200 --databits 8 --parity n --stopbits 1 --flow n /dev/cu.usbmodemXXXX
```

Follow the [power requirements](../system/firmware-build.md#deployment-task-requirements)
before connecting USB. Keep `picocom` open
during console-driven tests. For Phase 1, type `s` to sample the inputs and
`w` to run the control-output walking-one test; neither command needs Enter.
Run `w` only with the required Phase 1 hardware population. To exit `picocom`,
press **Ctrl+A**, then **Ctrl+X**. Close it before programming the Pico again
or opening another terminal on the same port.

## 7.2 Flash Provisioning

!!! warning "Finish any running hardware test before provisioning"
    Building does not deploy. Do not replace firmware, open a second serial
    owner, or reset the Pico during an active soak. Disk/full-image replacement
    is destructive. This non-production development workflow creates no backups.

### Update tools

VS Code tasks use `scripts/pico_build.py` for firmware builds and
`scripts/pico_flash.py` for firmware, disk, and CP/M updates. The flashing
script uses `pico_supervisor.py` for serial discovery/control. Full-flash
provisioning tasks call `picotool` directly. See [Toolchain](../toolchain.md#python-packages-and-usb-console) for setup
and [device selection and diagnostics](#device-selection-and-diagnostics) below.

| Change | Procedure / VS Code task | Replaced data |
| --- | --- | --- |
| Firmware only | **01 - Build and flash Pico - Phase 10 26 MHz firmware (PCB)** | Firmware; preserves CP/M, disks, journal, and ENV |
| Selected disks | [VS Code disk tasks](#system-and-storage-deployment) | Selected drives only |
| CP/M assembly | **03 - Build and flash Pico - CP/M system and Drive A** | Matching boot package and Drive A, including its files |
| Initial provisioning | **02 - Build and flash Pico - Phase 10 26 MHz firmware and disks (PCB)** | Entire flash, including disks and ENV |

Selective storage updates require matching `z80sbc-storage:` firmware metadata
and compatible BIOS geometry. For an existing 512 KiB installation without
metadata, update firmware first. Stop/flush and recover any pending journal before replacing disks.
Updating the boot package alone leaves stale system records on Drive A.

### Full provisioning

Save required disks/settings first; full provisioning replaces all 4 MiB
without backups. Use **02 - Build and flash Pico - Phase 10 26 MHz firmware and disks (PCB)**,
or the Breadboard 20 MHz task.
Follow the task’s device-selection and power prompts.

For routine updates, use the firmware-only, CP/M-system, or selected-disk tasks
above. These preserve unselected regions.

Flash offsets (picotool addresses include the `0x10000000` XIP base):

| Region | Flash offset |
| --- | --- |
| Boot package | `0x1E0000` |
| ENV (preserve during boot updates) | `0x1FE000`–`0x1FFFFF` |
| Drive A / B / C / D | `0x200000` / `0x280000` / `0x300000` / `0x380000` |

After Phase 10 joins Wi-Fi, open `http://<pico-dhcp-address>/`.
HTTP and WebSocket share default port 80.
Use **Ctrl-] s** for supervisor status. Disk writes persist across reboots;
full provisioning replaces them.

### Phase 10 PIO banking

The Phase 10 targets use one PIO banking path and differ only in run clock:

| Target | Pico `clk_sys` | Z80 CLK | Nominal HIGH/LOW |
| --- | ---: | ---: | ---: |
| `z80_stage10_websocket_terminal` | 120 MHz | 20 MHz | 25 ns |
| `z80_stage10_websocket_terminal_26mhz` | 156 MHz | 26 MHz | 19.23 ns |

Both firmware-only tasks preserve the CP/M boot package, disks and ENV. Build
both without flashing:

```sh
cmake -S . -B build -G Ninja -DPICO_BOARD=pico2_w
cmake --build build --target z80_stage10_websocket_terminal \
  z80_stage10_websocket_terminal_26mhz -j
```

Phases 9 and 10 link `z80_runtime_pio`; there is no PWM or software-trap
build option for them. The 26 MHz target needs receive-pin timing and
functional qualification on each PCB.

See the [board verification notes](../hardware/address-interface.md#board-verification-and-recovery).

## Deployment task requirements

- Save application work and finish active tests before deployment. Tasks force
  BOOTSEL entry without a running-firmware stop/flush handshake.
- Apply external **+5 V before USB**, keep it applied during programming, and
  disconnect USB before removing +5 V. Program Phase 1 off-board initially.
- If USB BOOTSEL entry fails, hold BOOTSEL while connecting the Pico as directed
  by the phase guide.
- A new Pico has no firmware serial port. Force-flash tasks discover a unique
  RP2350 already in BOOTSEL by chip ID; select `--serial SERIAL` when multiple
  devices are connected. An explicit `--port` requires running USB serial firmware.
- Flash tasks verify bytes and reboot; verification does not prove CP/M boots.
  Disk/full-flash replacement creates no backups.

### Storage update checks

All disk tasks use `src/disks/native/`, matching the interactive emulator.
The all-disks task validates those images and builds the flash inputs from them. Image
preparation for the system, every disk task, and full provisioning runs in the
shared Apple container; firmware builds and flashing run on the host. These
tasks do not compile applications. Drive B is copied unchanged. The CP/M
system task assembles current `.asm` files without regenerating them through
`disassemble_cpm64.py`; outputs go to `build/cpm-system-update/`.

Selective updates check installed layout metadata, boot/Drive A compatibility,
and journal state before writing. A pending journal must be recovered first.
Failed writes leave BOOTSEL without automatic retry/reboot. Multi-drive writes
are not atomic: an earlier drive may already be replaced when a later one fails.

### Device selection and diagnostics

Tools select a unique Pico automatically. With several connected, specify
`--serial DEVICE_SERIAL`. Close the serial terminal before standalone
supervisor commands; flashing can close verified picocom owners but rejects
unknown owners.

| Command after `.venv-flash/bin/python scripts/pico_supervisor.py` | Purpose |
| --- | --- |
| `ports` | List devices without opening them |
| `status` / `help` | Read status or the running firmware’s command menu |
| `stop` | Stop/flush CP/M and confirm clean storage |
| `wait-boot` | Await a fresh prompt and check status; does not reset |

Supervisor commands use the Phase 9/10 USB protocol. Earlier firmware uses its
phase-specific controls. See each script’s `--help` for current options.

For custom deployments, `pico_flash.py` supports `firmware`, `system`, and
`disks`. Without `--force`, it requests a clean stop/flush. Useful options:

| Option/command | Purpose |
| --- | --- |
| `--port PORT` / `--serial SERIAL` | Restrict device selection |
| `--no-disconnect` | Refuse a busy serial port |
| `--stopped` | Use an operator-confirmed clean stop |
| `--bootsel --stopped --serial SERIAL` | Select a device already in BOOTSEL |
| `--no-reboot` | Remain in BOOTSEL after writes |
| `prepare --power-confirmed` | Stop/flush, enter BOOTSEL, and check journal without writing |
| `journal --serial SERIAL` | Read-check journal headers in BOOTSEL |

`prepare` changes device state. Investigate failed stops or journal checks;
do not bypass them. Custom disk inputs use repeated `--drive DRIVE=IMAGE`:
native images are 524,288 bytes; Altair sources are accepted for B–D, while
A requires a prepared native image matching the installed boot package.

- **Missing `serial`:** install `scripts/requirements-flash.txt` in `.venv-flash`.
- **No unique Pico:** list ports and select the intended serial number.
- **Failed stop/write:** retain diagnostics and investigate before retrying.

Host-only script checks (no Pico access):

```sh
.venv-flash/bin/python -m unittest discover -s scripts -p 'test_pico*.py' -v
.venv-flash/bin/python -m unittest discover -s src/disks -p 'test_*.py' -v
```
