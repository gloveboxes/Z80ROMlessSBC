# Toolchain

To use a programmed board, [install a serial terminal](#install-a-serial-terminal) and follow [Getting started](getting-started.md). You don't need a compiler.

Run CP/M with Docker on macOS, Linux or Windows. The project image includes `z80asm`, `z80dasm` and `cpmtools`; you do not need to install these tools, the Arm compiler or the Pico SDK to run the emulator.

## Prerequisites

- Docker Desktop on macOS or Windows, or Docker Engine on Linux
- Python 3
- CMake

Start Docker and verify that `docker info` succeeds.

## Docker

The Docker launcher builds [scripts/z80-docker.Dockerfile](https://github.com/gloveboxes/Z80ROMlessSBC/blob/main/scripts/z80-docker.Dockerfile) directly from this checkout.

The audio client uses the cross-platform `miniaudio` library and runs on the host; the emulator and terminal server run in Docker.

## Run CP/M

[Clone the project with its submodules](getting-started.md#clone-the-project). From the repository root, run VS Code task **09 - Run interactive CP/M emulator (Docker)** or:

=== "macOS or Linux"

    ```sh
    python3 scripts/z80_docker.py start
    ```

=== "Windows"

    ```powershell
    py -3 scripts/z80_docker.py start
    ```

The first build needs internet access. Startup builds the image and audio client, refreshes the session disks, rebuilds the emulator I/O adapter from this checkout and boots CP/M. Use the console or open `http://127.0.0.1:8080/`.

To stop, focus the terminal that launched the emulator, not the browser. Press **Ctrl+]** once and wait for the container and audio client to stop. [Save any disk changes](cpm-dcc/interactive.md) before restarting: each start replaces the session disks.

## Extra tools by task

| Task | What to install on the host |
| --- | --- |
| [Build apps](system/firmware-build.md#shared-application-disks) | [DCC and ntvcm](https://github.com/gloveboxes/z80-cpm-dcc-apps#readme). App compilation runs on the host; Docker can install the results on disk images. |
| [Run Z80 tests](system/firmware-testing.md#4-z80-execution-tests) | DCC builds the test programs on the host. Docker runs them. |
| [Flash disk updates](system/firmware-build.md#deployment-task-requirements) | Install `picotool` and prepare the Python environment. See [USB setup](manual-toolchain.md#python-packages-and-usb-console). |
| [Build Pico firmware](system/firmware-build.md) | Follow the [manual toolchain appendix](manual-toolchain.md) for Ninja, the Arm compiler and Pico SDK. |

## Install a serial terminal

=== "macOS"

    With [Homebrew](https://brew.sh/) installed, run `brew install picocom`.

=== "Linux"

    On Debian or Ubuntu, run `sudo apt update && sudo apt install picocom`. If access to the port is denied, join the `dialout` group with `sudo usermod -aG dialout "$USER"`, then sign out and back in.

=== "Windows"

    Install [PuTTY](https://www.chiark.greenend.org.uk/~sgtatham/putty/latest.html) using the Windows MSI installer. Select the option to add the PuTTY directory to `PATH`, then reopen PowerShell.

## Appendix: Apple Container on macOS

Apple silicon Macs can run the emulator with Apple's lighter-weight `container` CLI instead of Docker. Install macOS Command Line Tools with `xcode-select --install` if needed, then use [Homebrew](https://brew.sh/) to install Apple Container, Python and CMake:

```sh
brew install container python cmake
container system start
container system status
```

Run VS Code task **10 - Run interactive CP/M emulator (Apple Container, macOS)** or:

```sh
python3 scripts/z80_container.py start
```

[Davit](https://github.com/maheskrishnan/davit-apple-container) is an optional graphical container manager. Apple Container and Docker use separate session directories.

## Python environments

From the repository root, create separate environments for Pico flash tools and
the MkDocs website:

=== "macOS or Linux"

    ```sh
    python3 -m venv .venv-flash
    .venv-flash/bin/python -m pip install -r scripts/requirements-flash.txt
    python3 -m venv docs/docs/.venv
    docs/docs/.venv/bin/python -m pip install -r docs/docs/requirements.txt
    ```

=== "Windows"

    ```powershell
    py -3 -m venv .venv-flash
    .\.venv-flash\Scripts\python.exe -m pip install -r scripts\requirements-flash.txt
    py -3 -m venv docs\docs\.venv
    .\docs\docs\.venv\Scripts\python.exe -m pip install -r docs\docs\requirements.txt
    ```

VS Code flash tasks prepare the flash environment automatically. See
[building the documentation](development/building-docs.md) for the MkDocs build.
