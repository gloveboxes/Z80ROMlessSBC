# Apps by drive

At `A>`, type `C:` to switch to drive C, then `DIR` to list its files.
Switch to the indicated drive and type the app name without `.COM`.
The last column shows startup examples or keys to use inside the app.

| Drive | App | What it does | Try it |
| --- | --- | --- | --- |
| A: | `MBASIC` | Microsoft BASIC-80 5.2 (Rev. 5.21) interpreter | Enter `PRINT 2+2`, then `SYSTEM` to exit. |
| B: | `SUBMIT` | Runs a batch of CP/M commands from a `.SUB` file | `SUBMIT JOB` runs `JOB.SUB`. |
| C: | `BREAKOUT` | Bounce the ball to clear bricks | Arrows move, `Space` launches, `H` pauses for help, `S` toggles sound. |
| C: | `CALC` | Calculator with 1024-bit integers, powers and modulus | Try `2^100`, `/help` or `/bye`. |
| C: | `CHAT` | Chat with models on a [local Ollama server](../system/io-ports.md#ollama-configuration) | `CHAT -H` shows setup. In chat, use `/history`, `/reset` or `/quit`. |
| C: | `CHESS` | Play against the computer | `1`-`3` set difficulty, `Space` selects and moves, `T` suggests a move. |
| C: | `EDIT` | Nano-inspired text editor | `EDIT NOTES.TXT`. `Ctrl-W` shows help, `Ctrl-F` finds text. |
| C: | `ENV` | Manage persistent environment variables | `ENV` opens the editor. Try `ENV COUNT=0`, then `ENV COUNT+1` to increment. |
| C: | `FT` | [Download files over HTTP or HTTPS](../system/io-ports.md#http-and-https-file-transfer) | Set the base URL in `SETTINGS`. Use `FT -G` for text or `FT -GB` for binary. |
| C: | `HANGMAN` | Guess a hidden word | Type letters `A`-`Z`. `Esc` quits. |
| C: | `MANCALA` | African bean-sowing game | `1`-`6` select a pit, `Space` sows, `U` undoes, `E`/`M`/`H` set difficulty. |
| C: | `SETTINGS` | Configure persistent system and app settings | Run `SETTINGS` and select a menu option. |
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
