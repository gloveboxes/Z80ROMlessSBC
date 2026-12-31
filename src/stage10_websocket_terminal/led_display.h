#ifndef Z80_LED_DISPLAY_H
#define Z80_LED_DISPLAY_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Optional four-character, 14-segment HT16K33-compatible (VK16K33) display on
 * the OLED/speaker bus.
 * IN restarts framing and returns 1 if the display answered at startup, or 0.
 * OUT packets: an operation byte, then its little-endian data. */
#define Z80_LED_DISPLAY_PORT 0x16

enum {
  Z80_LED_DECIMAL = 1,    /* int16: -999..9999, right aligned. */
  Z80_LED_HEX = 2,        /* uint16: four digits. */
  Z80_LED_TEXT = 3,       /* Four ASCII bytes; bit 7 lights the decimal point. */
  Z80_LED_BRIGHTNESS = 4, /* uint8: 0..15. */
};

/* Core 0 startup, with the shared bus idle: find and clear the display. */
void z80_led_display_init(void);

/* Core 0 PIO IRQ: bounded packet collection; the newest value replaces any
 * value not yet shown. No conversion or I2C work happens here. */
void z80_led_display_out(uint8_t value);
uint8_t z80_led_display_in(void);
/* Core 0 main loop and bus-grant wait: nonblocking shared-bus service. */
void z80_led_display_service(bool updates_allowed);
void z80_led_display_print_status(void);

#ifdef __cplusplus
}
#endif
#endif
