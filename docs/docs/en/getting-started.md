# Getting started

## Clone the project

Clone recursively to include the shared CP/M apps in `Apps/`, the emulator
container and the other submodules. On Windows, enable Developer Mode and
run `git config --global core.symlinks true` before cloning.

```sh
git clone --recurse-submodules https://github.com/gloveboxes/Z80ROMlessSBC.git
cd Z80ROMlessSBC
```

If you cloned without `--recurse-submodules`, run this from the project root:

```sh
git submodule update --init --recursive
```

## What you need

- A Windows, macOS or Linux computer with a browser and a USB serial terminal.
- A 2.4 GHz Wi-Fi network for the Raspberry Pi Pico 2 W's browser terminal.
  You can also use CP/M over USB without Wi-Fi.
- A regulated **5 V USB-C supply** for the Z80-Nexus PCB. A USB Power
  Delivery (PD) charger works at its default 5 V. The board does not
  negotiate a PD profile. Never supply a higher voltage.
- A **Micro-USB data cable** for the Pico's serial console, firmware flashing
  and disk or app updates. A charge-only cable won't work.

## Connect over USB

Use USB for firmware and disk updates, serial configuration and the CP/M
console. For first-time Wi-Fi without a serial session, use the
[captive portal](#connect-to-wi-fi-using-the-captive-portal).
[Install a serial terminal](toolchain.md#install-a-serial-terminal):
PuTTY on Windows or picocom on macOS and Linux.

1. Power the PCB via USB-C **before** connecting the Pico's Micro-USB cable.
   Disconnect Micro-USB first when powering down.
2. For a blank Pico, follow [full provisioning](system/firmware-build.md#full-provisioning)
   to install Phase 10 firmware and the CP/M disks.
3. With the firmware running, list the serial ports and replace the example
   device below with your Pico's port.

=== "Linux"

    ```sh
    ls /dev/ttyACM*
    picocom --quiet --baud 115200 --flow n /dev/ttyACM0
    ```

=== "macOS"

    ```sh
    ls /dev/cu.usbmodem*
    picocom --quiet --baud 115200 --flow n /dev/cu.usbmodem101
    ```

=== "Windows"

    Find the Pico under **Device Manager > Ports (COM & LPT)**. In PowerShell,
    replace `COM3` with its port and launch PuTTY:

    ```powershell
    putty.exe -serial COM3 -sercfg "115200,8,n,1,N"
    ```

## Connect to Wi-Fi using the captive portal

When Phase 10 firmware is running without saved Wi-Fi credentials, the Pico
creates its own setup network a few seconds after CP/M starts.

1. Power the board and close any USB serial terminal. The OLED shows
   `JOIN WI-FI`, the setup network name and its IP address.
2. On your computer or phone, join the **Z80-Nexus-Setup** Wi-Fi network.
   Stay connected if your device reports that the network has no Internet access.
3. Open the Wi-Fi sign-in prompt, or enter **`http://192.168.4.1/`** in a browser.
4. Enter your 2.4 GHz Wi-Fi network name (SSID) and password. Use
   **Show password** to check your entry. Leave the password blank for an open network.
5. Select **Save and connect**. The Pico saves the credentials, closes the setup
   network and connects to your Wi-Fi without rebooting.
6. Reconnect your computer or phone to the same Wi-Fi network. The OLED now
   shows the Pico's IP address. Use it to [open the CP/M terminal](#reach-the-cpm-prompt).

![Z80 Nexus captive portal showing the network name and password fields and Save and connect button](images/captive-portal.png){ width="486" }

The setup network is open and uses unencrypted HTTP. Use it in a trusted
location, or configure Wi-Fi over USB. If the saved credentials are incorrect,
correct them using the serial configuration below.

## Configure Wi-Fi, weather and chat over USB

In the serial terminal, press **Ctrl+]**, release both keys, then press **c** to open
**System configuration**. It opens automatically if Wi-Fi credentials are
missing. Save any CP/M work first: exiting after Wi-Fi or weather changes
reboots the board.

1. **Wi-Fi:** Select **1**, then **C**. Enter the 2.4 GHz network name
   (SSID) and password. Press **Q** to return to the main menu and **Q**
   again to exit. After reboot, reconnect if needed. Press **Ctrl+]**
   then **s** to check that the Pico has an IP address.
2. **OpenWeatherMap (optional):** Reopen setup with **Ctrl+]** then **c**.
   Select **4**, then **C**. Enter your [OpenWeatherMap API key](https://home.openweathermap.org/api_keys),
   location (for example, `Sydney,AU`) and units (`metric`, `imperial` or
   `standard`). Press **Q** to return to the main menu.
3. **Ollama (optional):** From the main menu, select **3**. Enter the LAN
   IPv4 address of your [Ollama server](system/io-ports.md#ollama-configuration).
   It must be reachable from the Pico on port `11434`. Choose an installed
   model by number, then set the token limit and temperature.

Press **S** to review settings and **Q** at the main menu to exit.
Passwords and API keys are masked on screen but stored in plaintext on the
Pico. Close the PuTTY window or exit picocom with **Ctrl+A**, then **Ctrl+X**.

## Check Wi-Fi signal strength

Once connected, the OLED displays the network name (`ID`), IP address (`IP`)
and uptime (`UP`). The bars at the right of the uptime row indicate the
received Wi-Fi signal strength (RSSI) in decibels relative to one milliwatt (dBm).
Values closer to zero indicate a stronger signal.

| Bars | Signal strength | Quality |
| --- | --- | --- |
| <span class="wifi-signal-bars" role="img" aria-label="Four bars"><span></span><span></span><span></span><span></span></span> | -50 dBm or stronger | Excellent |
| <span class="wifi-signal-bars" role="img" aria-label="Three bars"><span></span><span></span><span></span></span> | -60 to -51 dBm | Good |
| <span class="wifi-signal-bars" role="img" aria-label="Two bars"><span></span><span></span></span> | -70 to -61 dBm | Fair |
| <span class="wifi-signal-bars" role="img" aria-label="One bar"><span></span></span> | Below -70 dBm | Weak |
| None | Unavailable | Disconnected or signal unavailable |

The Pico checks signal strength when Wi-Fi connects and every 15 seconds.
The bars update only when the signal level changes. See the
[OLED status display](implementation/phase-10-websocket.md#ssd1315-status-oled)
for details.

## Reach the CP/M prompt

Open `http://<pico-ip>/` in a browser on the same network and press **Enter**.
At `A>`, type `C:` to switch drives, then `DIR` to list files.
Try `CLOCK` to check the weather or `CHAT` to talk to your model.
To try the editor, run `EDIT NOTES.TXT`, type a line, press `Ctrl-O` to
save and `Ctrl-Q` to quit.

## Apps by drive

Switch to the indicated drive and type the app name without `.COM`.
The last column shows startup examples or keys to use inside the app.

| Drive | App | What it does | Try it |
| --- | --- | --- | --- |
| A: | `MBASIC` | Microsoft BASIC-80 5.2 (Rev. 5.21) interpreter | Enter `PRINT 2+2`, then `SYSTEM` to exit. |
| B: | `SUBMIT` | Runs a batch of CP/M commands from a `.SUB` file | `SUBMIT JOB` runs `JOB.SUB`. |
| C: | `BREAKOUT` | Bounce the ball to clear bricks | Arrows move, `Space` launches, `H` pauses for help, `S` toggles sound. |
| C: | `CALC` | Calculator with 1024-bit integers, powers and modulus | Try `2^100`, `/help` or `/bye`. |
| C: | `CHAT` | Chat with models on a [local Ollama server](system/io-ports.md#ollama-configuration) | `CHAT -H` shows setup. In chat, use `/history`, `/reset` or `/quit`. |
| C: | `CHESS` | Play against the computer | `1`-`3` set difficulty, `Space` selects and moves, `T` suggests a move. |
| C: | `EDIT` | Nano-inspired text editor | `EDIT NOTES.TXT`. `Ctrl-W` shows help, `Ctrl-F` finds text. |
| C: | `ENV` | Manage persistent environment variables | `ENV` opens the editor. Try `ENV COUNT=0`, then `ENV COUNT+1` to increment. |
| C: | `FT` | [Download files over HTTP or HTTPS](system/io-ports.md#http-and-https-file-transfer) | Set `HTTP_BASE_URL` in `ENV`. Use `FT -G` for text or `FT -GB` for binary. |
| C: | `HANGMAN` | Guess a hidden word | Type letters `A`-`Z`. `Esc` quits. |
| C: | `MANCALA` | African bean-sowing game | `1`-`6` select a pit, `Space` sows, `U` undoes, `E`/`M`/`H` set difficulty. |
| C: | `SHEETS` | Spreadsheet with formulas and cell references | `SHEETS COSTS.SHT`. `Ctrl-W` shows help, `Ctrl-O` saves, `Ctrl-Q` quits. |
| C: | `SNAKE` | Eat red blocks without hitting the walls or yourself | Steer with the arrows. `Esc` quits. |
| C: | `SOLITAIR` | Solitaire card game | `R` draws, `T` suggests a move, `U` undoes, `N` deals again. |
| C: | `SOUND` | Run the speaker demo or play a preset or tone | `SOUND HELP` shows options. `SOUND LIST` lists presets 1-63. Try `SOUND F=440 D=1000`. |
| C: | `TETRIS` | Fit falling blocks into complete rows | Up rotates, Down soft-drops, `Space` drops immediately. |
| C: | `TICTAC` | Tic-tac-toe on a 5 x 5 board. Get four in a row to win. | Arrows move, `Space` places a mark, `T` suggests a move. |
| D: | `DOCTOR` | Clinic demo that stores patients and visits using the bank 1 ISAM library | `DOCTOR /V` checks tables and relationships before startup. |

`SOUND P=<number>` plays in the background by default (`W=0` or `W=FALSE`).
Engine (4), heartbeat (6), low health (39) and time warning (40) **repeat
indefinitely** until another sound replaces them or you stop playback.

To limit playback, use `D=<milliseconds>` (1-65535). For example,
`SOUND P=4 D=3000` plays the engine for up to three seconds. `D` waits
until the sound ends or the limit expires. Without `D`, `W=1` or `W=TRUE`
waits for the sound to finish or stops a repeating sound after 1.2 seconds.

For a tone, use `SOUND F=<frequency> D=<milliseconds>`. Frequency is in hertz;
both values range from 1 to 65535. For example, `SOUND F=440 D=1000` plays
440 Hz for one second and returns immediately. Add `W=1` or `W=TRUE` to wait
for the tone to finish.

## Build and share an app

1. [Set up the build tools](system/firmware-build.md#shared-application-disks)
   and run `git -C Apps switch main` from the project root.
   Create your app under `Apps/`, for example `Apps/disk-c-apps/MYAPP/`
   for drive C. Follow a nearby app's `dccmake.txt` for a C project. When
   building an app agentically, reference the `@z80-cpm-dcc-apps` skill.
2. Run the default VS Code build task,
   **12 - Build CP/M application disks**. It compiles the applications, then
   installs the resulting `.COM`, `.LIB` and `.BAS` files into the selected
   local disk images.
3. Run **09 - Run interactive CP/M emulator (Docker)** and test the app on its
   drive before deploying. The [interactive emulator](cpm-dcc/interactive.md)
   runs on macOS, Linux or Windows.
4. Back up files you want to keep on the board. After task 12 builds the disk,
   run **04 - Flash Pico - CP/M disks** and choose that drive. Choose **All
   drives (A-D)** only when the matching boot package and every disk should be
   replaced. For a drive C app, choose **C**. Follow the
   [deployment checks](system/firmware-build.md#deployment-task-requirements);
   the selected drive is replaced in full, not just the app.
5. Commit and push your app and tests inside `Apps/`, then create a pull
   request against
   [gloveboxes/z80-cpm-dcc-apps](https://github.com/gloveboxes/z80-cpm-dcc-apps).
   After it is merged, record the updated submodule commit in this repository.

For AI-assisted development, use the [project skills](agent-skills-and-tasks.md):
`z80-cpm-dcc-apps` for C development and testing, `z80-cpm-dcc-apps-sounds`
for audio, `banked-memory-apps` for bank 1 libraries and `flash-cpm-disks`
for disk-only updates.

## Star the project

If you're enjoying Z80-Nexus, visit the
[GitHub repository](https://github.com/gloveboxes/Z80ROMlessSBC) and click
**Star** at the top right. It helps other retro-computing fans discover the project.
