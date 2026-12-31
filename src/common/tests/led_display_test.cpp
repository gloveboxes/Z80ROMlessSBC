// Runs the HT16K33 display service against a modeled shared I2C bus.
#include <cassert>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <string>
#include <vector>

static std::string log_text;
static int led_printf(const char *format, ...) {
  char buffer[256];
  va_list args;
  va_start(args, format);
  int length = vsnprintf(buffer, sizeof(buffer), format, args);
  va_end(args);
  log_text += buffer;
  return length;
}

#define printf led_printf
#include "../../stage10_websocket_terminal/led_display.cpp"
#undef printf

using Bytes = std::vector<uint8_t>;
using display_i2c::Result;

static uint64_t now;
static unsigned time_reads;
static bool bus_busy, bus_ok, foreign_owner, masked;
static Result bus_result;
static std::vector<Bytes> writes;

uint64_t time_us_64() { ++time_reads; return now; }
void busy_wait_us_32(uint32_t us) { now += us; }
uint32_t save_and_disable_interrupts() { assert(!masked); masked = true; return 0; }
void restore_interrupts(uint32_t) { assert(masked); masked = false; }

namespace display_i2c {
bool busy() { return bus_busy; }
bool begin(uint8_t address, const uint8_t *data, size_t length) {
  assert(address == 0x70 && !bus_busy);
  if (!bus_ok) return false;
  writes.emplace_back(data, data + length);
  return bus_busy = true;
}
Result poll() {
  assert(bus_busy && !foreign_owner);
  if (bus_result != Result::pending) bus_busy = false;
  return bus_result;
}
Failure failure() { return Failure::timeout; }
const char *failure_reason(Failure) { return "test failure"; }
}

static void start(Result result = Result::complete) {
  present = active = shown_valid = false;
  pending = {};
  pending_brightness = NO_BRIGHTNESS;
  remaining = 0;
  shown = next_update_us = now = 0;
  transfers = dropped = 0;
  bus_busy = foreign_owner = false;
  bus_ok = true;
  bus_result = result;
  writes.clear();
  log_text.clear();
  z80_led_display_init();
}

static void out(std::initializer_list<uint8_t> bytes) {
  assert(z80_led_display_in() == 1);
  for (uint8_t byte : bytes) z80_led_display_out(byte);
}

static void settle() {
  now += UPDATE_GAP_US;
  z80_led_display_service(true);
  z80_led_display_service(true);
}

static Bytes cells(std::initializer_list<uint16_t> segments) {
  Bytes bytes = {0};
  for (uint16_t cell : segments) {
    bytes.push_back(static_cast<uint8_t>(cell));
    bytes.push_back(static_cast<uint8_t>(cell >> 8));
  }
  return bytes;
}

static Bytes show(std::initializer_list<uint8_t> packet) {
  writes.clear();
  out(packet);
  assert(writes.empty());  // Port writes never touch the bus.
  settle();
  assert(writes.size() == 1);
  return writes[0];
}

static Bytes text(const char *characters) {
  Bytes bytes = {0};
  for (; *characters; ++characters) {
    uint16_t cell = font[*characters - ' '];
    bytes.push_back(static_cast<uint8_t>(cell));
    bytes.push_back(static_cast<uint8_t>(cell >> 8));
  }
  return bytes;
}

static void test_startup() {
  start();
  assert(present && writes.size() == 4 && now == 0);
  assert(writes[0] == Bytes{0x21} && writes[1] == Bytes(17, 0));
  assert(writes[2] == Bytes{0xe7} && writes[3] == Bytes{0x81});

  start(Result::nack);
  assert(!present && writes.size() == PROBE_ATTEMPTS && now == 20000);
  assert(log_text.find("No HT16K33") != std::string::npos);
  assert(z80_led_display_in() == 0);
  time_reads = 0;
  for (uint8_t byte : {1, 5, 0}) z80_led_display_out(byte);
  z80_led_display_service(true);
  assert(!pending.operation && writes.size() == PROBE_ATTEMPTS && !time_reads);

  start(Result::failed);
  assert(!present && log_text.find("FAIL") != std::string::npos);
}

static void test_conversion() {
  start();
  // Check segments against literal HT16K33 row bits, then use the font.
  assert(show({1, 0xd2, 0x04}) == cells({0x0006, 0x00db, 0x008f, 0x00e6}));  // 1234
  assert(show({2, 0xef, 0xbe}) == cells({0x128f, 0x00f9, 0x00f9, 0x00f1}));  // BEEF
  assert(show({3, 'A', 'z' | 0x80, ' ', '-'}) ==
         cells({0x00f7, 0x4848, 0, 0x00c0}));
  for (int value = -999; value <= 9999; ++value) {
    char expected[8];
    snprintf(expected, sizeof(expected), "%4d", value);
    Bytes shown_bytes = show({1, static_cast<uint8_t>(value), static_cast<uint8_t>(value >> 8)});
    assert(shown_bytes == text(expected));
  }
  for (unsigned value = 1; value < 65536; value += 7) {
    char expected[8];
    snprintf(expected, sizeof(expected), "%04X", value);
    assert(show({2, static_cast<uint8_t>(value), static_cast<uint8_t>(value >> 8)}) ==
           text(expected));
  }
  // Every printable character except the space lights something.
  for (unsigned i = 1; i < 95; ++i) assert(font[i]);
  writes.clear();
  for (int value : {-1000, 10000, -32768, 32767})
    out({1, static_cast<uint8_t>(value), static_cast<uint8_t>(value >> 8)});
  out({4, 16});
  out({9});
  settle();
  assert(writes.empty());
}

static void test_scheduling() {
  start();
  writes.clear();
  // An idle pass costs no timer read or bus call.
  time_reads = 0;
  z80_led_display_service(true);
  assert(!time_reads);
  // Only the newest value is shown; an IN discards a partial packet.
  out({1, 1, 0});
  out({1, 2, 0});
  out({1, 3});
  out({4, 15});
  now = UPDATE_GAP_US;
  z80_led_display_service(false);
  assert(writes.empty());
  bus_busy = foreign_owner = true;
  z80_led_display_service(true);
  assert(writes.empty());
  bus_busy = foreign_owner = false;
  z80_led_display_service(true);
  z80_led_display_service(true);
  z80_led_display_service(true);
  assert(writes.size() == 2 && writes[0] == Bytes{0xef} && writes[1] == text("   2"));
  // An unchanged frame is not resent, and updates are rate limited.
  out({1, 2, 0});
  settle();
  assert(writes.size() == 2);
  out({1, 4, 0});
  z80_led_display_service(true);
  out({1, 5, 0});
  z80_led_display_service(true);
  assert(writes.size() == 3);
  settle();
  assert(writes.size() == 4 && writes[3] == text("   5"));
  // A pause finishes the transfer in flight but starts nothing new.
  bus_result = Result::pending;
  out({1, 6, 0});
  settle();
  out({1, 7, 0});
  now += UPDATE_GAP_US;
  bus_result = Result::complete;
  z80_led_display_service(false);
  assert(!active && !bus_busy && writes.size() == 5);
  // A refused frame is resent when next requested.
  bus_result = Result::nack;
  settle();
  assert(present && dropped == 1 && writes.size() == 6);
  bus_result = Result::complete;
  out({1, 7, 0});
  settle();
  assert(writes.size() == 7 && writes[6] == text("   7"));
  // A bus failure disables the display.
  out({1, 8, 0});
  bus_result = Result::failed;
  settle();
  assert(!present && !active && z80_led_display_in() == 0);
}

int main() {
  test_startup();
  test_conversion();
  test_scheduling();
  puts("LED display tests passed");
}
