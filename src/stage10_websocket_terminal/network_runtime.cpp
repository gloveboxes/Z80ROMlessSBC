#include "network_runtime.h"

#include <cstdio>
#include <cstring>

#include "pico/cyw43_arch.h"
#include "pico/stdlib.h"
#include "lwip/apps/sntp.h"
#include "lwip/netif.h"
#include "network_portal.h"
#include "network_setup.h"
#include "oled_display.h"
#include "z80sbc/io_ports.h"
#include "../common/flash_backend.h"
#include "../common/io_service.h"

namespace {
// Lets the driver finish reporting the old link before the next join.
constexpr uint32_t RECONNECT_DELAY_MS = 250;
constexpr uint32_t RETRY_DELAY_MS = 5000;
constexpr uint32_t JOIN_TIMEOUT_MS = 30000;
constexpr uint32_t SIGNAL_INTERVAL_MS = 15000;
constexpr unsigned MAX_SIGNAL_FAILURES = 2;

enum class WifiState { off, waiting, joining, online };
WifiState wifi_state = WifiState::off;
// waiting: next join. joining: give up. online: next signal reading.
absolute_time_t wifi_deadline = nil_time;
z80_network_config_t active_config;
int reported_failure = CYW43_LINK_UP;
unsigned signal_failures;
uint32_t network_generation;
// Binary IPv4 behind the published address text; 0 means none is published.
uint32_t published_ipv4;

// Gaps between CYW43 polls while online. Core 0 reads the statistics.
uint64_t last_poll_us;
bool have_poll_time;
uint32_t poll_gap_max_us;
uint32_t thresholds[4], blocks_max;

uint32_t load(const uint32_t &field) {
  return __atomic_load_n(&field, __ATOMIC_RELAXED);
}

void store(uint32_t &field, uint32_t value) {
  __atomic_store_n(&field, value, __ATOMIC_RELAXED);
}

void record_poll_gap() {
  const uint64_t now = time_us_64();
  if (have_poll_time) {
    const uint64_t gap = now - last_poll_us;
    if (gap > load(poll_gap_max_us))
      store(poll_gap_max_us, gap > UINT32_MAX ? UINT32_MAX : (uint32_t)gap);
    if (z80_flash_interval_blocks > load(blocks_max))
      store(blocks_max, z80_flash_interval_blocks);
    constexpr uint32_t limits_us[] = {5000, 10000, 50000, 100000};
    for (unsigned i = 0; i < 4 && gap >= limits_us[i]; ++i)
      store(thresholds[i], load(thresholds[i]) + 1);
  }
  // The first online poll discards any commits made while disconnected.
  z80_flash_interval_blocks = 0;
  last_poll_us = now;
  have_poll_time = true;
}

void enter(WifiState state, uint32_t timeout_ms) {
  wifi_state = state;
  wifi_deadline = make_timeout_time_ms(timeout_ms);
}

void unpublish() {
  ++network_generation;
  published_ipv4 = 0;
  z80_io_ports_set_network_address("");
  z80_oled_set_wifi_ssid("");
  z80_oled_set_wifi_signal_bars(0);
}

// Drop any link and join again after the delay. The radio answers this command
// even without a link, so an error means it has hung and needs a restart.
// No other radio call may follow in the same pass.
void leave(uint32_t retry_ms) {
  unpublish();
  if (cyw43_wifi_leave(&cyw43_state, CYW43_ITF_STA) != PICO_OK) {
    printf("[network] FAIL: radio not responding; restarting it.\n");
    z80_wireless_reset();
  }
  enter(WifiState::waiting, retry_ms);
}

void join() {
  // lwIP keeps this pointer and sends the name with each DHCP request.
  static char hostname[32];
  z80_service_info(0, hostname, sizeof(hostname));
  // Enabling is a no-op once it has worked, so every join can repeat it.
  cyw43_arch_enable_sta_mode();
  cyw43_wifi_pm(&cyw43_state, CYW43_NO_POWERSAVE_MODE);
  cyw43_arch_lwip_begin();
  netif_set_hostname(netif_default, hostname);
  cyw43_arch_lwip_end();
  int result = cyw43_arch_wifi_connect_async(
      active_config.ssid, active_config.password,
      active_config.password[0] ? CYW43_AUTH_WPA2_AES_PSK : CYW43_AUTH_OPEN);
  if (result == PICO_OK) {
    enter(WifiState::joining, JOIN_TIMEOUT_MS);
  } else {
    printf("[network] FAIL: join start=%d; retry in 5 seconds.\n", result);
    leave(RETRY_DELAY_MS);
  }
}

// Print each cause once, not on every retry.
void report_failure(int status) {
  if (status == reported_failure)
    return;
  reported_failure = status;
  const char *reason = status == CYW43_LINK_BADAUTH ? "authentication failed; check the password"
                       : status == CYW43_LINK_NONET ? "network not found"
                       : status == CYW43_LINK_NOIP  ? "no address from DHCP"
                       : status == CYW43_LINK_JOIN  ? "timed out"
                                                    : "rejected by the access point";
  printf("[network] FAIL: cannot join %s: %s; retrying.\n", active_config.ssid, reason);
}

void go_online() {
  static bool time_client_started;
  if (!time_client_started) {
    cyw43_arch_lwip_begin();
    sntp_setoperatingmode(SNTP_OPMODE_POLL);
    sntp_setservername(0, "pool.ntp.org");
    sntp_init();
    cyw43_arch_lwip_end();
    time_client_started = true;
  }
  reported_failure = CYW43_LINK_UP;
  signal_failures = 0;
  z80_oled_set_wifi_ssid(active_config.ssid);
  enter(WifiState::online, 0);
}

// Format the address only when it changes.
void publish_address() {
  char address[16];
  cyw43_arch_lwip_begin();
  const uint32_t ipv4 = ip4_addr_get_u32(netif_ip4_addr(netif_default));
  const bool changed = ipv4 != published_ipv4;
  if (changed)
    ip4addr_ntoa_r(netif_ip4_addr(netif_default), address, sizeof(address));
  cyw43_arch_lwip_end();
  if (changed) {
    published_ipv4 = ipv4;
    z80_io_ports_set_network_address(address);
  }
}

// Repeated read failures while online are the only sign of a hung radio.
void update_signal() {
  enter(WifiState::online, SIGNAL_INTERVAL_MS);
  int32_t rssi = 0;
  const bool answered = cyw43_wifi_get_rssi(&cyw43_state, &rssi) == PICO_OK;
  signal_failures = answered ? 0 : signal_failures + 1;
  if (signal_failures == MAX_SIGNAL_FAILURES) {
    leave(RETRY_DELAY_MS);
    return;
  }
  // RSSI in dBm, with four approximate signal strength levels.
  z80_oled_set_wifi_signal_bars(!answered || rssi >= 0 ? 0
                                : rssi >= -50          ? 4
                                : rssi >= -60          ? 3
                                : rssi >= -70          ? 2
                                                       : 1);
}

// Follow the saved credentials. False when there is no network to join.
bool follow_config(const z80_network_config_t *config) {
  if (config == nullptr) {
    if (wifi_state != WifiState::off)
      leave(0);
    wifi_state = WifiState::off;
    return false;
  }
  const bool starting = wifi_state == WifiState::off;
  if (starting || strcmp(active_config.ssid, config->ssid) != 0 ||
      strcmp(active_config.password, config->password) != 0) {
    active_config = *config;
    reported_failure = CYW43_LINK_UP;
    if (starting)
      enter(WifiState::waiting, 0);
    else
      leave(RECONNECT_DELAY_MS);
  }
  return true;
}

void service_link() {
  if (wifi_state == WifiState::waiting) {
    if (time_reached(wifi_deadline))
      join();
    return;
  }
  cyw43_arch_lwip_begin();
  const int status = cyw43_tcpip_link_status(&cyw43_state, CYW43_ITF_STA);
  cyw43_arch_lwip_end();
  if (wifi_state == WifiState::joining) {
    if (status == CYW43_LINK_UP) {
      go_online();
    } else if (status <= CYW43_LINK_DOWN || time_reached(wifi_deadline)) {
      report_failure(status);
      leave(RETRY_DELAY_MS);
    }
  } else if (status == CYW43_LINK_NOIP) {
    // DHCP is already asking for a new lease; keep the Wi-Fi link.
    printf("[network] IPv4 address lost; waiting for DHCP.\n");
    unpublish();
    enter(WifiState::joining, JOIN_TIMEOUT_MS);
  } else if (status != CYW43_LINK_UP) {
    printf("[network] Wi-Fi link lost; reconnecting.\n");
    leave(RECONNECT_DELAY_MS);
  }
  if (wifi_state == WifiState::online) {
    publish_address();
    if (time_reached(wifi_deadline))
      update_signal();
  }
}
}  // namespace

extern "C" uint32_t z80_network_generation(void) {
  return network_generation;
}

extern "C" uint32_t z80_network_poll_gap_max_us(void) {
  return load(poll_gap_max_us);
}

extern "C" void z80_network_poll_stats(z80_poll_stats_t *stats) {
  for (unsigned i = 0; i < 4; ++i)
    stats->thresholds[i] = load(thresholds[i]);
  stats->blocks_max = load(blocks_max);
}

extern "C" bool z80_network_poll(bool allow_portal) {
  const bool radio = z80_wireless_init();
  const bool portal = radio && z80_network_portal_service(allow_portal);
  if (wifi_state == WifiState::online)
    record_poll_gap();
  else
    have_poll_time = false;
  if (radio)
    cyw43_arch_poll();
  // Without a radio, storage still progresses on USB-only passes.
  z80_flash_begin_interval();
  if (radio && !portal && follow_config(z80_network_config()))
    service_link();
  return wifi_state == WifiState::online;
}
