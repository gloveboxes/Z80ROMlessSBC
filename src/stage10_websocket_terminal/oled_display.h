#ifndef Z80_OLED_DISPLAY_H
#define Z80_OLED_DISPLAY_H

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif
/* Core 0 only: shares the I2C bus with the speaker bridge. */
void z80_oled_service(bool updates_allowed);
/* Core 0, between transfers: select the loading screen or normal status. */
void z80_oled_set_booting(bool booting);
/* Core 0 on the loading screen, with the shared bus idle: show the bytes
 * of an SRAM bank completed, in KiB. Returns when the transfer finishes. */
void z80_oled_show_boot_progress(bool verifying, unsigned bank,
                                 unsigned completed, unsigned total);
/* As above: replace the heading with BOOT FAILED and give a reason of up to
 * 21 characters. It stays on screen until reboot. */
void z80_oled_show_boot_failure(const char *reason);
/* Core 1 publishes AP state; core 0 alone changes the screen. */
void z80_oled_set_portal_active(bool active);
/* Core 1 publishes the connected station SSID, or "" when disconnected. */
void z80_oled_set_wifi_ssid(const char *ssid);
/* Core 1 publishes signal strength as 1-4 bars, or 0 when unavailable. */
void z80_oled_set_wifi_signal_bars(unsigned bars);
/* True after the selected screen is acknowledged, or if the OLED is absent. */
bool z80_oled_quiescent(void);
void z80_oled_print_status(void);
#ifdef __cplusplus
}
#endif

#endif
