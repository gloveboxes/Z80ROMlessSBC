#ifndef Z80_NETWORK_PORTAL_HTTP_H
#define Z80_NETWORK_PORTAL_HTTP_H

#include <stddef.h>
#include "network_portal.h"
#include "network_setup.h"

#define Z80_PORTAL_URL "http://" Z80_PORTAL_IP
#define Z80_PORTAL_REQUEST_LIMIT 2400

typedef enum {
  PORTAL_HTTP_MORE, PORTAL_HTTP_FORM, PORTAL_HTTP_REDIRECT,
  PORTAL_HTTP_INVALID, PORTAL_HTTP_SUBMIT
} z80_portal_http_t;

/* request[length] must be NUL; the data itself must not contain NUL. */
z80_portal_http_t z80_portal_http_parse(const char *request, size_t length,
                                       z80_network_config_t *credentials);

#endif
