# Firmware build and provisioning

Select the firmware that matches your board. The
[toolchain](../toolchain.md) covers setup and the
[VS Code task catalog](../agent-skills-and-tasks.md#firmware-and-cpm-system)
lists build and deployment operations.

## Firmware and CP/M build { #building-the-full-image-set }

From the repository root:

```sh
cmake -S . -B build -G Ninja -DPICO_BOARD=pico2_w
cmake --build build --target z80_cpm_images -j
```

Wi-Fi uses the worldwide regulatory domain. To use your own country's channels
and power limits, add its two-letter code when configuring, for example
`-DZ80_WIFI_COUNTRY=AU`.

The Pico SDK builds firmware on the host; the shared container assembles
CP/M and prepares disk images. Outputs in `build/cpm/` include:

| Artifact | Contents |
| --- | --- |
| `z80boot.pkg` | CRC-checked 64 KiB Z80 startup image |
| `drive_a_cpm63k-z80.img` | System disk, including BIOS-matched system records |
| `drive_b_bdsc.img` to `drive_d_blank.img` | Native disk copies |
| `AUTORUN.COM` | CP/M auto-run configuration utility |
| `z80romless-flash.bin` | Complete 4 MiB provisioning image |
| `manifest.json` | Sizes, addresses and SHA-256 hashes |

For USB-only Phase 9, build `z80_stage09_cpm_images` (manual load/start,
`build/cpm-stage09/`) or `z80_stage09_cpm_loader_images`
(automatic startup, `build/cpm-stage09-loader/`).

## Choose the image for your current phase

??? info "Phase-specific firmware targets"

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
    | 10, 10 MHz | `src/stage10_websocket_terminal/` | `z80_stage10_websocket_terminal_10mhz` |
    | 10, 20 MHz breadboard | `src/stage10_websocket_terminal/` | `z80_stage10_websocket_terminal` |
    | 10, 30 MHz SMT | `src/stage10_websocket_terminal/` | `z80_stage10_websocket_terminal_30mhz` |

The UF2 is written to `build/src/<source-directory-name>/<target>.uf2`.
Each [bring-up phase](../implementation/index.md) specifies its hardware.

### Phase 10 PIO banking

| Target | Pico `clk_sys` | Z80 CLK | Nominal HIGH/LOW |
| --- | ---: | ---: | ---: |
| `z80_stage10_websocket_terminal_10mhz` | 120 MHz | 10 MHz | 50 ns |
| `z80_stage10_websocket_terminal` | 120 MHz | 20 MHz | 25 ns |
| `z80_stage10_websocket_terminal_30mhz` | 240 MHz | 30 MHz | 16.67 ns |

The breadboard runs stably at 20 MHz and the SMT PCB runs stably at an
overclocked 30 MHz. The SMT target runs PIO1 at 120 MHz and flash/CYW43 SPI
at 60 MHz. The 10 MHz target runs the clock and PIO1 state machines at 60 MHz,
doubling every 20 MHz interval; it is not yet measured on hardware. Qualify each new assembly using the
[frequency plan](../implementation/frequency-qualification.md).

## Flash provisioning { #72-flash-provisioning }

### VS Code deployment options

| Update | Task catalog | Replaced data |
| --- | --- | --- |
| Firmware | [Firmware](../agent-skills-and-tasks.md#firmware-and-cpm-system) | Pico firmware only |
| CP/M assembly | [CP/M system](../agent-skills-and-tasks.md#firmware-and-cpm-system) | Matching boot package and Drive A, including its files |
| Selected disks | [Disks](../agent-skills-and-tasks.md#disk-deployment) | Selected drives; all-drive update includes boot package |
| Initial setup | [Full flash](../agent-skills-and-tasks.md#firmware-and-cpm-system) | All 4 MiB, including disks and ENV |

### Full provisioning

Save wanted data first. Choose the full-flash task for your PCB or
breadboard, then follow its power and BOOTSEL prompts.

The [flash layout](operation.md#63-onboard-flash-cpm-disk-storage) lists
offsets. Firmware-only and selective disk updates preserve ENV.
CP/M system updates require a matching boot package and Drive A.

### Deployment task requirements

- Finish active hardware tests, save CP/M work and close the serial terminal.
  Force-flash tasks can enter BOOTSEL without a firmware stop/flush.
- Apply external +5 V **before USB** and disconnect USB before removing +5 V.
  Program Phase 1 off-board initially.
- Verify the intended board's identity. Use BOOTSEL manually if necessary.
- Recover any pending journal before storage replacement. Disk and full-flash
  tasks create no backups; multi-drive writes are not atomic.

The tools verify programmed bytes and reboot after a successful flash.
Failed selective writes leave the Pico in BOOTSEL for investigation.

### Device selection and diagnostics

Tools select a unique Pico; specify `--serial DEVICE_SERIAL` if several
are connected. The standalone USB supervisor uses:

```sh
.venv-flash/bin/python scripts/pico_supervisor.py ports
```

Other commands include `status`, `help`, `stop` (flush and clean stop)
and `wait-boot`. Use `--help` for script options.

Custom deployments use `scripts/pico_flash.py` (`firmware`, `system`,
`disks`). Without `--force` it requests a clean stop/flush; `prepare
--power-confirmed` enters BOOTSEL and checks the journal without writing.
See [USB tool setup](../manual-toolchain.md#python-packages-and-usb-console).

## Shared application disks

Stop the emulator, save wanted session changes, then from the repository root:

```sh
python3 Apps/build-cpm-app-disks.py -d src/disks/native
```

On Windows use `py -3`. The same four native 512 KiB images feed the
emulator and flash tasks. See [disk media setup](https://github.com/gloveboxes/Z80ROMlessSBC/blob/main/src/disks/README.md#building-application-disks)
and [interactive emulator](../cpm-dcc/interactive.md).

## macOS console with picocom

```sh
ls /dev/cu.usbmodem*
picocom --baud 115200 --databits 8 --parity n --stopbits 1 --flow n /dev/cu.usbmodemXXXX
```

Replace the example with the Pico's actual port. Exit with Ctrl+A, Ctrl+X.
See [USB connection](../getting-started/usb.md) and [Wi-Fi setup](../getting-started/wifi.md).
