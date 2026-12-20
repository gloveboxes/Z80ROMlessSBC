#include "network_portal.h"
#include "network_portal_http.h"
#include "oled_display.h"
#include "setup_html.h"

#include <stdio.h>
#include <string.h>

#include "lwip/priv/tcp_priv.h"
#include "lwip/prot/dhcp.h"
#include "lwip/tcp.h"
#include "lwip/udp.h"
#include "pico/cyw43_arch.h"
#include "pico/time.h"

#define LEASE_SECONDS 600
#define CLIENT_TIMEOUT_MS 5000
#define HTTP_PORT 80

static const uint8_t gateway[] = {192, 168, 4, 1};
static const uint8_t mask[] = {255, 255, 255, 0};
static struct netif *ap;
static ip_addr_t ap_address;
static struct udp_pcb *dhcp, *dns;
static struct tcp_pcb *listener, *client;
static absolute_time_t start_after, client_deadline;
static struct {
  uint8_t mac[6];
  absolute_time_t expires;
} leases[4];
static struct {
  uint8_t packet[576];
  size_t length;
} dhcp_request;
static struct {
  uint8_t packet[512];
  size_t length;
  ip_addr_t address;
  uint16_t port;
} dns_request;
static char request[Z80_PORTAL_REQUEST_LIMIT + 1];
static size_t request_length;
static bool request_invalid, peer_eof, waiting_save, head_only;
static bool response_sent, output_retry;
static unsigned response;
static size_t unacked;

// Keep one bounded TCP write and avoid putting the page on the core-1 stack.
static char http[4096];
_Static_assert(sizeof(http) <= TCP_SND_BUF, "Portal response must fit the send buffer");
_Static_assert(sizeof(PORTAL_ASSET_PREFIX PORTAL_ASSET_FORM PORTAL_ASSET_SUFFIX) + 512 <=
                   sizeof(http), "Portal page must leave space for HTTP headers");

enum { FORM = 1, REDIRECT, INVALID, SAVED, FAILED };
static const struct {
  const char *headers;
  const char *body;
} pages[] = {
    [FORM] = {"200 OK\r\n", PORTAL_ASSET_FORM},
    [REDIRECT] = {"302 Found\r\nLocation: " Z80_PORTAL_URL "/\r\n", ""},
    [INVALID] = {"400 Bad Request\r\n",
                 "<h1>Check your Wi-Fi settings</h1>"
                 "<p>Use a 1-32 byte SSID and an "
                 "empty password, an 8-63 byte passphrase, or 64 hexadecimal digits.</p>"
                 "<a href=/>Try again</a>"},
    [SAVED] = {"200 OK\r\n",
               "<h1>Wi-Fi settings saved</h1>"
               "<p>This setup network will close. Rejoin your Wi-Fi "
               "network and look for the Pico in your router's device list.</p>"},
    [FAILED] = {"500 Internal Server Error\r\n",
                "<h1>Could not save Wi-Fi settings</h1><a href=/>Try again</a>"},
};

static void send_udp(struct udp_pcb *pcb, const void *data, size_t size,
                     const ip_addr_t *address, uint16_t port) {
  struct pbuf *p = pbuf_alloc(PBUF_TRANSPORT, size, PBUF_RAM);
  err_t err = ERR_MEM;
  if (p) {
    err = pbuf_take(p, data, size);
    if (err == ERR_OK)
      err = udp_sendto_if_src(pcb, p, address, port, ap, &ap_address);
    pbuf_free(p);
  }
  if (err != ERR_OK)
    printf("[portal] FAIL: UDP send=%d\n", err);
}

static void receive_dhcp(void *arg, struct udp_pcb *pcb, struct pbuf *p,
                         const ip_addr_t *address, uint16_t port) {
  (void)arg;
  (void)pcb;
  (void)address;
  if (!dhcp_request.length && port == 68 && p->tot_len > DHCP_OPTIONS_OFS) {
    dhcp_request.length = pbuf_copy_partial(p, dhcp_request.packet,
                                            sizeof(dhcp_request.packet), 0);
  }
  pbuf_free(p);
}

static uint8_t *dhcp_option(uint8_t *out, uint8_t option, const void *data,
                            uint8_t length) {
  *out++ = option;
  *out++ = length;
  memcpy(out, data, length);
  return out + length;
}

static void reply_dhcp(void) {
  struct dhcp_msg reply_packet;
  struct dhcp_msg *msg = &reply_packet;
  memcpy(msg, dhcp_request.packet, DHCP_OPTIONS_OFS);
  const uint8_t *options = dhcp_request.packet + DHCP_OPTIONS_OFS;
  size_t count = dhcp_request.length - DHCP_OPTIONS_OFS;
  dhcp_request.length = 0;
  if (msg->op != DHCP_BOOTREQUEST || msg->htype != 1 || msg->hlen != 6 ||
      msg->giaddr.addr || msg->cookie != lwip_htonl(DHCP_MAGIC_COOKIE))
    return;
  uint8_t type = 0;
  const uint8_t *requested = NULL;
  bool end = false;
  for (size_t i = 0; i < count;) {
    uint8_t option = options[i++];
    if (option == DHCP_OPTION_END) {
      end = true;
      break;
    }
    if (option == DHCP_OPTION_PAD)
      continue;
    if (i == count)
      return;
    size_t size = options[i++];
    if (size > count - i)
      return;
    const uint8_t *value = options + i;
    if (option == DHCP_OPTION_MESSAGE_TYPE && size == 1)
      type = *value;
    if (option == DHCP_OPTION_SERVER_ID && size == 4 && memcmp(value, gateway, 4))
      return;
    if (option == DHCP_OPTION_REQUESTED_IP && size == 4)
      requested = value;
    i += size;
  }
  if (!end || (type != DHCP_DISCOVER && type != DHCP_REQUEST && type != DHCP_RELEASE))
    return;

  int index = -1, free_index = -1;
  for (unsigned i = 0; i < sizeof(leases) / sizeof(leases[0]); ++i) {
    if (!is_nil_time(leases[i].expires) && !time_reached(leases[i].expires) &&
        !memcmp(leases[i].mac, msg->chaddr, 6)) {
      index = i;
      break;
    }
    if (free_index < 0 && (is_nil_time(leases[i].expires) ||
                           time_reached(leases[i].expires)))
      free_index = i;
  }
  if (type == DHCP_RELEASE) {
    if (index >= 0)
      leases[index].expires = nil_time;
    return;
  }
  if (index < 0)
    index = free_index;
  uint8_t client_ip[] = {gateway[0], gateway[1], gateway[2], 2};
  if (index >= 0)
    client_ip[3] += index;
  if (!requested && msg->ciaddr.addr)
    requested = (const uint8_t *)&msg->ciaddr;
  uint8_t reply = DHCP_NAK;
  if (type == DHCP_DISCOVER) {
    if (index < 0)
      return;
    reply = DHCP_OFFER;
  } else if (index >= 0 && requested && !memcmp(requested, client_ip, 4)) {
    reply = DHCP_ACK;
  }
  if (reply != DHCP_NAK) {
    memcpy(leases[index].mac, msg->chaddr, 6);
    leases[index].expires = make_timeout_time_ms(reply == DHCP_ACK ?
                                               LEASE_SECONDS * 1000 : 15000);
  }

  msg->op = DHCP_BOOTREPLY;
  msg->secs = 0;
  msg->ciaddr.addr = 0;
  msg->yiaddr.addr = 0;
  msg->siaddr.addr = 0;
  if (reply != DHCP_NAK)
    memcpy(&msg->yiaddr, client_ip, 4);
  memset(msg->sname, 0, sizeof(msg->sname));
  memset(msg->file, 0, sizeof(msg->file));
  memset(msg->options, 0, sizeof(msg->options));
  uint8_t *out = dhcp_option(msg->options, DHCP_OPTION_MESSAGE_TYPE, &reply, 1);
  out = dhcp_option(out, DHCP_OPTION_SERVER_ID, gateway, 4);
  if (reply != DHCP_NAK) {
    uint32_t lease = lwip_htonl(LEASE_SECONDS);
    out = dhcp_option(out, DHCP_OPTION_LEASE_TIME, &lease, 4);
    out = dhcp_option(out, DHCP_OPTION_SUBNET_MASK, mask, 4);
    out = dhcp_option(out, DHCP_OPTION_ROUTER, gateway, 4);
    out = dhcp_option(out, DHCP_OPTION_DNS_SERVER, gateway, 4);
  }
  *out = DHCP_OPTION_END;
  send_udp(dhcp, msg, sizeof(*msg), IP_ADDR_BROADCAST, 68);
}

static void receive_dns(void *arg, struct udp_pcb *pcb, struct pbuf *p,
                        const ip_addr_t *address, uint16_t port) {
  (void)arg;
  (void)pcb;
  if (!dns_request.length && p->tot_len <= sizeof(dns_request.packet)) {
    dns_request.address = *address;
    dns_request.port = port;
    dns_request.length =
        pbuf_copy_partial(p, dns_request.packet, p->tot_len, 0);
  }
  pbuf_free(p);
}

static void reply_dns(void) {
  uint8_t *msg = dns_request.packet;
  size_t length = dns_request.length;
  dns_request.length = 0;
  // Accept one uncompressed question. Reply to A/ANY, and return NODATA for AAAA.
  if (length < 17 || (msg[2] & 0xf8) || msg[4] || msg[5] != 1)
    return;
  size_t end = 12;
  while (end < length && msg[end]) {
    size_t label = msg[end++];
    if (label > 63 || label > length - end)
      return;
    end += label;
  }
  if (end > 267 || length - end < 5 || msg[end + 3] || msg[end + 4] != 1)
    return;
  bool answer = !msg[end + 1] && (msg[end + 2] == 1 || msg[end + 2] == 255);
  msg[2] = 0x84 | (msg[2] & 1);
  msg[3] = 0;
  memset(msg + 6, 0, 6);
  end += 5;
  if (answer) {
    const uint8_t record[] = {0xc0, 0x0c, 0, 1, 0, 1, 0, 0, 0, 0, 0, 4};
    msg[7] = 1;
    memcpy(msg + end, record, sizeof(record));
    end += sizeof(record);
    memcpy(msg + end, gateway, sizeof(gateway));
    end += sizeof(gateway);
  }
  send_udp(dns, msg, end, &dns_request.address, dns_request.port);
}

static void clear_client(void) {
  client = NULL;
  memset(request, 0, request_length);
  request_length = unacked = response = 0;
  request_invalid = peer_eof = waiting_save = head_only = false;
  response_sent = output_retry = false;
}

static void close_client(bool graceful) {
  struct tcp_pcb *pcb = client;
  if (!pcb)
    return;
  tcp_arg(pcb, NULL);
  tcp_err(pcb, NULL);
  tcp_recv(pcb, NULL);
  tcp_sent(pcb, NULL);
  clear_client();
  if (!graceful || tcp_close(pcb) != ERR_OK)
    tcp_abort(pcb);
}

static err_t receive_http(void *arg, struct tcp_pcb *pcb, struct pbuf *p, err_t err) {
  (void)arg;
  if (!p) {
    peer_eof = true;
  } else {
    if (!response && !waiting_save && !unacked) {
      if (err != ERR_OK || p->tot_len > sizeof(request) - 1 - request_length) {
        request_invalid = true;
      } else {
        request_length += pbuf_copy_partial(p, request + request_length, p->tot_len, 0);
        request[request_length] = '\0';
      }
    }
    tcp_recved(pcb, p->tot_len);
    pbuf_free(p);
  }
  return ERR_OK;
}

static err_t sent_http(void *arg, struct tcp_pcb *pcb, uint16_t size) {
  (void)arg;
  (void)pcb;
  unacked = size < unacked ? unacked - size : 0;
  return ERR_OK;
}

static void error_http(void *arg, err_t err) {
  (void)arg;
  (void)err;
  clear_client();
}

static err_t accept_http(void *arg, struct tcp_pcb *pcb, err_t err) {
  (void)arg;
  if (err != ERR_OK || !pcb)
    return err;
  if (client) {
    tcp_abort(pcb);
    return ERR_ABRT;
  }
  client = pcb;
  client_deadline = make_timeout_time_ms(CLIENT_TIMEOUT_MS);
  tcp_recv(pcb, receive_http);
  tcp_sent(pcb, sent_http);
  tcp_err(pcb, error_http);
  return ERR_OK;
}

static void service_http(void) {
  if (!client)
    return;
  if (time_reached(client_deadline)) {
    close_client(false);
    return;
  }
  if (waiting_save) {
    z80_portal_save_t result = z80_network_setup_portal_result();
    if (result == Z80_PORTAL_PENDING)
      return;
    waiting_save = false;
    response = result == Z80_PORTAL_SAVED ? SAVED : FAILED;
  } else if (!response) {
    z80_network_config_t credentials = {0};
    z80_portal_http_t result = request_invalid ? PORTAL_HTTP_INVALID :
        z80_portal_http_parse(request, request_length, &credentials);
    if (result == PORTAL_HTTP_MORE && !peer_eof)
      return;
    head_only = request_length >= 5 && !memcmp(request, "HEAD ", 5);
    memset(request, 0, request_length);
    request_length = 0;
    if (result == PORTAL_HTTP_SUBMIT && z80_network_setup_portal_submit(&credentials)) {
      memset(&credentials, 0, sizeof(credentials));
      waiting_save = true;
      client_deadline = make_timeout_time_ms(CLIENT_TIMEOUT_MS);
      return;
    }
    memset(&credentials, 0, sizeof(credentials));
    response = result == PORTAL_HTTP_FORM ? FORM :
               result == PORTAL_HTTP_REDIRECT ? REDIRECT : INVALID;
  }
  if (response_sent && !unacked) {
    close_client(true);
    return;
  }
  if (response_sent && !output_retry)
    return;
  if (!response_sent) {
    const char *prefix = response == REDIRECT ? "" : PORTAL_ASSET_PREFIX;
    const char *suffix = response == REDIRECT ? "" : PORTAL_ASSET_SUFFIX;
    const char *body = pages[response].body;
    int length = snprintf(http, sizeof(http),
                          "HTTP/1.1 %sConnection: close\r\nCache-Control: no-store\r\n"
                          "Content-Security-Policy: default-src 'none'; " PORTAL_ASSET_CSP
                          "form-action 'self'; "
                          "frame-ancestors 'none'\r\n"
                          "Content-Type: text/html; charset=UTF-8\r\nContent-Length: %zu\r\n\r\n%s%s%s",
                          pages[response].headers, strlen(prefix) + strlen(body) + strlen(suffix),
                          head_only ? "" : prefix, head_only ? "" : body, head_only ? "" : suffix);
    err_t err = length > 0 && (size_t)length < sizeof(http) ?
        tcp_write(client, http, length, TCP_WRITE_FLAG_COPY) : ERR_BUF;
    if (err == ERR_MEM)
      return;
    if (err != ERR_OK) {
      printf("[portal] FAIL: HTTP send=%d\n", err);
      close_client(false);
      return;
    }
    unacked = length;
    response_sent = true;
  }
  err_t err = tcp_output(client);
  output_retry = err == ERR_MEM;
  if (err != ERR_OK && err != ERR_MEM) {
    printf("[portal] FAIL: HTTP output=%d\n", err);
    close_client(false);
  }
}

static struct udp_pcb *open_udp(uint16_t port, udp_recv_fn receive) {
  struct udp_pcb *pcb = udp_new_ip_type(IPADDR_TYPE_V4);
  if (!pcb)
    return NULL;
  if (udp_bind(pcb, IP_ADDR_ANY, port) != ERR_OK) {
    udp_remove(pcb);
    return NULL;
  }
  udp_bind_netif(pcb, ap);
  ip_set_option(pcb, SOF_BROADCAST);
  udp_recv(pcb, receive, NULL);
  return pcb;
}

static void release_portal_time_wait(uint8_t interface_index) {
  // netif_remove() aborts active connections but leaves TIME_WAIT entries.
  // Even on a different local address, they block the terminal's wildcard bind.
  for (struct tcp_pcb *pcb = tcp_tw_pcbs; pcb;) {
    struct tcp_pcb *next = pcb->next;
    if (pcb->netif_idx == interface_index && pcb->local_port == HTTP_PORT &&
        ip_addr_cmp(&pcb->local_ip, &ap_address))
      tcp_abort(pcb);
    pcb = next;
  }
}

static void stop_portal(void) {
  uint8_t interface_index = netif_get_index(ap);
  z80_oled_set_portal_active(false);
  close_client(false);
  if (listener)
    tcp_close(listener);
  if (dns)
    udp_remove(dns);
  if (dhcp)
    udp_remove(dhcp);
  listener = NULL;
  dns = dhcp = NULL;
  dhcp_request.length = dns_request.length = 0;
  memset(leases, 0, sizeof(leases));
  cyw43_arch_disable_ap_mode();
  release_portal_time_wait(interface_index);
  ap = NULL;
}

static bool start_portal(void) {
  // An open AP allows first boot without a USB console or optional display.
  cyw43_arch_disable_sta_mode();
  cyw43_arch_enable_ap_mode(Z80_PORTAL_SSID, NULL, CYW43_AUTH_OPEN);
  ap = &cyw43_state.netif[CYW43_ITF_AP];
  IP_ADDR4(&ap_address, gateway[0], gateway[1], gateway[2], gateway[3]);
  if (netif_is_up(ap) && ip_addr_cmp(&ap->ip_addr, &ap_address)) {
    dhcp = open_udp(67, receive_dhcp);
    dns = open_udp(53, receive_dns);
    struct tcp_pcb *pcb = tcp_new_ip_type(IPADDR_TYPE_V4);
    if (pcb) {
      tcp_bind_netif(pcb, ap);
      if (tcp_bind(pcb, &ap_address, HTTP_PORT) == ERR_OK)
        listener = tcp_listen(pcb);
      if (!listener)
        tcp_close(pcb);
    }
    if (dhcp && dns && listener) {
      tcp_accept(listener, accept_http);
      z80_oled_set_portal_active(true);
      printf("[portal] Join %s and open " Z80_PORTAL_URL "/\n", Z80_PORTAL_SSID);
      return true;
    }
  }
  stop_portal();
  printf("[portal] FAIL: could not start Wi-Fi setup; retry in 5 seconds.\n");
  return false;
}

bool z80_network_portal_service(bool allowed) {
  bool needed = allowed && z80_network_setup_portal_needed();
  // Give the submitted request time to receive the save result before switching to STA.
  bool finishing = allowed && client && (waiting_save || response == SAVED ||
                    response == FAILED);
  if (!needed && !finishing) {
    if (ap)
      stop_portal();
    start_after = nil_time;
    return false;
  }
  if (!ap) {
    if (is_nil_time(start_after))
      start_after = make_timeout_time_ms(2000);
    if (time_reached(start_after) && !start_portal())
      start_after = make_timeout_time_ms(5000);
    if (!ap)
      return false;
  }
  if (dhcp_request.length)
    reply_dhcp();
  if (dns_request.length)
    reply_dns();
  service_http();
  return true;
}
