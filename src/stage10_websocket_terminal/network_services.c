#include "network_runtime.h"
#include "z80sbc/flash_disk.h"
#include "web_terminal.h"
#include "../common/weather_http.h"
#include "../common/chat.h"
#include "../common/http_io.h"

static bool service_terminal(bool allow_portal) {
  bool online = z80_network_poll(allow_portal);
  z80_network_phase_done("wifi");
  z80_web_terminal_poll(online, z80_network_generation());
  z80_network_phase_done("terminal");
  return online;
}

void z80_network_terminal_core1_service(void) {
  (void)service_terminal(false);
  z80_network_pass_done();
}

/* Core 1 network pass. The disk mailbox is polled after the CYW43 and
 * terminal work, the pass's longest step. */
void z80_network_core1_service(bool allow_portal) {
  bool online = service_terminal(allow_portal);
  z80_flash_core1_service();
  z80_network_phase_done("disk");
  z80_weather_network_poll(online);
  z80_network_phase_done("weather");
  z80_chat_network_service(online, z80_network_generation());
  z80_network_phase_done("chat");
  z80_http_network_service(online, z80_network_generation());
  z80_network_phase_done("http");
  z80_network_pass_done();
}
