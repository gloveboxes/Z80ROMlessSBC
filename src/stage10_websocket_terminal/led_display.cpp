#include "led_display.h"
#include "display_i2c.h"
#include "hardware/sync.h"
#include "pico/stdlib.h"
#include "z80sbc/ram_func.h"
#include "z80sbc/ram_timer.h"

#include <cstdio>

namespace led_display {
namespace {
constexpr uint8_t ADDRESS = 0x70;
constexpr unsigned CELLS = 4;
constexpr uint8_t OSCILLATOR_ON = 0x21;
constexpr uint8_t DISPLAY_ON = 0x81;
constexpr uint8_t DIMMING = 0xe0;
constexpr uint8_t DEFAULT_BRIGHTNESS = 7;
constexpr uint8_t NO_BRIGHTNESS = 0xff;
// The controller may still be starting when the Pico first probes it.
constexpr unsigned PROBE_ATTEMPTS = 5;
constexpr unsigned PROBE_GAP_US = 5000;
// Faster updates are unreadable; the limit leaves the bus to its other users.
constexpr uint64_t UPDATE_GAP_US = 10000;

// HT16K33 row bits of each segment. G1/G2 are the left and right halves of
// the middle bar; H, J, K are the upper left-diagonal, vertical and
// right-diagonal; L, M, N the lower left-diagonal, vertical and right-diagonal.
enum Segment : uint16_t {
  A = 1u << 0, B = 1u << 1, C = 1u << 2, D = 1u << 3, E = 1u << 4,
  F = 1u << 5, G1 = 1u << 6, G2 = 1u << 7, H = 1u << 8, J = 1u << 9,
  K = 1u << 10, L = 1u << 11, M = 1u << 12, N = 1u << 13, DP = 1u << 14,
  G = G1 | G2,
};

// ASCII 0x20..0x7e, in SRAM so a conversion never waits for XIP flash.
const uint16_t __not_in_flash("led_font") font[95] = {
    0, J | DP, F | J, B | C | D | G | J | M,                  // space ! " #
    A | C | D | F | G | J | M, C | F | K | L,                 // $ %
    A | D | E | G1 | H | J | N, K,                            // & '
    K | N, H | L, G | H | J | K | L | M | N, G | J | M,       // ( ) * +
    L, G, DP, K | L,                                          // , - . /
    A | B | C | D | E | F | K | L, B | C,                     // 0 1
    A | B | D | E | G, A | B | C | D | G2,                    // 2 3
    B | C | F | G, A | C | D | F | G,                         // 4 5
    A | C | D | E | F | G, A | B | C,                         // 6 7
    A | B | C | D | E | F | G, A | B | C | D | F | G,         // 8 9
    J | M, J | L, K | N, D | G, H | L, A | B | G2 | M,        // : ; < = > ?
    A | B | D | E | F | G2 | J,                               // @
    A | B | C | E | F | G, A | B | C | D | G2 | J | M,        // A B
    A | D | E | F, A | B | C | D | J | M,                     // C D
    A | D | E | F | G, A | E | F | G,                         // E F
    A | C | D | E | F | G2, B | C | E | F | G,                // G H
    A | D | J | M, B | C | D | E,                             // I J
    E | F | G1 | K | N, D | E | F,                            // K L
    B | C | E | F | H | K, B | C | E | F | H | N,             // M N
    A | B | C | D | E | F, A | B | E | F | G,                 // O P
    A | B | C | D | E | F | N, A | B | E | F | G | N,         // Q R
    A | C | D | F | G, A | J | M,                             // S T
    B | C | D | E | F, E | F | K | L,                         // U V
    B | C | E | F | L | N, H | K | L | N,                     // W X
    H | K | M, A | D | K | L,                                 // Y Z
    A | D | E | F, H | N, A | B | C | D, L | N, D, H,         // [ \ ] ^ _ `
    D | E | G1 | M, D | E | F | G1 | N,                       // a b
    D | E | G, B | C | D | G2 | L,                            // c d
    D | E | G1 | L, G | K | M,                                // e f
    B | C | D | G2 | K, E | F | G1 | M,                       // g h
    M, B | C | D,                                             // i j
    J | K | M | N, E | F,                                     // k l
    C | E | G | M, E | G1 | M,                                // m n
    C | D | E | G, E | F | G1 | H,                            // o p
    B | C | G2 | K, E | G1,                                   // q r
    D | G2 | N, D | E | F | G1,                               // s t
    C | D | E, E | L,                                         // u v
    C | E | L | N, H | K | L | N,                             // w x
    B | C | D | G2 | J, D | G1 | L,                           // y z
    A | D | G1 | H | L, J | M, A | D | G2 | K | N, G | J,     // { | } ~
};

struct Request {
  uint8_t operation;
  uint32_t value;
};

// Set at startup and cleared by a bus failure. While false every port access
// and service pass returns after testing it.
bool present;

// PIO IRQ packet framing.
uint8_t operation, remaining, shift;
uint32_t collected;

// Written by the IRQ, taken by the service with interrupts masked.
Request pending;
uint8_t pending_brightness = NO_BRIGHTNESS;

// Service state.
bool active, shown_valid;
uint64_t shown;
uint64_t next_update_us;
uint32_t transfers, dropped;

using Frame = uint64_t;  // Cell 0 is the low 16 bits, as in display RAM.

inline __attribute__((always_inline)) uint16_t glyph(unsigned character) {
  return font[character - ' '];
}

inline __attribute__((always_inline)) Frame decimal_frame(int32_t value) {
  uint32_t magnitude = static_cast<uint32_t>(value < 0 ? -value : value);
  Frame frame = 0;
  unsigned position = 48;
  do {
    uint32_t quotient = magnitude / 10u;  // One multiply, no divide.
    frame |= static_cast<Frame>(glyph('0' + magnitude - quotient * 10u)) << position;
    position -= 16;
    magnitude = quotient;
  } while (magnitude);
  if (value < 0)
    frame |= static_cast<Frame>(glyph('-')) << position;
  return frame;
}

inline __attribute__((always_inline)) Frame hex_frame(uint32_t value) {
  Frame frame = 0;
  for (unsigned i = 0; i < CELLS; ++i) {
    unsigned digit = value >> 12 & 15u;
    frame |= static_cast<Frame>(glyph(digit + (digit < 10 ? '0' : 'A' - 10))) << (16 * i);
    value <<= 4;
  }
  return frame;
}

inline __attribute__((always_inline)) Frame text_frame(uint32_t text) {
  Frame frame = 0;
  for (unsigned i = 0; i < CELLS; ++i) {
    unsigned character = text & 0x7f;
    uint16_t segments = character - ' ' < 95u ? glyph(character) : 0;
    if (text & 0x80)
      segments |= DP;
    frame |= static_cast<Frame>(segments) << (16 * i);
    text >>= 8;
  }
  return frame;
}

Frame __not_in_flash_func(convert)(const Request &request) {
  if (request.operation == Z80_LED_DECIMAL)
    return decimal_frame(static_cast<int16_t>(request.value));
  if (request.operation == Z80_LED_HEX)
    return hex_frame(request.value);
  return text_frame(request.value);
}

void bus_failed() {
  present = active = false;
  printf("[led] FAIL: %s; LED display disabled until reboot.\n",
         display_i2c::failure_reason(display_i2c::failure()));
}

bool __not_in_flash_func(begin_frame)(Frame frame) {
  uint8_t data[1 + 2 * CELLS];
  data[0] = 0;  // Display RAM address.
  shown = frame;
  for (unsigned i = 1; i < sizeof(data); ++i) {
    data[i] = static_cast<uint8_t>(frame);
    frame >>= 8;
  }
  return display_i2c::begin(ADDRESS, data, sizeof(data));
}

// Startup only. The transport's own timeout bounds the wait.
display_i2c::Result finish() {
  auto result = display_i2c::poll();
  while (result == display_i2c::Result::pending)
    result = display_i2c::poll();
  return result;
}

display_i2c::Result command(uint8_t value) {
  return display_i2c::begin(ADDRESS, &value, 1) ? finish()
                                                : display_i2c::Result::failed;
}

void __not_in_flash_func(service_pass)(bool updates_allowed) {
  if (active) {
    auto result = display_i2c::poll();
    if (result == display_i2c::Result::pending)
      return;
    active = false;
    if (result == display_i2c::Result::failed) {
      bus_failed();
      return;
    }
    // A refused update is dropped; the next request is always sent.
    if (result == display_i2c::Result::nack) {
      shown_valid = false;
      ++dropped;
    } else {
      ++transfers;
    }
  }
  if (!updates_allowed || display_i2c::busy())
    return;
  uint64_t now = z80_time_us_64();
  if (now < next_update_us)
    return;
  uint32_t interrupts = save_and_disable_interrupts();
  uint8_t brightness = pending_brightness;
  Request request = pending;
  if (brightness != NO_BRIGHTNESS)
    pending_brightness = NO_BRIGHTNESS;
  else
    pending.operation = 0;
  restore_interrupts(interrupts);
  if (brightness != NO_BRIGHTNESS) {
    uint8_t dimming = DIMMING | brightness;
    active = display_i2c::begin(ADDRESS, &dimming, 1);
  } else if (request.operation) {
    Frame frame = convert(request);
    if (shown_valid && frame == shown)
      return;
    // A NACK clears this when the transfer completes.
    shown_valid = true;
    active = begin_frame(frame);
    next_update_us = now + UPDATE_GAP_US;
  } else {
    return;
  }
  if (!active)
    bus_failed();
}
}
}

using namespace led_display;

extern "C" void z80_led_display_init(void) {
  auto result = command(OSCILLATOR_ON);
  for (unsigned i = 1; i < PROBE_ATTEMPTS && result == display_i2c::Result::nack; ++i) {
    busy_wait_us_32(PROBE_GAP_US);
    result = command(OSCILLATOR_ON);
  }
  // Display RAM is undefined at power-on, so clear all 16 bytes first.
  constexpr uint8_t clear[17] = {};
  if (result == display_i2c::Result::complete)
    result = display_i2c::begin(ADDRESS, clear, sizeof(clear))
                 ? finish() : display_i2c::Result::failed;
  if (result == display_i2c::Result::complete)
    result = command(DIMMING | DEFAULT_BRIGHTNESS);
  if (result == display_i2c::Result::complete)
    result = command(DISPLAY_ON);
  if (result == display_i2c::Result::failed) {
    bus_failed();
    return;
  }
  present = shown_valid = result == display_i2c::Result::complete;
  shown = 0;
  if (!present)
    printf("[led] No HT16K33 at 70h; LED display disabled.\n");
}

extern "C" void __not_in_flash_func(z80_led_display_out)(uint8_t value) {
  if (!present)
    return;
  if (!remaining) {
    // An unknown operation is ignored; IN restarts framing.
    operation = value;
    collected = shift = 0;
    if (value == Z80_LED_DECIMAL || value == Z80_LED_HEX)
      remaining = 2;
    else if (value == Z80_LED_TEXT)
      remaining = 4;
    else if (value == Z80_LED_BRIGHTNESS)
      remaining = 1;
    return;
  }
  collected |= static_cast<uint32_t>(value) << shift;
  shift += 8;
  if (--remaining)
    return;
  if (operation == Z80_LED_BRIGHTNESS) {
    if (collected <= 15)
      pending_brightness = static_cast<uint8_t>(collected);
    return;
  }
  if (operation == Z80_LED_DECIMAL) {
    int32_t number = static_cast<int16_t>(collected);
    if (number < -999 || number > 9999)
      return;
  }
  pending.value = collected;
  pending.operation = operation;
}

extern "C" uint8_t __not_in_flash_func(z80_led_display_in)(void) {
  remaining = 0;
  return present;
}

// Core 0 calls this every pass. With no display, or nothing to do, it returns
// without a timer read.
extern "C" void __not_in_flash_func(z80_led_display_service)(bool updates_allowed) {
  if (!present)
    return;
  // The IRQ on this core writes these, so read them afresh on every pass.
  if (!active && !__atomic_load_n(&pending.operation, __ATOMIC_RELAXED) &&
      __atomic_load_n(&pending_brightness, __ATOMIC_RELAXED) == NO_BRIGHTNESS)
    return;
  service_pass(updates_allowed);
}

extern "C" void z80_led_display_print_status(void) {
  printf("[led] address=%02xh present=%u transfers=%lu dropped=%lu\n",
         ADDRESS, present, (unsigned long)transfers, (unsigned long)dropped);
}
