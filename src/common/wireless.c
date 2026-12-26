#include "io_service.h"

#include <stdio.h>

#include "pico/cyw43_arch.h"
#include "pico/stdlib.h"

#define RADIO_RETRY_MS 5000

static bool radio_ready;
static absolute_time_t radio_retry;
static bool led_state;

static bool apply_led(bool value) {
  return cyw43_gpio_set(&cyw43_state, CYW43_WL_GPIO_LED_PIN, value) == 0;
}

void z80_wireless_reset(void) {
  cyw43_arch_deinit();
  // The SDK keeps the PIO and DMA claims of a chip that failed to start.
  cyw43_ll_deinit(&cyw43_state.cyw43_ll);
  radio_ready = false;
  radio_retry = make_timeout_time_ms(RADIO_RETRY_MS);
}

bool z80_wireless_init(void) {
  if (radio_ready || !time_reached(radio_retry))
    return radio_ready;
  int result = cyw43_arch_init();
  if (result != PICO_OK) {
    radio_retry = make_timeout_time_ms(RADIO_RETRY_MS);
  } else if (apply_led(led_state)) {
    // The first command powers the chip and loads its firmware.
    radio_ready = true;
    return true;
  } else {
    z80_wireless_reset();
  }
  printf("[wireless] FAIL: radio start=%d; retry in 5 seconds.\n", result);
  return false;
}

io_service_error_t z80_service_led(bool write, bool *state) {
  if (!z80_wireless_init() || (write && !apply_led(*state)))
    return IO_SERVICE_UNAVAILABLE;
  if (write)
    led_state = *state;
  *state = led_state;
  return IO_SERVICE_OK;
}
