---
name: z80-cpm-dcc-apps
description: 'Write, build, test, and debug dcc C applications for Z80 CP/M. Use dcc language support and dccmake options, application-specific host/ntvcm regressions, and the project Apple container or debug host when integration testing is needed. Covers the 16-bit target, DCCRTL, DXSVC, VT100 console behavior, and project disk images.'
argument-hint: 'Describe the C CP/M-Z80 task (write, build, test or debug)'
---

# dcc C for Z80 CP/M 2.2 Apps

## Contract and sources

- Target C is **C89 plus DCC's documented C99/C11 additions**. Do not assume
  hosted-C or unlisted standard features.
- Resolve the runtime as `${DCC_DIR}/DCCRTL.MAC`; `dccmake` can also use
  `dcc-runtime`, `DCC_RUNTIME`, a local `DCCRTL.MAC`, or `DCCRTL.MAC` on `PATH`.
- Consult the current local DCC checkout for details:
  `docs/docs/en/01-c-conformance.md`,
  `docs/docs/en/03-types-and-conventions.md`,
  `docs/docs/en/standard-lib/05-stdio.md`, and
  `docs/dcc-c89-reference-guide.md`.
- Use `dccmake -help` as the authoritative option list. DCC runs on the host
  and emits Z80 assembly for CP/M 2.2; the final code runs on hardware or a
  CP/M emulator.

## Project integration

### DXSVC

Read [DXSVC.H](../../../Apps/COMMON/DXSVC.H) before service I/O and include
`../../COMMON/DXSVC.C` in the app's `dcc-input`.

- Prefer `svc_operation_send(...)` for one operation or `svc_call_service(...)`
  for an assembled request; treat negative returns as errors and note that the
  generic client resets the channel after transport/service errors.
- Use timers 0-2 through `svc_start_timer(id, milliseconds)` and
  `svc_timer_active(id)` so waits can remain responsive to `kbhit()`. Timer
  helper errors are fatal.
- Decode `svc_access_stopwatch()` as an unsigned little-endian 32-bit value.
- Use `svc_env_get(...)` and `svc_env_set(...)` for small persistent text
  values, such as a game's best score, when a separate file is unnecessary.
  Choose an application-specific key, validate retrieved values, and handle
  missing values and service errors; save only when the value changes.
- Confirm that the selected firmware/emulator implements the operation.
  Encoding an operation does not guarantee a backend supports it.
- Do not duplicate the transport or poll status ports when a helper exists.
  Direct `inp`/`outp` is for protocols not exposed by DXSVC.

### Game console I/O

Use nonblocking `bdos(6, 0xff)` input and a bounded game-local unsigned-byte
output buffer drained with `bios(4, byte)`. Avoid normal stdout rendering for
games because BDOS 2/9 Ctrl-S handling can consume movement keys. Preserve
ANSI, `$`, and every byte value; flush before the buffer fills.

Read [RAW-CONSOLE.md](../../../Apps/COMMON/RAW-CONSOLE.md) before changing a
game console path.

## Target model

| Feature | DCC behavior | Practical rule |
| --- | --- | --- |
| `char` | signed 8-bit | Use `unsigned char`/`uint8_t` for bytes >= 0x80 |
| `int`, `short` | signed 16-bit | Use `long` for wider values |
| pointers, `size_t` | 16-bit | Flat 64 KiB address space |
| `long` | 32-bit | Use `l` format modifiers |
| `_Bool`/`bool` | 8-bit, normalized to 0/1 | Include `stdbool.h` for aliases |
| `float` | 32-bit, only floating type | No distinct `double`; integers above 2^24 may round |
| `FILE` | `int` | Not a hosted byte stream |
| `atof`, `strtod` | return `float` | No double fallback |

Multi-byte values are little-endian. Permanent exceptions include 64-bit
integers, host ABI assumptions, hosted stdio, POSIX, Unicode runtime behavior,
threads, and atomics. DCC's locale, signal, and time surfaces are
CP/M-specific defaults/stubs, not hosted services.

## C99/C11 subset

Supported:

- `//`, for-init/mixed declarations, block scopes, trailing enum commas,
  forward enums, unnamed parameters.
- `_Bool`, `bool`, forward enum declarations, C11 `_Noreturn`, anonymous
  struct/union members, and initialization through them.
- Variadic macros, empty variadic arguments, `_Pragma`, designated struct/array
  initializers, and `_Static_assert`/`static_assert`.
- Selected compound literals: file-scope constant initializers and address-taken
  block literals. Full block-value/copy semantics are partial.
- `__attribute__((...))` in supported declaration positions is ignored.
- VLAs with a run-time outermost dimension and constant inner dimensions, such
  as `a[n]` or `a[n][3]`. Storage is reclaimed at block exit, including loop,
  `break`, `continue`, `return`, and exits by `goto`; whole-VLA `sizeof` works.
- `const`, `volatile`, and `restrict` are accepted without hosted memory/alias
  semantics. `register` is an allocation hint; `auto` is a no-op.

Unsupported: `long long`, `_Generic`, `_Atomic`, `_Thread_local`, statement
expressions, `__builtin_expect`, GNU range designators, flexible-array
initialization, variable inner VLA dimensions, jumps into VLA scopes, and full
compound-literal value semantics.

K&R definitions remain accepted; prefer prototypes. External names remain
distinct beyond C89's six-character minimum, but make one-file helpers `static`
when very long identical prefixes could collide at link time.

### Prefer `static inline`

`static inline` is the inline form DCC acts on; plain `inline` remains
out-of-line. Use it for small byte loads, arithmetic, member accessors, and
simple void helpers. Helpers may mutate globals but must not mutate parameters.
If inlining is unsafe or unsupported, DCC retains a private function.

Inlining duplicates code at call sites. Compare `dcc-peep=false` `.COM` sizes
and use a real function when repeated inlining reduces heap headroom.

## Runtime and memory rules

- The DCC library and `printf`/`scanf` are subsets. Check the local headers
  before using uncommon calls. A missing runtime symbol fails at link time.
- `scanf` has no `%f`, scansets, `%n`, or `%p`; `printf` lacks `+`, space, `#`,
  and `*` width/precision support.
- Stack and heap share the CP/M transient area. Keep large buffers
  static/global, size `-stack N` deliberately (default 512), and use
  `dcc-stack-check=true`/`-fstack-check` for deep paths and VLAs.
- Inputs and outputs must be 8.3-clean and uppercase-safe.
- An unfound `<header.h>` is silently skipped, causing implicit-`int` calls;
  a call can link if DCCRTL supplies its symbol. An unfound `"header.h"` is
  fatal. Verify prototypes came from the intended include path.
- Supported pragmas: `#pragma once`, `stack_check(on|off)`,
  `push_macro("NAME")`, and `pop_macro("NAME")`. Unknown pragmas are ignored.

## Build with `dccmake`

Normal pipeline: compile with `dcc` -> optionally `dccpeep` -> strip DCCRTL ->
assemble with `m80c` -> link with `l80c`. Do not hand-edit generated
`RTLMIN.MAC`.

```sh
dccmake foo.c dcc-output=FOO dcc-peep=true
"${NTVCM_DIR}/ntvcm" build/FOO.COM
```

Project builds use `dccmake.txt`:

```text
dcc-input=foo.c, bar.c
dcc-output=FOO
dcc-stack-bytes=768
dcc-runtime=${DCC_DIR}/DCCRTL.MAC
dcc-include-directory=${DCC_DIR}, ../COMMON
```

Command-line `key=value` arguments override the file. Values may contain
`${NAME}` environment references. Uppercase `-I <dir>` is repeatable for
additional header directories:

```sh
dccmake -I "${DCC_DIR}" -I ../COMMON -I ../MYLIB
```

`dcc-input`/positional `.c` inputs add linked C modules; `-I` adds only header
search paths. Tools on `PATH` do not automatically establish the C include path.

### Complete `dccmake.txt` option inventory

`dccmake -help` remains authoritative. Current settings are:

| Group | Settings |
| --- | --- |
| Sources/projects | `dcc-input`, `dcc-projects` |
| Output | `dcc-output`, `dcc-output-format`, `dcc-build-dir`, `dcc-strip-unused` |
| Fixed-address libraries | `dcc-exports`, `dcc-library-api`, `dcc-contract-only`, `dcc-library-host-dir`, `dcc-library-linker` |
| Stack/optimization | `dcc-stack-bytes`, `dcc-stack-check`, `dcc-no-narrow`, `dcc-peep`, `dcc-peep-debug`, `dcc-debug` |
| Compiler inputs | `dcc-include-directory` (`dcc-include`), `dcc-define` (`dcc-defines`), `dcc-undefine` (`dcc-undefines`) |
| Format overrides | `dcc-floatio`, `dcc-no-floatio`, `dcc-flongio`, `dcc-no-longio`, `dcc-hexio`, `dcc-no-hexio`, `dcc-octio`, `dcc-no-octio` |
| Host tools | `dcc-tool`, `dccpeep-tool`, `dccrtlstrip-tool`, `m80c-tool`, `l80c-tool`, `dcc-runtime` |
| Emulated tools | `dcc-use-emulated-m80`, `dcc-use-emulated-l80`, `m80-command`, `l80-command`, `ntvcm-tool`, `ntvcm-args` |

Useful CLI aliases include `-fstack-check`, `-stack N`, `-I`, `-D`, `-U`, `-g`,
`-gline`, and `-femulated-m80`/`-femulated-l80`.

### Composite projects

A root file contains only `dcc-projects`; each child directory has its own
`dccmake.txt`. Children run in listed order and stop on the first failure;
relative paths resolve from each child.

```text
dcc-projects=lib, doctor, docgen
```

For ISAM, the `lib` child generates its typed bank library and host API before
`doctor` and `docgen` compile `B1HOST.C` plus BANKSDK modules. `dcc-projects`
must remain in the root config, not a command-line override.

## Test and debug

Use the narrowest check that proves the changed behavior:

1. Read the app's README, `dccmake.txt`, and existing tests.
2. Run host/unit tests for separable logic.
3. Run `dccmake` and verify `build/<OUTPUT>.COM`.
4. Use the app's `ntvcm` regression or checked-in target script.
5. Use the project Apple-container CP/M environment only when testing repository
   BIOS, DXSVC, terminal/browser I/O, or disk integration.

For system regressions after emulator, BIOS, BDOS, or banked-memory changes:

```sh
python3 scripts/z80_container.py test
```

This is not an app-specific regression.

For manual integration, build with `dccmake`, use
`Apps/build-cpm-app-disks.py` for full disk updates or install a single `.COM`
into a temporary/source disk, then run
`python3 scripts/z80_container.py start`. Never write into the active
`build/cpm-session/`. Check keys/output/service results and a clean CP/M prompt.
Stop the session before refreshing disks; persist deliberate changes with
`src/disks/save_session_disk.py`.

For isolated integration, use temporary copies of all four 512 KiB images and
distinct ports when another session is running. Stop the session when done;
Ctrl+] exits the launcher and Ctrl+C interrupts a CP/M application.

For source debugging, use **DCC CP/M: Debug active C file in Apple container**.
Keep matching `.COM` and `.DBG` outputs together; target I/O is available at
`http://127.0.0.1:8081/`.

## Top pitfalls

Avoid 16-bit overflow, signed-byte mistakes, host-sized `int` assumptions,
double precision, stack/heap collision, non-8.3 names, missing-header false
confidence, unsupported library/stdio behavior, plain `inline`, and inlining
code into a `.COM` too large for its workload.

When behavior is unverified, check the local DCC headers, a nearby working app,
and a complete `dccmake` link build—not compilation alone.
