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
constexpr uint32_t RETRY_DELAY_MS = 5000;
constexpr uint32_t ASSOCIATION_TIMEOUT_MS = 30000;
constexpr uint32_t SIGNAL_INTERVAL_MS = 15000;
enum class WifiState { uninitialized, associating, online, association_backoff };
WifiState wifi_state = WifiState::uninitialized;
absolute_time_t retry_deadline = nil_time;
absolute_time_t association_deadline = nil_time;
absolute_time_t address_deadline = nil_time;
absolute_time_t signal_deadline = nil_time;
bool time_client_started;
z80_network_config_t active_config = {};
uint32_t network_generation;
char active_hostname[32];
// Binary IPv4 behind the published address text; 0 means none is published.
uint32_t published_ipv4;
unsigned published_signal_bars;
// Core 1 measures gaps between CYW43 polls while associated.
uint64_t last_poll_us;
bool have_poll_time;
uint32_t poll_gap_max_us;

uint32_t thresholds[4], blocks_max;

void start_poll(uint64_t now) {
  if (have_poll_time) {
    const uint64_t gap = now - last_poll_us;
    if (gap > __atomic_load_n(&poll_gap_max_us, __ATOMIC_RELAXED))
      __atomic_store_n(&poll_gap_max_us, gap > UINT32_MAX ? UINT32_MAX : (uint32_t)gap,
                       __ATOMIC_RELAXED);
    if (z80_flash_interval_blocks &&
        z80_flash_interval_blocks > __atomic_load_n(&blocks_max, __ATOMIC_RELAXED))
      __atomic_store_n(&blocks_max, z80_flash_interval_blocks, __ATOMIC_RELAXED);
    constexpr uint32_t limits_us[] = {5000, 10000, 50000, 100000};
    for (unsigned i = 0; i < 4 && gap >= limits_us[i]; ++i) {
      const uint32_t count = __atomic_load_n(&thresholds[i], __ATOMIC_RELAXED);
      __atomic_store_n(&thresholds[i], count + 1, __ATOMIC_RELAXED);
    }
  }
  // The first online poll discards any commits made while disconnected.
  z80_flash_interval_blocks = 0;
  last_poll_us = now;
  have_poll_time = true;
}

void publish_signal_bars(unsigned bars) {
  if (bars != published_signal_bars) {
    published_signal_bars = bars;
    z80_oled_set_wifi_signal_bars(bars);
  }
}

void clear_address() {
  ++network_generation;
  have_poll_time = false;
  z80_oled_set_wifi_ssid("");
  publish_signal_bars(0);
  z80_io_ports_set_network_address("");
  published_ipv4 = 0;
  address_deadline = nil_time;
  signal_deadline = nil_time;
}

void refresh_signal_strength() {
  if (!time_reached(signal_deadline))
    return;
  signal_deadline = make_timeout_time_ms(SIGNAL_INTERVAL_MS);
  int32_t rssi = 0;
  if (cyw43_wifi_get_rssi(&cyw43_state, &rssi) != PICO_OK || rssi >= 0) {
    publish_signal_bars(0);
    return;
  }
  // RSSI in dBm, with four approximate signal strength levels.
  unsigned bars = 1;
  if (rssi >= -50)
    bars = 4;
  else if (rssi >= -60)
    bars = 3;
  else if (rssi >= -70)
    bars = 2;
  publish_signal_bars(bars);
}

void start_association() {
  // lwIP copies this into the DHCP client options when it requests a lease.
  // Set it before starting each association so the router sees the same name
  // that the Z80 system information reports.
  if (z80_service_info(0, active_hostname, sizeof(active_hostname)) == 0)
    return;
  cyw43_arch_lwip_begin();
  if (netif_default != nullptr)
    netif_set_hostname(netif_default, active_hostname);
  cyw43_arch_lwip_end();
  int result = cyw43_arch_wifi_connect_async(
      active_config.ssid, active_config.password,
      active_config.password[0] ? CYW43_AUTH_WPA2_AES_PSK : CYW43_AUTH_OPEN);
  if (result == PICO_OK) {
    association_deadline = make_timeout_time_ms(ASSOCIATION_TIMEOUT_MS);
    wifi_state = WifiState::associating;
  } else {
    retry_deadline = make_timeout_time_ms(RETRY_DELAY_MS);
    wifi_state = WifiState::association_backoff;
    printf("[network] FAIL: association start=%d; retry in 5 seconds.\n", result);
  }
}

void refresh_network_address() {
  if (!time_reached(address_deadline))
    return;
  address_deadline = make_timeout_time_ms(1000);
  // Compare the binary address; format text only when it changes.
  uint32_t ipv4 = 0;
  char address[16] = {};
  bool formatted = true;
  cyw43_arch_lwip_begin();
  if (netif_default != nullptr) {
    ipv4 = ip4_addr_get_u32(netif_ip4_addr(netif_default));
    if (ipv4 != published_ipv4 && ipv4 != 0)
      formatted = ip4addr_ntoa_r(netif_ip4_addr(netif_default), address,
                                 sizeof(address)) != nullptr;
  }
  cyw43_arch_lwip_end();
  if (ipv4 == published_ipv4)
    return;
  if (!formatted) {
    printf("[network] FAIL: IPv4 address formatting.\n");
    ipv4 = 0;
    if (published_ipv4 == 0)
      return;
  }
  published_ipv4 = ipv4;
  z80_io_ports_set_network_address(ipv4 != 0 ? address : "");
}
}  // namespace

extern "C" uint32_t z80_network_generation(void) {
  return network_generation;
}

extern "C" uint32_t z80_network_poll_gap_max_us(void) {
  return __atomic_load_n(&poll_gap_max_us, __ATOMIC_RELAXED);
}

extern "C" void z80_network_poll_stats(z80_poll_stats_t *stats) {
  for (unsigned i = 0; i < 4; ++i)
    stats->thresholds[i] = __atomic_load_n(&thresholds[i], __ATOMIC_RELAXED);
  stats->blocks_max = __atomic_load_n(&blocks_max, __ATOMIC_RELAXED);
}

extern "C" bool z80_network_poll(bool allow_portal) {
  if (!z80_wireless_init()) {
    // The radio cannot poll. Keep storage progressing on USB-only passes.
    z80_flash_begin_interval();
    have_poll_time = false;
    return false;
  }
  const z80_network_config_t *config = z80_network_config();
  if (config == nullptr) {
    if (wifi_state != WifiState::uninitialized) {
      clear_address();
      cyw43_wifi_leave(&cyw43_state, CYW43_ITF_STA);
      wifi_state = WifiState::uninitialized;
      active_config = {};
    }
  }
  bool portal_active = z80_network_portal_service(allow_portal);
  if (wifi_state == WifiState::online && !portal_active && config != nullptr) {
    start_poll(time_us_64());
  } else {
    have_poll_time = false;
  }
  cyw43_arch_poll();
  z80_flash_begin_interval();
  if (portal_active || config == nullptr)
    return false;
  if (strcmp(active_config.ssid, config->ssid) != 0 ||
      strcmp(active_config.password, config->password) != 0) {
    clear_address();
    if (wifi_state != WifiState::uninitialized)
      cyw43_wifi_leave(&cyw43_state, CYW43_ITF_STA);
    active_config = *config;
    wifi_state = WifiState::uninitialized;
  }
  if (wifi_state == WifiState::uninitialized) {
    cyw43_arch_enable_sta_mode();
    start_association();
    return false;
  }
  if (wifi_state == WifiState::association_backoff) {
    if (time_reached(retry_deadline))
      start_association();
    return false;
  }

  cyw43_arch_lwip_begin();
  int status = cyw43_tcpip_link_status(&cyw43_state, CYW43_ITF_STA);
  cyw43_arch_lwip_end();
  if (wifi_state == WifiState::associating) {
    if (status == CYW43_LINK_UP) {
      int result = cyw43_wifi_pm(&cyw43_state, CYW43_NO_POWERSAVE_MODE);
      if (result != PICO_OK) {
        cyw43_wifi_leave(&cyw43_state, CYW43_ITF_STA);
        retry_deadline = make_timeout_time_ms(RETRY_DELAY_MS);
        wifi_state = WifiState::association_backoff;
        printf("[network] FAIL: disabling Wi-Fi power saving=%d; retry in 5 seconds.\n",
               result);
        return false;
      }
      cyw43_arch_lwip_begin();
      if (!time_client_started) {
        sntp_setoperatingmode(SNTP_OPMODE_POLL);
        sntp_setservername(0, "pool.ntp.org");
        sntp_init();
        time_client_started = true;
      }
      cyw43_arch_lwip_end();
      wifi_state = WifiState::online;
      z80_oled_set_wifi_ssid(active_config.ssid);
    } else if (status < CYW43_LINK_DOWN || time_reached(association_deadline)) {
      cyw43_wifi_leave(&cyw43_state, CYW43_ITF_STA);
      retry_deadline = make_timeout_time_ms(RETRY_DELAY_MS);
      wifi_state = WifiState::association_backoff;
      return false;
    } else {
      return false;
    }
  }
  if (status != CYW43_LINK_UP) {
    clear_address();
    cyw43_wifi_leave(&cyw43_state, CYW43_ITF_STA);
    retry_deadline = make_timeout_time_ms(RETRY_DELAY_MS);
    wifi_state = WifiState::association_backoff;
    printf("[network] Wi-Fi link lost; retry in 5 seconds.\n");
    return false;
  }
  refresh_network_address();
  refresh_signal_strength();
  return true;
}
