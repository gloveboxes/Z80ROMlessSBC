#ifndef TEST_CYW43_H
#define TEST_CYW43_H
#include <stdbool.h>
#include <stdint.h>
enum { CYW43_ITF_STA, CYW43_AUTH_WPA2_AES_PSK, CYW43_NO_POWERSAVE_MODE,
       CYW43_AUTH_OPEN };
enum { CYW43_LINK_BADAUTH = -3, CYW43_LINK_NONET, CYW43_LINK_FAIL, CYW43_LINK_DOWN,
       CYW43_LINK_JOIN, CYW43_LINK_NOIP, CYW43_LINK_UP };
typedef struct { int unused; } cyw43_ll_t;
typedef struct { cyw43_ll_t cyw43_ll; } cyw43_t;
extern cyw43_t cyw43_state;
int cyw43_tcpip_link_status(cyw43_t *, int);
int cyw43_wifi_pm(cyw43_t *, int);
int cyw43_wifi_get_rssi(cyw43_t *, int32_t *);
int cyw43_wifi_leave(cyw43_t *, int);
void cyw43_ll_deinit(cyw43_ll_t *);
int cyw43_gpio_set(cyw43_t *, int, bool);
#endif
