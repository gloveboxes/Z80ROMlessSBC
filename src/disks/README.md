# CP/M disk media

`native/` holds the four checked-in drive images. Each is exactly 524,288
bytes (128 tracks of 32 records of 128 bytes), the same format the Pico flash
slots and the host emulator use.

| Flash drive | Image | Contents |
| ---: | --- | --- |
| A | `drive_a_cpm63k.img` | CP/M 2.2 files; `build_images.py` replaces its system tracks and `AUTORUN.COM` |
| B | `drive_b_bdsc.img` | BDS C tools, banked-memory examples and `FT.COM` |
| C | `drive_c_escape.img` | Escape applications, games and `FT.COM` |
| D | `drive_d_blank.img` | DOCTOR/DOCGEN ISAM demonstration database |

Both `FT.COM` copies use [HTTP shared-service group 0x70](../../docs/docs/en/system/io-ports.md#http-and-https-file-transfer).
Rebuild and validate the assembly client with
[`test_http_ft.py`](../cpm/test_http_ft.py), then replace only `FT.COM` on B/C
session images and save them with `save_session_disk.py`.

The CP/M files originate from the Altair 8800 disk archive at
<https://github.com/companje/Altair8800/tree/master/data>; its license is in
`native/LICENSE`. Drive A's system tracks are rebuilt from this checkout before
use; provision `build/cpm/drive_a_cpm63k-z80.img`, never the checked-in image.

## Building application disks

Stop the emulator and save any wanted session edits. From the repository root:

```sh
git submodule update --init --recursive
python3 scripts/build-cpm-app-disks.py -d src/disks/native  # macOS or Linux
py -3 scripts/build-cpm-app-disks.py -d src/disks/native     # Windows
```

In VS Code, choose **Tasks: Run Task → Build CP/M application disks**.

The script builds C, assembly and BASIC apps in a temporary workspace.
`disk-all-apps` installs on all four drives, and `disk-a-apps` through
`disk-d-apps` install on the corresponding drive. The script stages and
validates the images before publishing. It replaces the built app files in
user area 0 and preserves other files and the reserved system tracks.

Install Python 3.9+, the DCC toolchain with `M80.COM` and
`L80.COM`, and `ntvcm`. Set `DCC_DIR` and `NTVCM_DIR` or put the tools on
`PATH`. Disk installation uses host `cpmtools` (`cpmcp`, `cpmrm`, and
`fsck.cpm`) or Apple Container on macOS. Start its service with
`container system start` if using the container.

`-d` (`--destination`) is required. It points to the directory holding the
four existing 512 KiB images named in the table above. Add `--list-only` to
preview app destinations. Use `--dcc-directory` and `--ntvcm` to select tools,
or `--disk-a` through `--disk-d` to override individual image paths.

The emulator and Pico disk tasks read the resulting `native/` images.
They prepare working copies, updating A with this checkout's CP/M, BDOS,
BIOS and AUTORUN. Application builds do not deploy to the Pico.

## Building images

Run the CP/M image builder to replace Drive A's two system tracks with
sequential CCP/BDOS records, the board-native BIOS, and a disabled native
auto-run configuration record. The builder also replaces user 0's `AUTORUN.COM`
with the native utility. On macOS, the cached Apple container supplies
`z80asm` and `cpmtools` (`cpmcp` and `cpmrm`):

```sh
python3 scripts/z80_container.py images --output-dir build/cpm
```

Drives B, C and D are copied unchanged. Supplying Stage 10's firmware binary
also creates a complete fixed-layout flash image:

```sh
python3 scripts/z80_container.py images \
  --firmware build/src/stage10_websocket_terminal/z80_stage10_websocket_terminal.bin \
  --output-dir build/cpm
```

On macOS CMake runs the image builder in Apple Container. Other hosts require
Python 3.9+, `z80asm` and `cpmtools`. CMake rebuilds the CP/M images when
any `native/` image, the builder, or the geometry changes.
The builder checks exact disk sizes and uses `fsck.cpm -n` to validate source
and prepared filesystems before writing outputs. Validation failure stops the
task before output replacement or flashing. Filesystem checks do not establish
application behavior.

Native auto-run settings occupy only drive A's final reserved system record
(LBA 63, image offset `0x1F80`), outside the filesystem and boot code.
Replacing the whole drive A image resets these settings to disabled. See
[native auto-run](../cpm/README.md#native-auto-run) for the menu, record
format, and boot-time recovery bypass.

## Keeping the checked-in images current

Interactive emulator sessions write to `build/cpm-session/drive_*.img`, which
the container launcher regenerates from `native/`. After the session ends, run
`python3 src/disks/save_session_disk.py D` (or `A`, `B`, `C`) to store the
modified image in `native/`, then commit it. Drive A keeps only its file
changes, because its system tracks are rebuilt.

## Selective flashing without backups

From the repository root, use the maintained tool rather than manual write
commands:

```sh
. .venv-flash/bin/activate &&
python -c 'import sys, serial; print("Using", sys.executable)' &&
python scripts/pico_flash.py disks \
  --drive C=src/disks/native/drive_c_escape.img \
  --drive D=src/disks/native/drive_d_blank.img \
  --power-confirmed
```

Repeat `--drive DRIVE=IMAGE` for one or more unique A-D slots. The development
workflow makes no backups: it disconnects picocom, confirms stop/flush, checks
the journal, and writes only selected slots with read-back verification. It
reboots once after all selected writes, without testing the booted firmware;
`--no-reboot` leaves BOOTSEL instead.

Images must be exactly 524,288 bytes. Drive A must be a matching board-native
image built by `build_images.py`; its warm-boot CCP/BDOS records are checked
against the installed, CRC-validated boot package before any selected disk is
written. Sources and unselected flash regions are unchanged.

See the [flashing-tool setup and safety workflow](../../docs/docs/en/system/firmware-build.md#72-flash-provisioning).

Selective writes require the installed firmware's exact `z80sbc-storage:`
layout metadata, checked before journal reads or storage writes. An existing
512 KiB installation without this metadata needs a firmware-only update first;
its boot package, ENV, and disks are preserved. Drive A and boot packages are
checked for the current BIOS geometry and allocation-map layout as well as
warm-boot records.

## BIOS

The image builder installs the current BIOS for terminal ports `0x00`-`0x01`
and disk ports `0x10`-`0x14`, using the native geometry in `geometry.py`.
See `src/cpm/README.md` for the CP/M memory map and boot-package details.
