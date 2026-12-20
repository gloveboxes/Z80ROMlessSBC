#ifndef Z80_NETWORK_PORTAL_H
#define Z80_NETWORK_PORTAL_H

#include <stdbool.h>

#define Z80_PORTAL_SSID "Z80-Nexus-Setup"
#define Z80_PORTAL_IP "192.168.4.1"

#ifdef __cplusplus
extern "C" {
#endif

/* Core 1 only, before CYW43 polling. True while the setup AP owns the radio. */
bool z80_network_portal_service(bool allowed);

#ifdef __cplusplus
}
#endif
#endif
