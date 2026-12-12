# Z80 ROMless SBC

![Z80 ROMless SBC project banner](docs/docs/en/images/banner.svg)

This repository contains a work-in-progress engineering specification and
reference implementation for a ROMless Z80 computer supervised by a Raspberry
Pi Pico 2 W. The design has not yet been physically built or qualified; treat
all electrical and timing claims as proposed until the staged bench tests pass.

## Clone the project

Clone recursively to include the shared CP/M applications in `Apps/` and the
other submodules:

```sh
git clone --recurse-submodules https://github.com/gloveboxes/Z80ROMlessSBC.git
```

If you already cloned without `--recurse-submodules`, run this from the project
directory:

```sh
git submodule update --init --recursive
```

If you plan to edit the shared apps, run `git -C Apps switch main` from the
project root. Commit app changes in `Apps/`, then record the updated
submodule commit in this repository.

GitHub Copilot's [`.github/skills`](.github/skills) tree is the source of truth
for Codex and Claude. Their `.agents/skills` and `.claude/skills` directories
are symlinks to it; edit skill files only through `.github/skills`.

On Windows, enable Developer Mode and run
`git config --global core.symlinks true` before cloning. macOS and Linux checkouts can validate the links with:

```sh
python3 scripts/verify_agent_skill_links.py
```

On Windows, use `py -3 scripts/verify_agent_skill_links.py`.

Then open the `Z80ROMlessSBC` directory in a terminal or VS Code.

## Documentation

- [Browse the MkDocs source](docs/docs/en/index.md)
- [Read the published documentation](https://gloveboxes.github.io/Z80ROMlessSBC/)
- [Follow the staged breadboard implementation plan](docs/docs/en/implementation/index.md)
- [Review the KiCad schematic](hardware/kicad/exports/z80_romless_sbc.pdf)
- [Choose a PCB: DIP or partial-SMT](docs/docs/en/pcb/variants.md)

The documentation covers the component inventory, pin maps, voltage domains,
breadboard construction, Z80-assisted loading, firmware architecture, CP/M storage,
DHO814/DSLogic Plus measurements, and the complete phase-by-phase bring-up
procedure.

Phases 0-10 build the three-BB830 breadboard prototype. Two four-layer PCBs
implement the same assisted-loader circuit: an **85 x 96 mm DIP / through-hole
board** for hand assembly, and a **98.3 x 60 mm partial-SMT board** for JLCPCB
assembly. DIP is the budget-oriented option for one hand-built machine;
partial-SMT reduces hand-soldering and uses a different SRAM part.
Each PCB's 20 MHz target requires separate qualification. All builds use
fixed HCT32 logic and Z80-executed RAM loading, with no PLD programmer or
address expander.

## Related projects

Build C applications, package CP/M disks, and run them on this Z80 computer.
The supplied disks already include a default set of applications.

<table>
  <tr>
    <td width="50%" valign="top">
      <a href="https://davidly.github.io/dcc/">
        <img src="docs/docs/en/images/projects/dcc.svg" width="64" height="64" alt="DCC C Compiler" /><br />
        <strong>DCC C Compiler</strong>
      </a>
      <p>Build Z80 CP/M applications on Windows, macOS, or Linux. C89 with selected C99/C11 features.</p>
      <a href="https://davidly.github.io/dcc/">Explore DCC ↗</a>
    </td>
    <td width="50%" valign="top">
      <a href="https://gloveboxes.github.io/Altair-8800-AI-Edition/">
        <img src="docs/docs/en/images/projects/altair.svg" width="64" height="64" alt="Altair 8800 AI Edition" /><br />
        <strong>Altair 8800 AI Edition</strong>
      </a>
      <p>Explore CP/M applications and build Altair disk images for deployment to this project's Pico flash storage.</p>
      <a href="https://gloveboxes.github.io/Altair-8800-AI-Edition/">Explore Altair ↗</a>
    </td>
  </tr>
</table>

See the [application and disk workflow](https://gloveboxes.github.io/Z80ROMlessSBC/related-projects/)
when you reach Phases 9–10, after completing the earlier hardware bring-up tests.

## Build

Configure and build the Pico firmware and CP/M artifacts from the repository
root:

```sh
cmake -S . -B build -G Ninja \
  -DPICO_BOARD=pico2_w
cmake --build build --target z80_cpm_images -j
```

In VS Code, open the repository folder and select **Terminal → Run Task** to
choose a build or build-and-flash task for your hardware's current phase. See
the [VS Code deployment options](docs/docs/en/system/firmware-build.md#vs-code-deployment-options)
and [toolchain setup](docs/docs/en/toolchain.md) for prerequisites and flash safety.

Phase 10 builds on the Phase 9 automatic loader.
Wi-Fi credentials and the remote-FS server address are provisioned over USB
with Ctrl-] n and stored in ENV, not compiled into firmware. The browser
terminal takes over CP/M while connected and returns it to USB on disconnect.

See [Firmware and CP/M build](docs/docs/en/system/firmware-build.md) for
prerequisites and provisioning, and [Building the documentation](docs/docs/en/development/building-docs.md)
for MkDocs and local preview commands.
