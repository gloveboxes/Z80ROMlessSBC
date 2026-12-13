# D.9 Interactive CP/M Test

The shared [Z80 CP/M container](https://github.com/gloveboxes/z80-cpm-container)
provides a banked emulator, browser terminal, audio and VS Code C debugging.
Docker supports macOS, Linux and Windows through the `z80_docker.py`
launcher. CMake and Python 3 are required for the host audio client; debugging
also needs the VS Code C/C++ extension. Initialize submodules:

```sh
git submodule update --init --recursive
```

In VS Code, run task **09 - Run interactive CP/M emulator (Docker)**, or run
this from the repository root:

```sh
python3 scripts/z80_docker.py start
```

On Windows, use `py -3` instead of `python3`. On macOS, task **10 - Run
interactive CP/M emulator (Apple Container, macOS)** provides the Apple
Container launcher:

```sh
python3 scripts/z80_container.py start
```

Each launcher refreshes its own session disks and rebuilds the emulator I/O
adapter from this checkout before starting CP/M. No separate refresh task is
needed.

The emulator and Pico deployment share the checked-in images in
`src/disks/native/`. The launcher prepares working copies in
`build/cpm-session/` for Apple Container or `build/cpm-session-docker/` for
Docker, using this checkout's CP/M, BIOS and AUTORUN. Close open files or exit
to the CP/M prompt, then press **Ctrl+] in the task terminal** and wait for it
to finish. A clean stop checks each changed image with `fsck.cpm -n` before
saving any of them to `src/disks/native/`. If a check fails, the checked-in
images stay unchanged. Drive A's reserved system tracks are preserved. A
subsequent disk flash uses the saved changes; the launcher does not flash.

Stop the session before building apps or flashing. If the launcher reports a
save failure, inspect the working copies before starting another session. To
recover a drive after the emulator has stopped, use
`python3 src/disks/save_session_disk.py D`, substituting A–D. This replaces
that drive's files with the session copy; review any conflicting changes first.

Rebuild the apps in `src/disks/native/` with
`python3 Apps/build-cpm-app-disks.py -d src/disks/native`, then refresh the
session to use them. See
[shared application disks](../system/firmware-build.md#shared-application-disks).

Open <http://127.0.0.1:8080/> for the browser terminal. Ctrl+C goes to CP/M,
so MBASIC can use it to interrupt a BASIC program.

## Debug a DCC application

Run `dccmake -g` in the active C file's application directory so that its
`.COM` and `.DBG` are in its `build/` directory. Select **DCC CP/M: Debug
active C file in Apple container** and press F5. The debugger installs the
program into a private copy of drive B and uses this checkout's CP/M and BIOS.
Use <http://127.0.0.1:8081/> for target output and keyboard input; continue
execution before entering input. Breakpoints and stepping use VS Code. MI
memory operations address the active bank.

These are emulator tests, not physical hardware qualification.
