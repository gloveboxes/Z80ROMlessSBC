# Agent Instructions

Z80ROMlessSBC is a ROMless Z80 computer supervised by a Raspberry Pi Pico 2 W.
The repository includes firmware, CP/M applications/images, hardware and documentation.

## Standing Context

- [README.md](./README.md) is the concise entry point;
  [docs/docs/en/](./docs/docs/en/) is the engineering and bring-up specification.
- Maintained implementation lives in [src/](./src/), [examples/](./examples/),
  [scripts/](./scripts/) and [hardware/](./hardware/).
  Documentation code excerpts explain invariants; they are not canonical source.
- Change generators rather than hand-editing generated artifacts. Use maintained
  build, validation and deployment tools instead of ad hoc replacements.

## Build and Test

Run from the repository root. Use terminal CMake: the VS Code CMake Tools
extension is unreliable here, so its failures are not build evidence.

- Firmware and CP/M images: `cmake -S . -B build -G Ninja -DPICO_BOARD=pico2_w`
  then `cmake --build build --target z80_cpm_images -j`
- CP/M host tests: `python3 -m unittest discover -s src/cpm -p 'test_*.py' -v`
- Z80 control/native tests: `npm run test:control`
- Z80 execution tests: `python3 scripts/z80_container.py test`; host DCC builds
  required fixtures and the container runs `emulator_z80_test.py` first. Use
  `--test <name>_z80_test.py` to select one execution test.
  Add an independently checked regression for each emulator bug.
- Disks: the only sources are the 512 KiB images in `src/disks/native/`, the same
  format the emulator and Pico flash use. Keep changes with
  `src/disks/save_session_disk.py` (emulator session) or `refresh_drive_b.py`.
- KiCad DIP/SMT: `PYTHON=.venv-kicad/bin/python npm run kicad` / `npm run kicad:smt`
- Docs: `docs/docs/.venv/bin/mkdocs build --strict -f docs/docs/mkdocs.yml`

## Hardware Safety

- Never connect a 5 V output to a Pico GPIO; buffer or translate every 5 V input.
- Apply external +5 V before USB and remove USB first. Never tie external +5 V
  to `VBUS`; an installed unpowered 5 V IC is not an absent socketed device.
- Pico never masters memory buses; changing the current architecture requires
  an explicit redesign request.
- Verify pinouts, package suffixes and active-low polarity against the exact
  datasheet, not memory.

## Working Rules

- Preserve unrelated worktree changes. Keep changes scoped and update directly
  related documentation and generated outputs together.
- Run the smallest relevant checks, expanding with the change's impact.
  Report commands, results and any unverified behavior explicitly.
- Distinguish calculations, host/emulator tests and physical measurements.
  A successful build or ERC/DRC check does not qualify hardware or timing.
- Builds do not authorize flashing, resets, instrument changes, uploads or
  manufacturing orders. Obtain authorization before affecting external systems.
- Keep credentials out of source, logs and commits.
- Docs are concise and describe only the current design; use the `mkdocs-docs`
  skill when editing them.
- This project is greenfield with one user. Describe only the current design:
  no legacy designs, compatibility paths, migration notes or historical wording
  ("legacy", "superseded", "no longer", "formerly") in code, docs or skills.

## On-Demand Workflows

Use the matching skill package in [.github/skills/](./.github/skills/) and load
only the references needed for the task. `.github/skills` is the Copilot-owned
source of truth. `.claude/skills` and `.agents/skills` (Claude and Codex) are
Git symlinks to it, not independent copies; edit only `.github/skills`.
Validate the layout with `python3 scripts/verify_agent_skill_links.py`.
On Windows, use `py -3 scripts/verify_agent_skill_links.py`, enable Developer
Mode, and set `git config --global core.symlinks true` before cloning.
