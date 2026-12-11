#ifndef Z80SBC_WEATHER_TLS_CONFIG_H
#define Z80SBC_WEATHER_TLS_CONFIG_H

#include "z80sbc/network_time.h"

#define MBEDTLS_HAVE_TIME
#define MBEDTLS_HAVE_TIME_DATE
#define MBEDTLS_PLATFORM_TIME_MACRO z80_network_time
#define MBEDTLS_PLATFORM_MS_TIME_ALT
#define MBEDTLS_PEM_PARSE_C
#define MBEDTLS_SHA384_C
#define MBEDTLS_KEY_EXCHANGE_ECDHE_RSA_ENABLED
/* Fast P-256/P-384 reduction: ECDSA chain checks dominate handshake time. */
#define MBEDTLS_ECP_NIST_OPTIM
/* Lets the chat client resume its TLS session instead of a full handshake. */
#define MBEDTLS_SSL_SESSION_TICKETS

#endif
