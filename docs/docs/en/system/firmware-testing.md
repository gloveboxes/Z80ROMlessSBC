# Building and testing Pico C firmware

Run software checks from the repository root after installing the
[toolchain](../toolchain.md).

| Layer | What it validates |
| --- | --- |
| Native host tests | Firmware logic, bounds, state transitions and fault recovery using modeled hardware |
| Z80 emulator | Executed instructions, CP/M, BIOS and peripheral protocols |
| Pico cross-build | Real SDK compatibility, linking and flash layout |
| Physical board | Electrical timing, bus ownership, USB and multicore behavior |

## Native C tests

```sh
npm run test:control
```

This configures and runs CTest in `build/host-control/` with host compilers.
The suite covers loading, flash recovery, USB, terminal queues, services,
PIO and network transport. See
[test targets](https://github.com/gloveboxes/Z80ROMlessSBC/blob/main/src/common/tests/CMakeLists.txt).

To select tests:

```sh
ctest --test-dir build/host-control -R 'flash_backend_recovery|disk_protocol' --output-on-failure
```

Optional live HTTP/TLS tests use the `http_live_test` target and
[HTTP integration runner](https://github.com/gloveboxes/Z80ROMlessSBC/blob/main/src/common/tests/http_transfer_integration.py)
with the real Pico SDK TLS configuration.

## Z80 execution tests { #4-z80-execution-tests }

```sh
python3 scripts/z80_container.py test
```

Install DCC on the host PATH or set `DCC_DIR`. The Apple Container runner builds required fixtures. To run one test:

```sh
python3 scripts/z80_container.py test --test banked_allocator_z80_test.py
```

Use `scripts/z80_docker.py` for Docker on macOS, Linux or Windows. Add `--rebuild` to
rebuild the test image. Add an independently checked regression for every
emulator bug.

## Validate CP/M image construction { #5-validate-cpm-image-construction }

With Python 3.11+, `z80asm` and `cpmtools` installed:

```sh
python3 -m unittest discover -s src/cpm -p 'test_*.py' -v
```

These tests check packaging, CRCs, memory layout, disk geometry and BIOS
compatibility. On macOS, use the shared Apple Container image if host tools
are unavailable:

```sh
python3 scripts/z80_container.py image
container run --rm --mount "type=bind,source=$PWD,target=/workspace,readonly" \
  --entrypoint python3 z80-cpm:local \
  -m unittest discover -s /workspace/src/cpm -p 'test_*.py' -v
```

## Cross-build and bench qualification

Build firmware with the real Pico SDK using the
[firmware build commands](firmware-build.md#building-the-full-image-set).
Record revision, tool versions, configuration, results and artifact hashes.

Software checks require no attached Pico. Verify boot, CP/M filesystem,
safe stops, recovery and electrical timing separately using the
[Phase 9 bench procedure](../implementation/phase-9-flash-storage.md#controlled-usb-workflow)
and [frequency qualification](../implementation/frequency-qualification.md).
