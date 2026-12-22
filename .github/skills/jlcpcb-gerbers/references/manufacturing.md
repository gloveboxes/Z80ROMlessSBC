# JLCPCB SMT Manufacturing

Use this workflow for the SMT PCB in `hardware/kicad-smt/`. Generate and
review files locally; do not upload, order or approve production without the
user's authorization.

## Source of truth

JLCPCB's current documentation defines manufacturing capabilities and
tolerances:

- <https://jlcpcb.com/capabilities/pcb-assembly-capabilities>
- <https://jlcpcb.com/blog/a-comprehensive-guide-for-optimal-results>

Fetch both pages for new layouts, rule changes or order reviews. This
reference and the generator constants are snapshots, not the authority.
If the published rules differ, follow the current rules and update the
generator and project documentation.

## Build and inspect

1. Inspect the worktree and preserve unrelated changes. Ask the user to save
   and close this SMT project in KiCad. Respect `.lck` files and unsaved edits.
2. From the repository root, run:

   ```sh
   PYTHON=.venv-kicad/bin/python npm run kicad:smt
   ```

   Require a successful exit. The pipeline validates ERC, manifest parity,
   zone-refilled DRC, route budgets, mask/silkscreen checks and BOM/CPL
   consistency before publishing outputs.
3. Inspect the generated Gerber ZIP in
   `hardware/kicad-smt/fabrication/`. Confirm four copper layers, both masks,
   silkscreens, front paste, outline, job metadata, and separate PTH/NPTH
   drills. Check the BOM and CPL against the generated reports.
4. Fix DFM findings in the owning generator. Do not edit the exported Gerbers,
   PCB or CPL by hand. KiCad DRC does not replace JLCDFM review.

## SMT tolerances

The table gives current local targets recorded in
[`hardware/kicad-smt/README.md`](../../../../hardware/kicad-smt/README.md).
Recheck official requirements and JLCDFM findings for each submission.

| Check | Local target |
| --- | ---: |
| Silkscreen stroke | At least 0.16 mm |
| Silkscreen to hole or mask opening | At least 0.20 mm |
| Track to unrelated mask opening | At least 0.155 mm |
| Via to square-cornered mask opening | At least 0.16 mm |
| Solder-mask bridge | At least 0.16 mm or merge the openings |
| Plated slot width | At least 0.82 mm |
| SMT pad to another part's through-hole pad | At least 3.07 mm |
| Copper to board edge | At least 0.20 mm |

These are enforced layout values, not universal JLCPCB minimums. Preserve
rounding margin and follow the current board generator's checks.

## CPL placement review

The generator's corrections are specific to its JLC part models. Review the
uploaded component-placement preview after every CPL change:

| Part | Correction | Preview check |
| --- | --- | --- |
| SOIC/SOP ICs | +270° | Match every pin-1 marker |
| SMT electrolytics | 0° | Positive lead on +5 V |
| USB-C C393939 | 0°, pad-centred | Mouth faces the board edge |
| SMA diodes and chip passives | 0° | Check diode cathodes |
| Q1 MMBT3904 C20526 | +180° | Base, collector and emitter align with pads |
| RV1 Bourns C5791694 | 0° | Wiper terminal lands on pad 2 |

Generating a CPL does not validate placement. Before order approval, inspect
the whole-board image and zoom in on IC pin 1, electrolytic polarity, diode
orientation, USB-C direction and module connectors. Align the preview to the
board outline at the same scale in both axes, then overlay the routed copper
pads to verify each model's position and orientation. Check ambiguous power
and polarity pads against the PCB nets. If a placement is wrong, fix
`scripts/export-jlc-assembly.py`, regenerate the outputs and review a new
preview. Report each assembled part as verified or wrong.

## Order review

- **Board:** FR-4, four layers, 1.6 mm, **108.8 x 60 mm**.
- **Assembly:** Economic PCBA, top side only; check current stock and fees.
- **Finish:** Select LeadFree HASL and verify the live order form.
- Upload the matching Gerber ZIP, JLC BOM and JLC CPL from the same build.
- Confirm the quoted component list and quantities match the generated BOM.
- Check the antenna window, USB-C shell slots and all plated/non-plated holes
  in the production preview.

## Completion

Report the generated ZIP, BOM and CPL paths, local validation results, the
JLC placement-preview verdict, and any outstanding DFM or physical checks.
Without a reviewed placement preview, mark placement unverified. Fabrication
acceptance does not establish electrical, RF or timing qualification; physical
bring-up starts at 1 MHz.
