# Agent skills and VS Code tasks

## Repository skills

GitHub Copilot loads task-specific instructions from
[`.github/skills`](https://github.com/gloveboxes/Z80ROMlessSBC/tree/main/.github/skills).
Use the narrowest skill that matches the work.

`.github/skills` is the source of truth for all agents. `.agents/skills`
(Codex) and `.claude/skills` (Claude) are Git symlinks to that directory.
Do not copy skill files into or edit those aliases directly. Run
`python3 scripts/verify_agent_skill_links.py` on macOS or Linux, or
`py -3 scripts/verify_agent_skill_links.py` on Windows, to verify the on-disk
targets and tracked symlink modes.

Windows requires Developer Mode and
`git config --global core.symlinks true` before cloning. If the links were
checked out as regular files, set that option and restore them in a clean
worktree with `git restore .agents/skills .claude/skills`; re-cloning is the
recommended clean setup.

| Skill | Use it for |
| --- | --- |
| [`banked-memory-apps`](https://github.com/gloveboxes/Z80ROMlessSBC/tree/main/.github/skills/banked-memory-apps) | Bank-0 hosts, bank-1 `.LIB` services, BANKSDK contracts and banked-memory lifecycle/budgets |
| [`flash-cpm-disks`](https://github.com/gloveboxes/Z80ROMlessSBC/tree/main/.github/skills/flash-cpm-disks) | Selective CP/M disk-image flashing without rebuilding firmware |
| [`jlcpcb-gerbers`](https://github.com/gloveboxes/Z80ROMlessSBC/tree/main/.github/skills/jlcpcb-gerbers) | JLCPCB fabrication files, DFM review and partial-SMT BOM/CPL placement |
| [`kicad-pcb`](https://github.com/gloveboxes/Z80ROMlessSBC/tree/main/.github/skills/kicad-pcb) | KiCad schematics, footprints, placement, routing, ERC/DRC and trace validation |
| [`mkdocs-docs`](https://github.com/gloveboxes/Z80ROMlessSBC/tree/main/.github/skills/mkdocs-docs) | Writing, editing, restructuring or validating the MkDocs site |
| [`rigol-scope`](https://github.com/gloveboxes/Z80ROMlessSBC/tree/main/.github/skills/rigol-scope) | Rigol DHO814 capture, triggers, decode, measurements, screenshots and recording |
| [`z80-cpm-dcc-apps`](https://github.com/gloveboxes/Z80ROMlessSBC/tree/main/.github/skills/z80-cpm-dcc-apps) | Writing, building, testing and debugging dcc C applications for Z80 CP/M |
| [`z80-cpm-dcc-apps-sounds`](https://github.com/gloveboxes/Z80ROMlessSBC/tree/main/.github/skills/z80-cpm-dcc-apps-sounds) | DXSVC/DXSDK `snd_*` presets, manual effects, sequences, queueing, priority, events and live updates |
| [`z80-romless-sbc`](https://github.com/gloveboxes/Z80ROMlessSBC/tree/main/.github/skills/z80-romless-sbc) | Pico 2 W/RP2350 firmware, hardware, CP/M images and flash layout, assisted SRAM loading, performance, tests and bring-up |

Use `z80-cpm-dcc-apps-sounds` with `z80-cpm-dcc-apps` when an application
needs audio. Apply `z80-romless-sbc` for firmware or hardware consequences
outside the application.

## VS Code tasks

The task catalog below mirrors
[`.vscode/tasks.json`](https://github.com/gloveboxes/Z80ROMlessSBC/blob/main/.vscode/tasks.json).
Run visible tasks with **Tasks: Run Task**. Hidden setup tasks run automatically
as prerequisites.

Pico firmware build tasks use CMake `Release` mode (`-O3` for C and C++).

!!! warning "Tasks can change files or connected hardware"
    Tasks marked **Pico** interrupt the target board and replace flash only
    after a safety confirmation. Apply external +5 V before USB, remove USB
    first, and save CP/M work before any replacement task. Full-flash and disk
    tasks create no backups.

### Environment setup

| Task | Effect |
| --- | --- |
| **Setup Pico flash environment** | Hidden prerequisite. Creates `.venv-flash` and installs the pinned flash requirements; does not access hardware. |
| **Setup KiCad environment** | Hidden prerequisite. Creates `.venv-kicad` and installs the pinned KiCad requirements. |

### Firmware and CP/M system

| Task | Effect |
| --- | --- |
| **01 - Build and flash Pico - Phase 10 26 MHz firmware (PCB)** | Build the PCB 26 MHz firmware and replace firmware only; preserves CP/M, disks, journal and ENV. |
| **02 - Build and flash Pico - Phase 10 26 MHz firmware and disks (PCB)** | Build the PCB 26 MHz target and replace all 4 MiB, including firmware, CP/M, drives A-D and ENV. |
| **03 - Build and flash Pico - CP/M system and Drive A** | Replace the matching boot package and Drive A; preserves firmware, B-D, journal and ENV. |
| **05 - Build and flash Pico - Phase 10 30 MHz firmware (SMT)** | Experimental 240 MHz Pico / 30 MHz Z80 firmware only. Preserves CP/M, disks, journal and ENV. |
| **16 - Build and flash Pico - Phase 10 20 MHz firmware (Breadboard)** | Build the Breadboard 20 MHz firmware and replace firmware only; preserves CP/M, disks, journal and ENV. |
| **17 - Build and flash Pico - Phase 10 20 MHz firmware and disks (Breadboard)** | Build the Breadboard 20 MHz target and replace all 4 MiB, including firmware, CP/M, drives A-D and ENV. |

### Disk deployment

| Task | Effect |
| --- | --- |
| **04 - Flash Pico - CP/M disks** | Choose A, B, C, D or all drives. Validate and rebuild the flash inputs, then replace the selected slots with read-back verification. **All drives (A-D)** also replaces the matching boot package. |
| **07 - Build and flash Pico - CP/M application disks** | Build the selected drive's apps and shared apps, update its native image, then flash the same drive with read-back verification. Selecting all drives also replaces the matching boot package. |

### CP/M emulator and applications

| Task | Effect |
| --- | --- |
| **09 - Run interactive CP/M emulator (Docker)** | Start CP/M with Docker from the checked-in images on macOS, Linux or Windows, with a browser terminal and audio. Stop with Ctrl+] to save disk changes back for Pico deployment. |
| **10 - Run interactive CP/M emulator (Apple Container, macOS)** | Start the same CP/M workflow with Apple Container on macOS. |
| **11 - Test CP/M system and banked memory in emulator** | Run CP/M boot, banked-memory/BANKSDK, emulator and FT-transfer regressions; does not change Pico or session disks. |
| **12 - Build CP/M application disks** (default build) | Choose A–D or all drives. Build the selected drives' apps and shared apps, then validate and update the corresponding checked-in native images. Flash separately to deploy. |

Stop the emulator before building apps or flashing disks. See
[interactive CP/M](cpm-dcc/interactive.md) for saving and recovery.

### Separate Stage 11 Pico boards

| Task | Effect |
| --- | --- |
| **13 - Build and run Pico - Stage 11 ATtiny85 ISP** | Discover and program the separate Pico 2 W ISP; open its USB console so `P` can program the ATtiny85. |
| **14 - Build and run Pico - Stage 11 ATtiny85 test** | Discover and program the separate Pimoroni Pico Plus 2 W I2C test board, then open its console. |

Confirm the exact board and wiring before accepting either task. Do not select
the Z80 supervisor for Stage 11.

### PCB fabrication

| Task | Effect |
| --- | --- |
| **15 - Build KiCad - SMT JLCPCB fabrication and assembly** | Validate the partial-SMT board and rebuild its Gerber ZIP, JLC BOM and CPL; does not change the DIP board or submit an order. |

Save and close the SMT project in KiCad before running the fabrication task.
