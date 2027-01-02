#include "oled_display.h"
#include "display_i2c.h"
#include "network_portal.h"
#include "../common/io_service.h"
#include "pico/mutex.h"
#include "pico/stdlib.h"
#include "z80sbc/ram_func.h"
#include "z80sbc/ram_timer.h"
#include "z80sbc/terminal.h"

#include <cassert>
#include <cstdio>
#include <cstring>

namespace oled_display {
namespace {
enum class State : uint8_t {
  uninitialized, scanning, initialize, ready, page, enable, failed,
};
enum class Failure : uint8_t { none, no_device, nack, bus };
constexpr unsigned WIDTH = 128;
constexpr unsigned PAGES = 4;  // 128x32: four 8-pixel pages.
constexpr uint8_t ALL_PAGES = (1u << PAGES) - 1;
constexpr unsigned UPTIME_Y = 7;
constexpr unsigned SSID_Y = 16;
constexpr unsigned IP_Y = 25;
constexpr unsigned FIELD_ROWS = 7;
constexpr unsigned GLYPH_COLUMNS = 5;
constexpr unsigned STATUS_VALUE_X = 21;  // Room for the longest label and 18 value cells.
constexpr unsigned MAX_SSID_CHARS = (WIDTH - STATUS_VALUE_X + 1) / (GLYPH_COLUMNS + 1);
// Four two-pixel bars separated by one blank column, at the right of uptime.
constexpr unsigned SIGNAL_X = WIDTH - 11;
constexpr unsigned UPTIME_TEXT_COLUMNS = SIGNAL_X - 1;
constexpr char BOOT_CAPTION[] = "Z80 | CPM | 128K";
constexpr unsigned BOOT_PROGRESS_Y = 24;  // Page 3 alone, so a step is one write.
// 2x2 dot in the top-right corner, above the uptime field.
constexpr unsigned HEARTBEAT_COLUMN = WIDTH - 2;
// A second 2x2 dot, two pixels to its left, blinks with it while a browser
// owns the web terminal.
constexpr unsigned WEB_DOT_COLUMN = HEARTBEAT_COLUMN - 4;
constexpr uint8_t HEARTBEAT_BITS = 0x03;
// Reduced from the 0x7f reset level to slow burn-in of the static status layout.
constexpr uint8_t CONTRAST = 0x40;
State state = State::uninitialized;
Failure failure = Failure::none;
uint8_t address = 0x3c;
bool transfer_active;
bool enabled;
bool booting;
bool portal_screen;
uint32_t portal_active;
auto_init_mutex(ssid_mutex);
char wifi_ssid[MAX_SSID_CHARS + 1];
uint32_t ssid_generation;
uint32_t seen_ssid_generation;
uint32_t wifi_signal_bars;
unsigned shown_signal_bars;
uint8_t framebuffer[PAGES * WIDTH];
uint8_t confirmed[PAGES * WIDTH];
uint8_t valid_pages;
uint8_t dirty_pages;
uint8_t page;
uint8_t first_column;
uint8_t column_count;
// Changed column range of each dirty page, found once when it is rendered.
uint8_t diff_first[PAGES];
uint8_t diff_last[PAGES];
uint64_t next_tick_us;
// Uptime is counted tick by tick, so a tick needs no 64-bit division.
bool clock_started;
uint64_t seconds;
uint64_t clock_minute;
uint8_t second_in_minute;
// True while next_tick_us is known to be within the 32-bit timer window.
bool gate_open;
uint64_t uptime_minute = UINT64_MAX;
char cached_ip[16];
bool ip_valid;
uint32_t seen_address_generation;
bool heartbeat;
bool web_dot;
uint32_t published_status;
uint32_t last_published_status = UINT32_MAX;
bool address_error;
uint32_t transfers;

struct GlyphRows {
  // Five low bits per row, most significant pixel on the left.
  uint8_t rows[7];
};

constexpr GlyphRows glyph_rows(char c) {
  switch (c) {
  case '0': return {14, 17, 17, 17, 17, 17, 14};
  case '1': return {4, 12, 4, 4, 4, 4, 14};
  case '2': return {14, 17, 1, 2, 4, 8, 31};
  case '3': return {30, 1, 1, 14, 1, 1, 30};
  case '4': return {2, 6, 10, 18, 31, 2, 2};
  case '5': return {31, 16, 16, 30, 1, 17, 14};
  case '6': return {6, 8, 16, 30, 17, 17, 14};
  case '7': return {31, 1, 2, 4, 8, 8, 8};
  case '8': return {14, 17, 17, 14, 17, 17, 14};
  case '9': return {14, 17, 17, 15, 1, 2, 12};
  case 'A': return {14, 17, 17, 31, 17, 17, 17};
  case 'B': return {30, 17, 17, 30, 17, 17, 30};
  case 'C': return {14, 17, 16, 16, 16, 17, 14};
  case 'D': return {30, 17, 17, 17, 17, 17, 30};
  case 'E': return {31, 16, 16, 30, 16, 16, 31};
  case 'F': return {31, 16, 16, 30, 16, 16, 16};
  case 'G': return {14, 17, 16, 23, 17, 17, 15};
  case 'H': return {17, 17, 17, 31, 17, 17, 17};
  case 'I': return {14, 4, 4, 4, 4, 4, 14};
  case 'J': return {7, 2, 2, 2, 2, 18, 12};
  case 'K': return {17, 18, 20, 24, 20, 18, 17};
  case 'L': return {16, 16, 16, 16, 16, 16, 31};
  case 'M': return {17, 27, 21, 21, 17, 17, 17};
  case 'N': return {17, 25, 25, 21, 19, 19, 17};
  case 'O': return {14, 17, 17, 17, 17, 17, 14};
  case 'P': return {30, 17, 17, 30, 16, 16, 16};
  case 'Q': return {14, 17, 17, 17, 21, 18, 13};
  case 'R': return {30, 17, 17, 30, 20, 18, 17};
  case 'S': return {15, 16, 16, 14, 1, 1, 30};
  case 'T': return {31, 4, 4, 4, 4, 4, 4};
  case 'U': return {17, 17, 17, 17, 17, 17, 14};
  case 'V': return {17, 17, 17, 17, 17, 10, 4};
  case 'W': return {17, 17, 17, 21, 21, 21, 10};
  case 'X': return {17, 17, 10, 4, 10, 17, 17};
  case 'Y': return {17, 17, 10, 4, 4, 4, 4};
  case 'Z': return {31, 1, 2, 4, 8, 16, 31};
  case 'a': return {0, 0, 14, 1, 15, 17, 15};
  case 'b': return {16, 16, 30, 17, 17, 17, 30};
  case 'c': return {0, 0, 14, 17, 16, 17, 14};
  case 'd': return {1, 1, 15, 17, 17, 17, 15};
  case 'e': return {0, 0, 14, 17, 31, 16, 15};
  case 'f': return {6, 8, 30, 8, 8, 8, 8};
  case 'g': return {0, 15, 17, 15, 1, 17, 14};
  case 'h': return {16, 16, 30, 17, 17, 17, 17};
  case 'i': return {4, 0, 12, 4, 4, 4, 14};
  case 'j': return {2, 0, 6, 2, 2, 18, 12};
  case 'k': return {16, 16, 18, 20, 24, 20, 18};
  case 'l': return {12, 4, 4, 4, 4, 4, 14};
  case 'm': return {0, 0, 26, 21, 21, 17, 17};
  case 'n': return {0, 0, 30, 17, 17, 17, 17};
  case 'o': return {0, 0, 14, 17, 17, 17, 14};
  case 'p': return {0, 0, 30, 17, 17, 30, 16};
  case 'q': return {0, 0, 15, 17, 17, 15, 1};
  case 'r': return {0, 0, 22, 25, 16, 16, 16};
  case 's': return {0, 0, 15, 16, 14, 1, 30};
  case 't': return {4, 4, 15, 4, 4, 4, 3};
  case 'u': return {0, 0, 17, 17, 17, 19, 13};
  case 'v': return {0, 0, 17, 17, 17, 10, 4};
  case 'w': return {0, 0, 17, 17, 21, 21, 10};
  case 'x': return {0, 0, 17, 10, 4, 10, 17};
  case 'y': return {0, 17, 17, 15, 1, 17, 14};
  case 'z': return {0, 0, 31, 2, 4, 8, 31};
  case '-': return {0, 0, 0, 14, 0, 0, 0};
  case '/': return {1, 1, 2, 4, 8, 16, 16};
  case '.': return {0, 0, 0, 0, 0, 0, 4};
  case ':': return {0, 0, 4, 0, 0, 4, 0};
  case '_': return {0, 0, 0, 0, 0, 0, 31};
  case '|': return {4, 4, 4, 4, 4, 4, 4};
  case '+': return {0, 4, 4, 31, 4, 4, 0};
  case '&': return {12, 18, 20, 8, 21, 18, 13};
  case '!': return {4, 4, 4, 4, 4, 0, 4};
  case '\'': return {4, 4, 8, 0, 0, 0, 0};
  case '(': return {2, 4, 8, 8, 8, 4, 2};
  case ')': return {8, 4, 2, 2, 2, 4, 8};
  case ' ': return {};
  }
  return {14, 17, 1, 2, 4, 0, 4};  // Unknown character: question mark.
}

struct GlyphTable {
  uint8_t columns[128][GLYPH_COLUMNS] = {};
};

constexpr GlyphTable build_glyphs() {
  GlyphTable table;
  for (unsigned c = 0; c < 128; ++c) {
    auto glyph = glyph_rows(static_cast<char>(c));
    for (unsigned col = 0; col < GLYPH_COLUMNS; ++col)
      for (unsigned row = 0; row < FIELD_ROWS; ++row)
        if (glyph.rows[row] & (16u >> col))
          table.columns[c][col] |= 1u << row;
  }
  return table;
}

// Pretranspose rows into display columns and keep the table in RAM.
constexpr GlyphTable GLYPHS __not_in_flash("oled_glyphs") = build_glyphs();

constexpr unsigned text_width(const char *value) {
  unsigned width = 0;
  for (; *value; ++value)
    width += GLYPH_COLUMNS + 1;
  return width ? width - 1 : 0;
}

void __not_in_flash_func(draw_text)(uint8_t *pixels, unsigned x, unsigned y,
                                    const char *value) {
  assert(y + FIELD_ROWS <= PAGES * 8);
  const unsigned shift = y % 8;
  uint8_t *page_pixels = pixels + y / 8 * WIDTH;
  for (; *value; ++value, ++x) {
    assert(x + GLYPH_COLUMNS <= WIDTH);
    const auto c = static_cast<uint8_t>(*value);
    for (uint8_t column : GLYPHS.columns[c < 128 ? c : '?']) {
      unsigned bits = column << shift;
      page_pixels[x] |= static_cast<uint8_t>(bits);
      if (shift + FIELD_ROWS > 8 && (bits >> 8))
        page_pixels[WIDTH + x] |= static_cast<uint8_t>(bits >> 8);
      ++x;
    }
  }
}

void status_text(unsigned y, const char *label, const char *value) {
  draw_text(framebuffer, 0, y, label);
  draw_text(framebuffer, STATUS_VALUE_X, y, value);
}

void centered(unsigned y, const char *caption) {
  draw_text(framebuffer, (WIDTH - text_width(caption)) / 2, y, caption);
}

static_assert(text_width("BOOTING") <= WIDTH && text_width(BOOT_CAPTION) <= WIDTH);
static_assert(text_width("JOIN WI-FI") <= WIDTH && text_width(Z80_PORTAL_SSID) <= WIDTH &&
              text_width(Z80_PORTAL_IP) <= WIDTH);
static_assert(text_width("ID:") < STATUS_VALUE_X && text_width("IP:") < STATUS_VALUE_X &&
              text_width("UP:") < STATUS_VALUE_X);
static_assert(STATUS_VALUE_X + text_width("255.255.255.255") <= WIDTH);

void __not_in_flash_func(invalidate_screen)() {
  memset(framebuffer, 0, sizeof(framebuffer));
  valid_pages = dirty_pages = 0;
  ip_valid = heartbeat = web_dot = false;
  shown_signal_bars = 0;
  uptime_minute = UINT64_MAX;
  next_tick_us = 0;
  clock_started = gate_open = false;
}

// Clears the field's rows with one masked pass per page, four columns at a time.
void __not_in_flash_func(clear_field)(unsigned y, unsigned columns = WIDTH) {
  assert(columns <= WIDTH && columns % 4 == 0);
  for (unsigned p = y / 8; p <= (y + FIELD_ROWS - 1) / 8; ++p) {
    unsigned low = p * 8 > y ? 0 : y - p * 8;
    unsigned high = y + FIELD_ROWS - p * 8 < 8 ? y + FIELD_ROWS - p * 8 : 8;
    uint32_t mask = ((1u << high) - 1) & ~((1u << low) - 1);
    uint8_t *row = framebuffer + p * WIDTH;
    if (mask == 0xff) {
      memset(row, 0, columns);
      continue;
    }
    uint32_t keep = ~(mask * 0x01010101u);
    for (unsigned x = 0; x < columns; x += 4) {
      uint32_t word;
      memcpy(&word, row + x, 4);
      word &= keep;
      memcpy(row + x, &word, 4);
    }
  }
}

constexpr unsigned UPTIME_PAGE = UPTIME_Y / 8;
constexpr uint8_t UPTIME_PAGES = 0x03u << UPTIME_PAGE;
static_assert(UPTIME_Y + FIELD_ROWS <= (UPTIME_PAGE + 2) * 8);
static_assert(UPTIME_TEXT_COLUMNS % 4 == 0);
static_assert(STATUS_VALUE_X + text_width("999999999d 23:59") <= UPTIME_TEXT_COLUMNS);

// Right-justified ascending bars on the uptime baseline, preserving the heartbeat bits.
void __not_in_flash_func(draw_signal_bars)(unsigned bars) {
  constexpr unsigned heights[] = {2, 4, 6, 8};
  constexpr unsigned bottom = UPTIME_Y % 8 + FIELD_ROWS;
  constexpr unsigned tallest = heights[3];
  constexpr unsigned mask = ((1u << tallest) - 1) << (bottom - tallest);
  static_assert((mask & HEARTBEAT_BITS) == 0);
  unsigned first_bar = 4 - bars;
  for (unsigned bar = 0; bar < 4; ++bar) {
    unsigned height = bar >= first_bar ? heights[bar - first_bar] : 0;
    unsigned bits = ((1u << height) - 1) << (bottom - height);
    for (unsigned x = SIGNAL_X + 3 * bar; x < SIGNAL_X + 3 * bar + 2; ++x) {
      uint8_t &upper = framebuffer[UPTIME_PAGE * WIDTH + x];
      uint8_t &lower = framebuffer[(UPTIME_PAGE + 1) * WIDTH + x];
      upper = (upper & ~mask) | bits;
      lower = (lower & ~(mask >> 8)) | (bits >> 8);
    }
  }
}

// Sets or clears one 2x2 dot in rows 0-1 without touching other bits.
void __not_in_flash_func(set_dot)(unsigned column, bool on) {
  for (unsigned x = column; x < column + 2; ++x) {
    if (on)
      framebuffer[x] |= HEARTBEAT_BITS;
    else
      framebuffer[x] &= static_cast<uint8_t>(~HEARTBEAT_BITS);
  }
}

// Appends `value` in decimal, zero-padded to `digits`; returns the end.
char *__not_in_flash_func(put_number)(char *out, uint32_t value, unsigned digits) {
  char reversed[10];
  unsigned count = 0;
  do {
    reversed[count++] = static_cast<char>('0' + value % 10);
    value /= 10;
  } while (value);
  for (; digits > count; --digits)
    *out++ = '0';
  while (count)
    *out++ = reversed[--count];
  return out;
}

// "HH:MM", or "Dd HH:MM" from one day. `out` holds at least 17 characters.
void __not_in_flash_func(format_uptime)(char *out, uint64_t minutes_total) {
  // Hours exceed 32 bits only past 2^32 minutes, so the 64-bit divides stay
  // off the usual path.
  uint32_t days, hours, minutes;
  if (minutes_total <= UINT32_MAX) {
    uint32_t total = static_cast<uint32_t>(minutes_total);
    hours = total / 60;
    minutes = total % 60;
    days = hours / 24;
    hours %= 24;
  } else {
    uint64_t total_hours = minutes_total / 60;
    minutes = static_cast<uint32_t>(minutes_total - total_hours * 60);
    days = static_cast<uint32_t>(total_hours / 24);
    hours = static_cast<uint32_t>(total_hours - uint64_t{days} * 24);
  }
  char *end = out;
  if (days) {
    end = put_number(end, days, 1);
    *end++ = 'd';
    *end++ = ' ';
  }
  end = put_number(end, hours, 2);
  *end++ = ':';
  end = put_number(end, minutes, 2);
  *end = '\0';
}

// Column of the first / last byte that differs between two pages, found four
// bytes at a time. Callers know the pages differ.
unsigned __not_in_flash_func(first_difference)(const uint8_t *a, const uint8_t *b) {
  unsigned i = 0;
  for (; i < WIDTH; i += 4) {
    uint32_t x, y;
    memcpy(&x, a + i, 4);
    memcpy(&y, b + i, 4);
    if (x != y)
      break;
  }
  if (i == WIDTH)
    return WIDTH;
  while (a[i] == b[i])
    ++i;
  return i;
}

unsigned __not_in_flash_func(last_difference)(const uint8_t *a, const uint8_t *b) {
  unsigned i = WIDTH;
  for (; i >= 4; i -= 4) {
    uint32_t x, y;
    memcpy(&x, a + i - 4, 4);
    memcpy(&y, b + i - 4, 4);
    if (x != y)
      break;
  }
  while (i && a[i - 1] == b[i - 1])
    --i;
  return i - 1;
}

// Redraws only fields whose text changed; unchanged pages are not compared.
void __not_in_flash_func(render)() {
  uint8_t changed_pages = valid_pages == ALL_PAGES ? 0 : ALL_PAGES;
  uint32_t ssid_version = __atomic_load_n(&ssid_generation, __ATOMIC_ACQUIRE);
  if (!ip_valid || ssid_version != seen_ssid_generation) {
    char ssid[sizeof(wifi_ssid)];
    mutex_enter_blocking(&ssid_mutex);
    memcpy(ssid, wifi_ssid, sizeof(ssid));
    seen_ssid_generation = __atomic_load_n(&ssid_generation, __ATOMIC_RELAXED);
    mutex_exit(&ssid_mutex);
    clear_field(SSID_Y);
    if (ssid[0])
      status_text(SSID_Y, "ID:", ssid);
    changed_pages |= 1u << (SSID_Y / 8);
  }
  // The lock-free counter skips the address lock and copy while it is unchanged.
  uint32_t generation = z80_io_ports_network_address_generation();
  if (!ip_valid || generation != seen_address_generation) {
    seen_address_generation = generation;
    char ip[16] = {};
    size_t ip_length = z80_io_ports_get_network_address(ip, sizeof(ip));
    address_error = ip_length == 0 && ip[0] != '\0';
    const char *ip_text = address_error ? "ERROR" : (ip_length ? ip : "OFFLINE");
    if (!ip_valid || strcmp(cached_ip, ip_text) != 0) {
      clear_field(IP_Y);
      status_text(IP_Y, "IP:", ip_text);
      strncpy(cached_ip, ip_text, sizeof(cached_ip) - 1);
      cached_ip[sizeof(cached_ip) - 1] = '\0';
      ip_valid = true;
      changed_pages |= 1u << (IP_Y / 8);
    }
  }
  if (clock_minute != uptime_minute) {
    char uptime[32];
    format_uptime(uptime, clock_minute);
    clear_field(UPTIME_Y, UPTIME_TEXT_COLUMNS);
    status_text(UPTIME_Y, "UP:", uptime);
    uptime_minute = clock_minute;
    changed_pages |= UPTIME_PAGES;
  }
  unsigned bars = __atomic_load_n(&wifi_signal_bars, __ATOMIC_RELAXED);
  if (bars != shown_signal_bars) {
    draw_signal_bars(bars);
    shown_signal_bars = bars;
    changed_pages |= UPTIME_PAGES;
  }
  bool dot = (seconds & 1u) != 0;
  // One atomic load on lit ticks only; a connect or disconnect shows within
  // two seconds.
  bool web = dot && z80_terminal_browser_connected();
  if (dot != heartbeat || web != web_dot) {
    heartbeat = dot;
    web_dot = web;
    changed_pages |= 1u;
  }
  set_dot(HEARTBEAT_COLUMN, heartbeat);
  set_dot(WEB_DOT_COLUMN, web_dot);
  dirty_pages = 0;
  for (unsigned p = 0; p < PAGES; ++p) {
    if (!(changed_pages & (1u << p)))
      continue;
    const uint8_t *drawn = framebuffer + p * WIDTH;
    const uint8_t *shown = confirmed + p * WIDTH;
    if (!(valid_pages & (1u << p))) {
      diff_first[p] = 0;
      diff_last[p] = WIDTH - 1;
    } else {
      unsigned first = first_difference(drawn, shown);
      if (first == WIDTH)
        continue;
      diff_first[p] = static_cast<uint8_t>(first);
      diff_last[p] = static_cast<uint8_t>(last_difference(drawn, shown));
    }
    dirty_pages |= 1u << p;
  }
}

void __not_in_flash_func(next_page)() {
  if (dirty_pages == 0) {
    state = enabled ? State::ready : State::enable;
    return;
  }
  for (page = 0; !(dirty_pages & (1u << page)); ++page) {}
  first_column = diff_first[page];
  column_count = diff_last[page] - first_column + 1;
  state = State::page;
}

void __not_in_flash_func(service)(bool updates_allowed) {
  if (transfer_active) {
    auto result = display_i2c::poll();
    if (result == display_i2c::Result::pending)
      return;
    transfer_active = false;
    if (result == display_i2c::Result::complete)
      __atomic_fetch_add(&transfers, 1u, __ATOMIC_RELAXED);
    if (result == display_i2c::Result::failed) {
      failure = Failure::bus;
      state = State::failed;
    } else if (state == State::scanning) {
      if (result == display_i2c::Result::complete) {
        state = State::initialize;
      } else if (address == 0x3c) {
        address = 0x3d;
      } else {
        failure = Failure::no_device;
        state = State::failed;
      }
    } else if (result == display_i2c::Result::nack) {
      failure = Failure::nack;
      state = State::failed;
    } else if (state == State::initialize) {
      state = State::ready;
    } else if (state == State::page) {
      memcpy(confirmed + page * WIDTH + first_column,
             framebuffer + page * WIDTH + first_column, column_count);
      valid_pages |= 1u << page;
      dirty_pages &= ~(1u << page);
      next_page();
    } else {
      enabled = true;
      state = State::ready;
    }
    // Chain the next transaction in this pass.
    if (state == State::failed)
      return;
  }
  if (!updates_allowed)
    return;
  if (!transfer_active && display_i2c::busy())
    return;
  if (state == State::uninitialized)
    state = State::scanning;
  if (state == State::ready && (booting || portal_screen)) {
    if (valid_pages == ALL_PAGES)
      return;
    if (booting) {
      centered(2, "BOOTING");
      centered(13, BOOT_CAPTION);
    } else {
      centered(2, "JOIN WI-FI");
      centered(12, Z80_PORTAL_SSID);
      centered(22, Z80_PORTAL_IP);
    }
    dirty_pages = ALL_PAGES;
    for (unsigned p = 0; p < PAGES; ++p) {
      diff_first[p] = 0;
      diff_last[p] = WIDTH - 1;
    }
    next_page();
  } else if (state == State::ready) {
    uint64_t now_us = z80_time_us_64();
    if (now_us < next_tick_us) {
      gate_open = true;
      return;
    }
    // One tick per uptime second: heartbeat toggle, IP check; uptime text per minute.
    if (clock_started && now_us - next_tick_us < 1'000'000) {
      ++seconds;
      next_tick_us += 1'000'000;
      if (++second_in_minute == 60) {
        second_in_minute = 0;
        ++clock_minute;
      }
    } else {
      seconds = now_us / 1'000'000;
      clock_minute = seconds / 60;
      second_in_minute = static_cast<uint8_t>(seconds % 60);
      next_tick_us = (seconds + 1) * 1'000'000;
      clock_started = true;
    }
    gate_open = true;
    render();
    next_page();
  }
  if (state == State::scanning) {
    transfer_active = display_i2c::begin(address, nullptr, 0);
  } else if (state == State::initialize) {
    // SSD1315 128x32 with internal charge pump; the panel stays off until all
    // four RAM pages have confirmed contents.
    constexpr uint8_t setup[] = {
        0x00, 0xae, 0xd5, 0x80, 0xa8, 0x1f, 0xd3, 0x00, 0x40,
        0x8d, 0x14, 0x20, 0x02, 0xa0, 0xc0, 0xda, 0x02, 0x81, CONTRAST,
        0xd9, 0xf1, 0xdb, 0x20, 0xa4, 0xa6,
    };
    transfer_active = display_i2c::begin(address, setup, sizeof(setup));
  } else if (state == State::page) {
    // Co=1 control bytes carry page/column commands, then 0x40 starts pixel data.
    uint8_t data[display_i2c::MAX_DATA_BYTES];
    data[0] = 0x80;
    data[1] = static_cast<uint8_t>(0xb0 | page);
    data[2] = 0x80;
    data[3] = static_cast<uint8_t>(first_column & 0xf);
    data[4] = 0x80;
    data[5] = static_cast<uint8_t>(0x10 | (first_column >> 4));
    data[6] = 0x40;
    memcpy(data + 7, framebuffer + page * WIDTH + first_column, column_count);
    transfer_active = display_i2c::begin(address, data, column_count + 7u);
  } else if (state == State::enable) {
    constexpr uint8_t command[] = {0x00, 0xaf};
    transfer_active = display_i2c::begin(address, command, sizeof(command));
  }
  // Other bus users have already been excluded above.
  if (!transfer_active && state != State::ready) {
    failure = Failure::bus;
    state = State::failed;
  }
}

void __not_in_flash_func(publish)(bool updates_allowed) {
  // Idle fast path, taken on almost every core-0 pass: nothing in flight and
  // no tick due, so nothing changes and the published status stays valid. The
  // 32-bit compare is valid only while the timer has not wrapped since
  // gate_open was set, so pausing updates closes the gate.
  if (state == State::failed)
    return;
  if (!updates_allowed) {
    gate_open = false;
    if (state == State::ready && !transfer_active)
      return;
  } else if (state == State::ready && !transfer_active) {
    bool show_portal = !booting && __atomic_load_n(&portal_active, __ATOMIC_RELAXED);
    if (show_portal != portal_screen) {
      portal_screen = show_portal;
      invalidate_screen();
    } else if ((show_portal && valid_pages == ALL_PAGES) ||
               (gate_open && static_cast<int32_t>(
                   z80_time_us_32() - static_cast<uint32_t>(next_tick_us)) < 0)) {
      return;
    }
  }
  service(updates_allowed);
  uint32_t snapshot = static_cast<uint32_t>(state) |
                      (static_cast<uint32_t>(address) << 8) |
                      (static_cast<uint32_t>(failure) << 16) |
                      (static_cast<uint32_t>(display_i2c::failure()) << 24) |
                      (static_cast<uint32_t>(address_error) << 28);
  if (snapshot != last_published_status) {
    last_published_status = snapshot;
    __atomic_store_n(&published_status, snapshot, __ATOMIC_RELEASE);
  }
}

void print_status() {
  uint32_t snapshot = __atomic_load_n(&published_status, __ATOMIC_ACQUIRE);
  auto display_state = static_cast<State>(snapshot & 0xff);
  auto reason = static_cast<Failure>((snapshot >> 16) & 0xff);
  auto bus_reason = static_cast<display_i2c::Failure>((snapshot >> 24) & 0xf);
  printf("[oled] address=%02xh baud=%lu "
         "fault=%u transfers=%lu\n",
         static_cast<unsigned>((snapshot >> 8) & 0xff),
         static_cast<unsigned long>(display_i2c::BAUD),
         static_cast<unsigned>(reason),
         static_cast<unsigned long>(__atomic_load_n(&transfers, __ATOMIC_RELAXED)));
  if (display_state == State::failed) {
    constexpr const char *reasons[] = {
        "none", "no OLED ACK at 0x3c or 0x3d", "SSD1315 write was not acknowledged",
        "I2C bus failed",
    };
    printf("[oled] FAIL: %s; display service disabled.\n",
           reason == Failure::bus ? display_i2c::failure_reason(bus_reason)
                                  : reasons[static_cast<unsigned>(reason)]);
  }
  if (snapshot & (1u << 28))
    printf("[oled] FAIL: IP address formatting; screen shows ERROR.\n");
}
}
}

extern "C" void __not_in_flash_func(z80_oled_service)(bool updates_allowed) {
  oled_display::publish(updates_allowed);
}

extern "C" void z80_oled_set_booting(bool value) {
  using namespace oled_display;
  assert(!transfer_active);
  if (booting == value)
    return;
  booting = value;
  invalidate_screen();
}

// Sends the changed columns of the loading screen and waits for them.
static void send_boot_screen() {
  using namespace oled_display;
  for (unsigned p = 0; p < PAGES; ++p) {
    const uint8_t *drawn = framebuffer + p * WIDTH;
    const uint8_t *shown = confirmed + p * WIDTH;
    unsigned first = first_difference(drawn, shown);
    if (first == WIDTH)
      continue;
    diff_first[p] = static_cast<uint8_t>(first);
    diff_last[p] = static_cast<uint8_t>(last_difference(drawn, shown));
    dirty_pages |= 1u << p;
  }
  next_page();
  while (!z80_oled_quiescent())
    publish(true);
}

extern "C" void z80_oled_show_boot_progress(bool verifying, unsigned bank,
                                            unsigned completed, unsigned total) {
  using namespace oled_display;
  if (!booting || state != State::ready || transfer_active)
    return;
  char text[40];
  snprintf(text, sizeof(text), "%s B%u %2u/%uK", verifying ? "VERIFY" : "LOAD", bank,
           (completed + 1023) / 1024, (total + 1023) / 1024);
  clear_field(BOOT_PROGRESS_Y);
  centered(BOOT_PROGRESS_Y, text);
  send_boot_screen();
}

extern "C" void z80_oled_show_boot_failure(const char *reason) {
  using namespace oled_display;
  if (!booting || state != State::ready || transfer_active)
    return;
  memset(framebuffer, 0, sizeof(framebuffer));
  centered(2, "BOOT FAILED");
  centered(13, BOOT_CAPTION);
  centered(BOOT_PROGRESS_Y, reason);
  send_boot_screen();
}

extern "C" void z80_oled_set_portal_active(bool active) {
  __atomic_store_n(&oled_display::portal_active, active ? 1u : 0u, __ATOMIC_RELAXED);
}

extern "C" void z80_oled_set_wifi_ssid(const char *ssid) {
  using namespace oled_display;
  mutex_enter_blocking(&ssid_mutex);
  if (strncmp(wifi_ssid, ssid, MAX_SSID_CHARS) != 0) {
    strncpy(wifi_ssid, ssid, MAX_SSID_CHARS);
    __atomic_fetch_add(&ssid_generation, 1, __ATOMIC_RELEASE);
  }
  mutex_exit(&ssid_mutex);
}

extern "C" void z80_oled_set_wifi_signal_bars(unsigned bars) {
  assert(bars <= 4);
  __atomic_store_n(&oled_display::wifi_signal_bars, bars, __ATOMIC_RELAXED);
}

extern "C" bool z80_oled_quiescent(void) {
  using namespace oled_display;
  return state == State::failed ||
         (state == State::ready && !transfer_active && enabled &&
          valid_pages == ALL_PAGES);
}

extern "C" void z80_oled_print_status(void) {
  oled_display::print_status();
}
