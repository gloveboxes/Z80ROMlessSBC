/* Native model discovery uses the same parser and service ABI as the Pico.
 * All curl calls and chat state changes run on the emulator's I/O thread. */
#include "host_chat_models.h"
#include "chat.h"
#include <stdio.h>

#ifdef HAVE_LIBCURL
#include <curl/curl.h>

static CURLM *multi;
static CURL *client;

static void cancel(void) {
  if (client) {
    curl_multi_remove_handle(multi, client);
    curl_easy_cleanup(client);
    client = NULL;
  }
}

static size_t receive(char *data, size_t size, size_t count, void *context) {
  (void)context;
  size_t length = size * count;
  /* Discovery has no response ring or backpressure. The shared list parser
   * consumes all received bytes and retains only bounded model names. */
  return z80_chat_receive((const uint8_t *)data, length);
}

static bool start(const char *address, const char *header, size_t header_length,
                  const char *body, size_t body_length, uint32_t timeout_ms) {
  (void)header;
  (void)header_length;
  if (!multi || body || body_length)
    return false;
  cancel();
  char url[64];
  snprintf(url, sizeof(url), "http://%s:%u/v1/models", address, Z80_CHAT_PORT);
  client = curl_easy_init();
  if (!client)
    return false;
  curl_easy_setopt(client, CURLOPT_URL, url);
  curl_easy_setopt(client, CURLOPT_HTTP_VERSION, CURL_HTTP_VERSION_1_0);
  curl_easy_setopt(client, CURLOPT_HEADER, 1L);
  curl_easy_setopt(client, CURLOPT_SUPPRESS_CONNECT_HEADERS, 1L);
  curl_easy_setopt(client, CURLOPT_WRITEFUNCTION, receive);
  curl_easy_setopt(client, CURLOPT_ACCEPT_ENCODING, "identity");
  curl_easy_setopt(client, CURLOPT_FOLLOWLOCATION, 0L);
  curl_easy_setopt(client, CURLOPT_NOPROXY, "*");
  curl_easy_setopt(client, CURLOPT_TIMEOUT_MS, (long)timeout_ms);
  curl_easy_setopt(client, CURLOPT_NOSIGNAL, 1L);
  if (curl_multi_add_handle(multi, client) != CURLM_OK) {
    cancel();
    return false;
  }
  return true;
}
#endif

void host_chat_models_init(void) {
#ifdef HAVE_LIBCURL
  /* host_http_io_init owns curl's global initialization. */
  multi = curl_multi_init();
  if (multi) {
    z80_chat_init(start, cancel);
    z80_chat_models_cancel();
    z80_chat_network_poll(true, 1);
  }
#endif
}

io_service_error_t host_chat_models_service(const uint8_t *data, size_t length,
                                            io_service_result_t *result) {
  if (!length)
    return IO_SERVICE_INVALID_LENGTH;
  if (data[0] < 6)
    return IO_SERVICE_UNAVAILABLE;
  if (data[0] > 7)
    return IO_SERVICE_UNKNOWN_OPERATION;
#ifdef HAVE_LIBCURL
  if (multi)
    return z80_chat_service(data, length, result);
#else
  (void)result;
#endif
  return IO_SERVICE_UNAVAILABLE;
}

void host_chat_models_poll(void) {
#ifdef HAVE_LIBCURL
  if (!client)
    return;
  int running;
  if (curl_multi_perform(multi, &running) != CURLM_OK) {
    z80_chat_error("Model listing failed");
    cancel();
    return;
  }
  int remaining;
  CURLMsg *message;
  while ((message = curl_multi_info_read(multi, &remaining))) {
    if (message->msg != CURLMSG_DONE || message->easy_handle != client)
      continue;
    if (z80_chat_active()) {
      if (message->data.result == CURLE_OK)
        z80_chat_closed();
      else
        z80_chat_error(curl_easy_strerror(message->data.result));
    }
    break;
  }
  if (!z80_chat_active())
    cancel();
#endif
}

void host_chat_models_close(void) {
#ifdef HAVE_LIBCURL
  if (multi) {
    z80_chat_models_cancel();
    cancel();
    curl_multi_cleanup(multi);
    multi = NULL;
    z80_chat_init(NULL, NULL);
  }
#endif
}
