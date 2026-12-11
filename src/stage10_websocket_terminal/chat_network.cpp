#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "pico/cyw43_arch.h"
#include "pico/stdlib.h"
#include "lwip/altcp_tcp.h"
#include "lwip/ip_addr.h"

extern "C" {
#include "../common/chat.h"
}

namespace {
constexpr size_t WORK_BYTES = 512;
/* Unconsumed data is bounded by the TCP window (12 * MSS); this guard keeps
 * the chained pbuf's u16 tot_len valid. */
constexpr size_t RECEIVE_MAX = 32768;
altcp_pcb *client;
pbuf *pending;
const char *header, *body;
size_t header_length, header_sent, body_length, body_sent;
uint32_t generation, timeout_seconds;
bool initialized, active, connected_ready, remote_closed;
const char *failure;
absolute_time_t deadline;
char timeout_text[48];

void release_client() {
  altcp_pcb *pcb = client;
  client = nullptr;
  if (pcb) {
    altcp_arg(pcb, nullptr);
    altcp_recv(pcb, nullptr);
    altcp_err(pcb, nullptr);
    altcp_sent(pcb, nullptr);
    altcp_poll(pcb, nullptr, 0);
    /* Teardown runs outside callbacks. No deferred close can outlive a request. */
    altcp_abort(pcb);
  }
  if (pending) {
    pbuf_free(pending);
    pending = nullptr;
  }
}

bool current(void *arg) {
  return active && reinterpret_cast<uintptr_t>(arg) == generation;
}

void socket_error(void *arg, err_t) {
  if (!current(arg))
    return;
  client = nullptr;
  failure = "Cannot connect to the Ollama server";
}

void send_request() {
  if (!connected_ready || failure)
    return;
  const char *data = header_sent < header_length ? header + header_sent : body + body_sent;
  size_t remaining = header_sent < header_length ? header_length - header_sent :
                                                 body_length - body_sent;
  if (remaining) {
    u16_t length = static_cast<u16_t>(std::min(remaining, WORK_BYTES));
    err_t result = altcp_write(client, data, length, TCP_WRITE_FLAG_COPY);
    if (result == ERR_OK) {
      if (header_sent < header_length) header_sent += length;
      else body_sent += length;
    } else if (result != ERR_MEM) {
      failure = "HTTP request write failed";
      return;
    }
  }
  // Accepted bytes are never enqueued again, even if flushing runs out of RAM.
  err_t result = altcp_output(client);
  if (result != ERR_OK && result != ERR_MEM)
    failure = "HTTP request flush failed";
}

err_t connected(void *arg, altcp_pcb *pcb, err_t error) {
  if (!current(arg) || pcb != client)
    return ERR_OK;
  if (error != ERR_OK)
    failure = "Cannot connect to the Ollama server";
  else
    connected_ready = true;
  return ERR_OK;
}

err_t receive(void *arg, altcp_pcb *pcb, pbuf *data, err_t error) {
  if (!current(arg) || pcb != client) {
    if (data) pbuf_free(data);
    return ERR_OK;
  }
  if (!data) {
    remote_closed = true;
    if (error != ERR_OK)
      failure = "HTTP receive failed";
    return ERR_OK;
  }
  if (error != ERR_OK) {
    pbuf_free(data);
    failure = "HTTP receive failed";
    return ERR_OK;
  }
  size_t backlog = pending ? pending->tot_len : 0;
  if (backlog + data->tot_len > RECEIVE_MAX) {
    pbuf_free(data);
    failure = "HTTP receive backlog exceeds 32768 bytes";
    return ERR_OK;
  }
  /* Keep every chain; TCP credit is returned only as the parser consumes. */
  if (pending) {
    pbuf_cat(pending, data);
    return ERR_OK;
  }
  pending = data;
  return ERR_OK;
}

void cancel() {
  cyw43_arch_lwip_begin();
  if (++generation == 0) ++generation;
  active = false;
  release_client();
  cyw43_arch_lwip_end();
}

bool start(const char *address, const char *request_header, size_t request_header_length,
           const char *request_body, size_t request_body_length, uint32_t timeout_ms) {
  cancel();
  ip_addr_t ip;
  if (!ipaddr_aton(address, &ip))
    return false;
  header = request_header;
  header_length = request_header_length;
  body = request_body;
  body_length = request_body_length;
  header_sent = body_sent = 0;
  failure = nullptr;
  remote_closed = connected_ready = false;
  timeout_seconds = timeout_ms / 1000;
  active = true;
  deadline = make_timeout_time_ms(timeout_ms);
  cyw43_arch_lwip_begin();
  client = altcp_tcp_new_ip_type(IPADDR_TYPE_V4);
  if (!client) {
    failure = "TCP allocation failed";
  } else {
    void *token = reinterpret_cast<void *>(static_cast<uintptr_t>(generation));
    altcp_arg(client, token);
    altcp_recv(client, receive);
    altcp_err(client, socket_error);
    if (altcp_connect(client, &ip, Z80_CHAT_PORT, connected) != ERR_OK)
      failure = "TCP connection start failed";
  }
  cyw43_arch_lwip_end();
  return true;
}
}  // namespace

extern "C" void z80_chat_network_service(bool online, uint32_t network_generation) {
  if (!initialized) {
    z80_chat_init(start, cancel);
    initialized = true;
  }
  z80_chat_network_poll(online, network_generation);
  if (!active)
    return;
  cyw43_arch_lwip_begin();
  if (z80_chat_active() && !failure && time_reached(deadline)) {
    snprintf(timeout_text, sizeof(timeout_text),
             "Ollama server timed out (%u seconds)",
             static_cast<unsigned>(timeout_seconds));
    failure = timeout_text;
  }
  if (z80_chat_active() && !failure && client)
    send_request();
  if (z80_chat_active() && !failure && pending) {
    uint8_t bytes[WORK_BYTES];
    u16_t length = static_cast<u16_t>(std::min(WORK_BYTES, static_cast<size_t>(pending->tot_len)));
    if (pbuf_copy_partial(pending, bytes, length, 0) != length) {
      failure = "HTTP receive chain copy failed";
    } else {
      size_t consumed = z80_chat_receive(bytes, length);
      if (consumed) {
        pending = pbuf_free_header(pending, static_cast<u16_t>(consumed));
        if (client)
          altcp_recved(client, static_cast<u16_t>(consumed));
      }
    }
  }
  if (z80_chat_active() && remote_closed && !pending && !failure)
    z80_chat_closed();
  if (failure && z80_chat_active())
    z80_chat_error(failure);
  if (!z80_chat_active()) {
    active = false;
    release_client();
  }
  cyw43_arch_lwip_end();
}
