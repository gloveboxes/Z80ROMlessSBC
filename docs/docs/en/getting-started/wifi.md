# Set up over Wi-Fi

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

![Z80 Nexus captive portal showing the network name and password fields and Save and connect button](../images/captive-portal.png){ width="486" }

The setup network is open and uses unencrypted HTTP. Use it in a trusted
location. If the Pico already has saved credentials, the setup network does
not appear. If those credentials don't work, use
[USB serial configuration](usb.md#configure-wi-fi-and-other-settings-over-usb).

## Reach the CP/M prompt

Open `http://<pico-ip>/` in a browser on the same network and press **Enter**
to see the CP/M prompt. Use the browser terminal only on a trusted local
network; it has no authentication or TLS.

## Configure environment variables with SETTINGS

At the CP/M prompt, run **`C:SETTINGS`**. It saves each change to the Pico's
persistent environment (ENV). Select a menu number and press **Enter**:

| Options | What to configure |
| --- | --- |
| **1–2** | Wi-Fi SSID and password. Skip these if the captive portal already connected you. |
| **3–6** | [Ollama chat](../system/io-ports.md#ollama-configuration): set the server's LAN IPv4 address first, then choose an installed model. Set the reply token limit and temperature if needed. |
| **7–9** | [OpenWeatherMap](../system/io-ports.md#openweathermap-weather): enter your [API key](https://home.openweathermap.org/api_keys), location (for example `Sydney,AU`) and units. |
| **10** | Timezone: `+0` for UTC, a fixed offset such as `+11`, or a POSIX timezone string with daylight-saving rules. |
| **11** | [File transfer](../system/io-ports.md#http-and-https-file-transfer): set the `FT` server base URL, for example `https://files.example.org/`. |

At a value prompt, press **Enter** on a blank line to keep the current value
or type `/clear` to clear it. If weather units are unset, choose from the
numbered list. Enter **0** at the main menu to exit.

Wi-Fi changes made in `SETTINGS` take effect after reboot. Save any CP/M
work first, then choose **12. Reboot system** and confirm with **Y**. If the
network or IP address changes, reconnect using the address shown on the OLED.
The captive portal applies its initial Wi-Fi settings without a reboot.

Passwords and API keys are masked in the settings menus but stored as
plaintext in ENV.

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
[OLED status display](../implementation/phase-10-websocket.md#ssd1315-status-oled)
for details.
