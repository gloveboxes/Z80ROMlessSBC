# Developer Workflow

1. [Set up the build tools](../system/firmware-build.md#shared-application-disks)
   and run `git -C Apps switch main` from the project root.
   Create your app under `Apps/`, for example `Apps/disk-c-apps/MYAPP/`
   for drive C. Follow a nearby app's `dccmake.txt` for a C project. When
   building an app agentically, reference the `@z80-cpm-dcc-apps` skill.
2. Run the default VS Code build task,
   **12 - Build CP/M application disks**. It compiles the applications, then
   installs the resulting `.COM`, `.LIB` and `.BAS` files into the selected
   local disk images.
3. Run **09 - Run interactive CP/M emulator (Docker)** and test the app on its
   drive before deploying. The [interactive emulator](../cpm-dcc/interactive.md)
   runs on macOS, Linux or Windows.
4. Back up files you want to keep on the board. After task 12 builds the disk,
   run **04 - Flash Pico - CP/M disks** and choose that drive. Choose **All
   drives (A-D)** only when the matching boot package and every disk should be
   replaced. For a drive C app, choose **C**. Follow the
   [deployment checks](../system/firmware-build.md#deployment-task-requirements);
   the selected drive is replaced in full, not just the app.
5. Commit and push your app and tests inside `Apps/`, then create a pull
   request against
   [gloveboxes/z80-cpm-dcc-apps](https://github.com/gloveboxes/z80-cpm-dcc-apps).
   After it is merged, record the updated submodule commit in this repository.

For AI-assisted development, use the [project skills](../agent-skills-and-tasks.md):
`z80-cpm-dcc-apps` for C development and testing, `z80-cpm-dcc-apps-sounds`
for audio, `banked-memory-apps` for bank 1 libraries and `flash-cpm-disks`
for disk-only updates.
