#include <assert.h>
#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#include <string.h>

#include "../terminal_queue.c"

enum { TRANSFER_BYTES = 262144 };

static uint8_t pattern(size_t position) {
  return (uint8_t)('A' + position % 26);
}

/* Model BIOS CONOUT in one bank: a TX_ROOM reply admits a whole grant. */
static bool conout(unsigned *grant, uint8_t value) {
  if (*grant == 0) {
    if (!(z80_terminal_io_read(1) & TERM_STATUS_TX_ROOM))
      return false;
    *grant = TERM_TX_GRANT;
  }
  --*grant;
  z80_terminal_io_write(0, value);
  return true;
}

/* From every fill level near full, both banks take a grant, a direct port user
 * takes all the room it is offered, then both banks spend their grants. */
static void test_grants_never_overflow(void) {
  static uint8_t data[TERM_TX_DEPTH];
  bool both = false;
  for (size_t fill = TERM_TX_DEPTH - 4 * TERM_TX_GRANT; fill <= TERM_TX_DEPTH;
       ++fill) {
    z80_terminal_browser_connect();
    for (size_t i = 0; i < fill; ++i)
      z80_terminal_io_write(0, 'F');
    unsigned grants[2] = {0, 0};
    bool first = conout(&grants[0], 'A');
    bool second = conout(&grants[1], 'B');
    both |= first && second;
    while (z80_terminal_io_read(1) & TERM_STATUS_TX_ROOM)
      z80_terminal_io_write(0, 'D');
    while (grants[0])
      assert(conout(&grants[0], 'A'));
    while (grants[1])
      assert(conout(&grants[1], 'B'));
    assert(z80_terminal_tx_drop_count() == 0);
    assert(z80_terminal_supply(data, sizeof(data)) >= fill);
  }
  assert(both);
  z80_terminal_queue_init();
}

static void *cpu_worker(void *context) {
  (void)context;
  size_t sent = 0, received = 0;
  unsigned grants[2] = {0, 0};
  while (sent < TRANSFER_BYTES || received < TRANSFER_BYTES) {
    z80_terminal_buffer_stats_t stats = z80_terminal_get_buffer_stats();
    assert(stats.rx_used <= stats.rx_peak && stats.rx_peak <= stats.rx_capacity);
    assert(stats.tx_used <= stats.tx_peak && stats.tx_peak <= stats.tx_capacity);
    uint8_t status = z80_terminal_io_read(1);
    if (sent < TRANSFER_BYTES && conout(&grants[sent / 37 % 2], pattern(sent)))
      ++sent;
    if (received < TRANSFER_BYTES && (status & TERM_STATUS_RX_READY))
      assert(z80_terminal_io_read(0) == pattern(received++));
  }
  return NULL;
}

static void *browser_worker(void *context) {
  (void)context;
  size_t sent = 0, received = 0;
  uint8_t data[256];
  while (sent < TRANSFER_BYTES || received < TRANSFER_BYTES) {
    size_t count = z80_terminal_peek(data, sizeof(data));
    if (count > 17)
      count = 17;
    assert(z80_terminal_supply(data, count) == count);
    for (size_t i = 0; i < count; ++i)
      assert(data[i] == pattern(received++));
    if (sent < TRANSFER_BYTES) {
      size_t bytes = TRANSFER_BYTES - sent;
      if (bytes > 64)
        bytes = 64;
      for (size_t i = 0; i < bytes; ++i)
        data[i] = pattern(sent + i);
      if (z80_terminal_browser_try_receive(data, bytes))
        sent += bytes;
    }
    sched_yield();
  }
  return NULL;
}

int main(void) {
  z80_terminal_queue_init();
  test_grants_never_overflow();
  z80_terminal_usb_connected(true);
  z80_terminal_browser_connect();
  pthread_t cpu, browser;
  assert(pthread_create(&cpu, NULL, cpu_worker, NULL) == 0);
  assert(pthread_create(&browser, NULL, browser_worker, NULL) == 0);
  assert(pthread_join(cpu, NULL) == 0);
  assert(pthread_join(browser, NULL) == 0);
  z80_terminal_buffer_stats_t stats = z80_terminal_get_buffer_stats();
  assert(stats.rx_capacity == 128 && stats.tx_capacity == TERM_TX_DEPTH);
  assert(stats.rx_used == 0 && stats.tx_used == 0);
  assert(stats.rx_peak > 0 && stats.tx_peak > 0);
  assert(rx_queue.count == 0 && tx_used() == 0);
  assert(z80_terminal_rx_drop_count() == 0 && z80_terminal_tx_drop_count() == 0);

  static uint8_t data[TERM_TX_DEPTH];
  assert(z80_terminal_peek(NULL, sizeof(data)) == 0);
  assert(z80_terminal_peek(data, sizeof(data)) == 0);
  memset(data, 'X', sizeof(data));
  assert(z80_terminal_rx_room() == TERM_RX_DEPTH);
  assert(z80_terminal_browser_try_receive(data, 128));
  assert(z80_terminal_rx_room() == 0);
  assert(z80_terminal_io_read(0) == 'X');
  assert(z80_terminal_rx_room() == 1);
  assert(z80_terminal_browser_try_receive(data, 1));
  for (size_t i = 0; i < TERM_TX_DEPTH; ++i) {
    bool room = z80_terminal_io_read(1) & TERM_STATUS_TX_ROOM;
    assert(room == (TERM_TX_DEPTH - i >= TERM_TX_ROOM_BYTES));
    z80_terminal_io_write(0, pattern(i));
  }
  /* A full ring reports no room; the BIOS waits rather than overflowing. */
  assert(!(z80_terminal_io_read(1) & TERM_STATUS_TX_ROOM));
  stats = z80_terminal_get_buffer_stats();
  assert(stats.rx_used == 128 && stats.rx_peak == 128);
  assert(stats.tx_used == TERM_TX_DEPTH && stats.tx_peak == TERM_TX_DEPTH);
  /* The wrapped ring yields bytes in order across the end of the buffer. */
  assert(z80_terminal_supply(data, 100) == 100);
  for (size_t i = 0; i < 100; ++i) {
    assert(data[i] == pattern(i));
    z80_terminal_io_write(0, pattern(TERM_TX_DEPTH + i));
  }
  assert(z80_terminal_peek(data, sizeof(data)) == TERM_TX_DEPTH);
  for (size_t i = 0; i < TERM_TX_DEPTH; ++i)
    assert(data[i] == pattern(100 + i));
  z80_terminal_usb_receive('U');
  z80_terminal_browser_disconnect();
  stats = z80_terminal_get_buffer_stats();
  assert(stats.rx_used == 0 && stats.tx_used == 0);
  assert(stats.rx_peak == 128 && stats.tx_peak == TERM_TX_DEPTH);
  assert(rx_queue.count == 0 && tx_used() == 0);
  assert(!z80_terminal_output_pending());
  assert(z80_terminal_client_connected() && !z80_terminal_browser_connected());
  z80_terminal_usb_receive('N');
  assert(z80_terminal_io_read(0) == 'N');
  z80_terminal_io_write(0, 'R');
  assert(z80_terminal_usb_supply(data, sizeof(data)) == 1 && data[0] == 'R');
  assert(z80_terminal_rx_drop_count() == 0 && z80_terminal_tx_drop_count() == 0);
  z80_terminal_queue_init();
  stats = z80_terminal_get_buffer_stats();
  assert(stats.rx_used == 0 && stats.rx_peak == 0);
  assert(stats.tx_used == 0 && stats.tx_peak == 0);
  puts("PASS: concurrent 256 KiB duplex, ring wrapping, full-queue handover and USB isolation");
}
