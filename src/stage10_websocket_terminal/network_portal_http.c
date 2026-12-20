#include "network_portal_http.h"

#include <string.h>
#include <strings.h>

#define BODY_LIMIT (3 * (32 + 64) + sizeof("ssid=&password=") - 1)

static bool equals(const char *text, size_t length, const char *expected) {
  return length == strlen(expected) && !memcmp(text, expected, length);
}

static int hex_digit(unsigned char c) {
  if (c >= '0' && c <= '9')
    return c - '0';
  c |= 0x20;
  return c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
}

static bool decode(const char *begin, const char *end, char *out, size_t size) {
  while (begin != end) {
    unsigned char c = *begin++;
    if (c == '+') {
      c = ' ';
    } else if (c == '%') {
      if (end - begin < 2)
        return false;
      int hi = hex_digit(begin[0]), lo = hex_digit(begin[1]);
      if (hi < 0 || lo < 0)
        return false;
      c = (hi << 4) | lo;
      begin += 2;
    }
    if (c < 32 || c == 127 || size <= 1)
      return false;
    *out++ = c;
    --size;
  }
  *out = '\0';
  return true;
}

z80_portal_http_t z80_portal_http_parse(const char *request, size_t length,
                                       z80_network_config_t *credentials) {
  if (length > Z80_PORTAL_REQUEST_LIMIT || memchr(request, '\0', length))
    return PORTAL_HTTP_INVALID;
  const char *headers_end = strstr(request, "\r\n\r\n");
  if (!headers_end)
    return length < Z80_PORTAL_REQUEST_LIMIT ? PORTAL_HTTP_MORE : PORTAL_HTTP_INVALID;
  const char *line_end = strstr(request, "\r\n");
  const char *first_space = memchr(request, ' ', line_end - request);
  const char *second_space =
      first_space ? memchr(first_space + 1, ' ', line_end - first_space - 1) : NULL;
  if (!second_space || (line_end - second_space != 9) ||
      (memcmp(second_space, " HTTP/1.1", 9) && memcmp(second_space, " HTTP/1.0", 9)))
    return PORTAL_HTTP_INVALID;
  bool get = equals(request, first_space - request, "GET") ||
             equals(request, first_space - request, "HEAD");
  bool post = equals(request, first_space - request, "POST");
  bool local = false, host = false, origin = false, form = false, has_length = false;
  size_t body_length = 0;
  for (const char *line = line_end + 2; line < headers_end; line = line_end + 2) {
    line_end = strstr(line, "\r\n");
    const char *colon = memchr(line, ':', line_end - line);
    if (!colon || line == colon || *line == ' ' || *line == '\t')
      return PORTAL_HTTP_INVALID;
    const char *value = colon + 1, *end = line_end;
    while (value < end && (*value == ' ' || *value == '\t'))
      ++value;
    while (value < end && (end[-1] == ' ' || end[-1] == '\t'))
      --end;
    size_t n = colon - line, size = end - value;
    if (n == 4 && !strncasecmp(line, "Host", n)) {
      if (host)
        return PORTAL_HTTP_INVALID;
      host = true;
      local = equals(value, size, Z80_PORTAL_IP) ||
              equals(value, size, Z80_PORTAL_IP ":80");
    } else if (post && n == 6 && !strncasecmp(line, "Origin", n)) {
      if (origin || (!equals(value, size, Z80_PORTAL_URL) &&
                     !equals(value, size, Z80_PORTAL_URL ":80")))
        return PORTAL_HTTP_INVALID;
      origin = true;
    } else if (post && n == 12 && !strncasecmp(line, "Content-Type", n)) {
      if (form || !equals(value, size, "application/x-www-form-urlencoded"))
        return PORTAL_HTTP_INVALID;
      form = true;
    } else if (n == 14 && !strncasecmp(line, "Content-Length", n)) {
      if (has_length || !size)
        return PORTAL_HTTP_INVALID;
      has_length = true;
      for (; value < end; ++value) {
        if (*value < '0' || *value > '9')
          return PORTAL_HTTP_INVALID;
        body_length = 10 * body_length + (*value - '0');
        if (body_length > BODY_LIMIT)
          return PORTAL_HTTP_INVALID;
      }
    } else if (n == 17 && !strncasecmp(line, "Transfer-Encoding", n)) {
      return PORTAL_HTTP_INVALID;
    }
  }
  const char *path = first_space + 1, *body = headers_end + 4;
  size_t available = request + length - body;
  if (get && !body_length && !available)
    return local && equals(path, second_space - path, "/") ?
               PORTAL_HTTP_FORM : PORTAL_HTTP_REDIRECT;
  if (!post || !local || !origin || !form || !body_length ||
      !equals(path, second_space - path, "/save") || available > body_length ||
      (size_t)(body - request) + body_length > Z80_PORTAL_REQUEST_LIMIT)
    return PORTAL_HTTP_INVALID;
  if (available < body_length)
    return PORTAL_HTTP_MORE;

  const char *separator = memchr(body, '&', body_length);
  const char *end = body + body_length;
  if (!separator || separator - body < 5 || end - separator < 10 ||
      memcmp(body, "ssid=", 5) || memcmp(separator + 1, "password=", 9) ||
      memchr(separator + 10, '&', end - (separator + 10)))
    return PORTAL_HTTP_INVALID;
  memset(credentials, 0, sizeof(*credentials));
  if (!decode(body + 5, separator, credentials->ssid, sizeof(credentials->ssid)) ||
      !decode(separator + 10, end, credentials->password, sizeof(credentials->password)))
    return PORTAL_HTTP_INVALID;
  return PORTAL_HTTP_SUBMIT;
}
