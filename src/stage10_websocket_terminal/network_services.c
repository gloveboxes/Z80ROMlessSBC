#include "network_runtime.h"
#include "web_terminal.h"
#include "../common/weather_http.h"
#include "../common/chat.h"
#include "../common/http_io.h"

static bool service_terminal(bool allow_portal) {
  bool online = z80_network_poll(allow_portal);
  z80_web_terminal_poll(online, z80_network_generation());
  return online;
}

void z80_network_terminal_core1_service(void) {
  (void)service_terminal(false);
}

void z80_network_core1_service(bool allow_portal) {
  bool online = service_terminal(allow_portal);
  z80_weather_network_poll(online);
  z80_chat_network_service(online, z80_network_generation());
  z80_http_network_service(online, z80_network_generation());
}
