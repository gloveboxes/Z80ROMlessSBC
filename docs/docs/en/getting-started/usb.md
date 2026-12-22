# Connect over USB

Use USB serial to run CP/M without Wi-Fi or to configure the board when you
can't use the captive portal. With the PCB already powered, connect the
Pico's Micro-USB data cable and open its serial port.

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

On Linux and macOS, replace the example device with the Pico's actual port.

## Configure Wi-Fi and other settings over USB

Press **Ctrl+]**, release both keys, then press **c** to open **System
configuration**. The menu opens automatically when Wi-Fi is not configured.
For **USB-only use**, press **Q** at the main menu, then **Enter** to get a
CP/M prompt. No network settings are required.

| Menu | What to configure |
| --- | --- |
| **1. Wi-Fi** | Press **C** to enter the 2.4 GHz SSID and password, or **U** to clear saved credentials. |
| **3. Ollama chat** | Enter the server's LAN IPv4 address. Choose an installed model by number or enter the model name, then set the token limit and temperature. |
| **4. OpenWeatherMap** | Press **C** to enter the API key, location and units. |
| **5. Timezone** | Press **C** to enter a POSIX timezone string, such as `AEST-10` for UTC+10. |

Press **S** to review settings. Press **Q** to leave a submenu and **Q** at
the main menu to return to CP/M. Save any CP/M work before configuring the
board: quitting after a Wi-Fi, weather or timezone change safely reboots it.
If you configured Wi-Fi, reconnect the serial terminal if needed after the
reboot, then press **Ctrl+]**, then **s** to check the IP address.

You can also run [**`C:SETTINGS`**](wifi.md#configure-environment-variables-with-settings)
at the serial CP/M prompt, including to set the `FT` base URL. To end the
serial session, close PuTTY or press **Ctrl+A**, then **Ctrl+X** in picocom.
