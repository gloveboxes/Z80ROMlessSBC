# Toolchain

To use a programmed board, [install a serial terminal](#install-a-serial-terminal)
and follow [Getting started](getting-started.md). You don't need a compiler.

To run CP/M on a Mac, use **Apple Container**. The project image includes
`z80asm`, `z80dasm` and `cpmtools`. You don't need to install these tools,
the Arm compiler or the Pico SDK to run the emulator.

## Apple Container

On Apple silicon with macOS 26 or later, install Apple's Command Line Tools
with `xcode-select --install` if needed. Then use [Homebrew](https://brew.sh/)
to install [Apple Container](https://github.com/apple/container), Python
for the launcher and CMake for the Mac audio client:

```sh
brew install container python cmake
container system start
container system status
```

[Davit](https://github.com/maheskrishnan/davit-apple-container) is an optional
graphical container manager for macOS.

## Check out the project

Clone with submodules to include the container and shared CP/M apps:

```sh
git clone --recurse-submodules https://github.com/gloveboxes/Z80ROMlessSBC.git
cd Z80ROMlessSBC
```

For an existing checkout, run `git submodule update --init --recursive`.

## Run CP/M

From the repository root, run VS Code task **09 - Run interactive CP/M
emulator** or:

```sh
python3 scripts/z80_container.py start
```

The first build needs internet access. The launcher builds the image and
audio client, refreshes the session disks and boots CP/M. Use the console
or open `http://127.0.0.1:8080/`.

To stop, focus the terminal that launched the emulator, not the browser.
Press **Ctrl+]** once and wait for the container and audio client to stop.
[Save any disk changes](cpm-dcc/interactive.md) before restarting:
each start replaces the session disks.

## Extra tools by task

| Task | What to install on the Mac |
| --- | --- |
| [Build apps](system/firmware-build.md#shared-application-disks) | [DCC and ntvcm](https://github.com/gloveboxes/z80-cpm-dcc-apps#readme). App compilation runs on the Mac; the container can install the results on disk images. |
| [Run Z80 tests](system/firmware-testing.md#4-z80-execution-tests) | DCC builds the test programs on the Mac. The container runs them. |
| [Flash disk updates](system/firmware-build.md#deployment-task-requirements) | `brew install picotool`. VS Code flash tasks prepare the Python environment. For direct commands, see [USB setup](manual-toolchain.md#python-packages-and-usb-console). |
| [Build Pico firmware](system/firmware-build.md) | Follow the [manual toolchain appendix](manual-toolchain.md) for Ninja, the Arm compiler and Pico SDK. |

To edit the shared apps, run `git -C Apps switch main` from the project root.
Commit app changes inside `Apps/`, then record the updated submodule commit
in this repository.

## Install a serial terminal

=== "macOS"

    With [Homebrew](https://brew.sh/) installed, run `brew install picocom`.

=== "Linux"

    On Debian or Ubuntu, run `sudo apt update && sudo apt install picocom`.
    If access to the port is denied, join the `dialout` group with
    `sudo usermod -aG dialout "$USER"`, then sign out and back in.

=== "Windows"

    Install [PuTTY](https://www.chiark.greenend.org.uk/~sgtatham/putty/latest.html)
    using the Windows MSI installer. Select the option to add the PuTTY
    directory to `PATH`, then reopen PowerShell.
