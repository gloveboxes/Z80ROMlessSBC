#include "z80sbc/terminal.h"

#include <string.h>

#include "pico/critical_section.h"
#include "pico/stdlib.h"

enum {
  TERM_DATA_PORT = 0x00,
  TERM_STATUS_PORT = 0x01,
  TERM_RX_DEPTH = 128,
  TERM_TX_DEPTH = 4096,
  /* BIOS CONOUT sends this many characters per TX_ROOM reply (TERM_TX_GRANT
   * in z80_bios.asm). Each bank's BIOS copy can hold its own grant. */
  TERM_TX_GRANT = 64,
  TERM_TX_ROOM_BYTES = 2 * TERM_TX_GRANT,
  TERM_STATUS_RX_READY = 1u << 0,
  TERM_STATUS_TX_ROOM = 1u << 1,
  TERM_STATUS_CLIENT = 1u << 7,
};

typedef struct {
  uint8_t *data;
  size_t capacity;
  size_t head;
  size_t count;
  size_t peak;
} terminal_ring_t;

_Static_assert((TERM_TX_DEPTH & (TERM_TX_DEPTH - 1)) == 0,
               "TX depth must be a power of two");

/* RX: core 1 produces and core 0 consumes under terminal_lock. */
static uint8_t rx_data[TERM_RX_DEPTH];
static terminal_ring_t rx_queue = {rx_data, TERM_RX_DEPTH, 0, 0, 0};
/* TX is lock-free: core 0 alone advances tx_tail (OUT 00h) and core 1 alone
 * advances tx_head, including when it discards output. Both indices run
 * freely; tail - head is the byte count. */
static uint8_t tx_data[TERM_TX_DEPTH];
static uint32_t tx_head;
static uint32_t tx_tail;
static uint32_t tx_peak;
static critical_section_t terminal_lock;
static uint32_t client_connected;
static uint32_t browser_connected;
static bool usb_connected;
static uint32_t rx_drops;
static uint32_t tx_drops;

/* Counts change only under terminal_lock, but are stored atomically so the
 * core-0 status poll can read them without the cross-core lock. */
static inline void ring_set_count(terminal_ring_t *ring, size_t count) {
  __atomic_store_n(&ring->count, count, __ATOMIC_RELAXED);
}

static inline size_t ring_count(const terminal_ring_t *ring) {
  return __atomic_load_n(&ring->count, __ATOMIC_RELAXED);
}

/* Head first: it never passes tail, so the difference cannot underflow. */
static inline uint32_t tx_used(void) {
  uint32_t head = __atomic_load_n(&tx_head, __ATOMIC_ACQUIRE);
  return __atomic_load_n(&tx_tail, __ATOMIC_ACQUIRE) - head;
}

/* Core 1 only. */
static void tx_discard(void) {
  __atomic_store_n(&tx_head, __atomic_load_n(&tx_tail, __ATOMIC_ACQUIRE),
                   __ATOMIC_RELEASE);
}

static void clear_queues(void) {
  rx_queue.head = 0;
  ring_set_count(&rx_queue, 0);
  tx_discard();
}

static void __not_in_flash_func(ring_add)(terminal_ring_t *ring, uint8_t value) {
  size_t count = ring->count;
  ring->data[(ring->head + count) & (ring->capacity - 1)] = value;
  ring_set_count(ring, ++count);
  if (count > ring->peak)
    ring->peak = count;
}

static void __not_in_flash_func(ring_drop_oldest)(terminal_ring_t *ring) {
  ring->head = (ring->head + 1) & (ring->capacity - 1);
  ring_set_count(ring, ring->count - 1);
}

/* Core 1 only: copies without a lock, because core 0 never rewrites bytes
 * between tx_head and the tx_tail it has published. */
static size_t tx_peek(uint8_t *data, size_t capacity) {
  uint32_t head = __atomic_load_n(&tx_head, __ATOMIC_RELAXED);
  uint32_t used = __atomic_load_n(&tx_tail, __ATOMIC_ACQUIRE) - head;
  size_t count = capacity < used ? capacity : used;
  size_t offset = head & (TERM_TX_DEPTH - 1);
  size_t first = TERM_TX_DEPTH - offset;
  if (first > count)
    first = count;
  memcpy(data, tx_data + offset, first);
  memcpy(data + first, tx_data, count - first);
  return count;
}

static size_t tx_remove(uint8_t *data, size_t capacity) {
  size_t count = tx_peek(data, capacity);
  __atomic_store_n(&tx_head, __atomic_load_n(&tx_head, __ATOMIC_RELAXED) + count,
                   __ATOMIC_RELEASE);
  return count;
}

void z80_terminal_queue_init(void) {
  if (!critical_section_is_initialized(&terminal_lock))
    critical_section_init(&terminal_lock);
  rx_queue.head = 0;
  ring_set_count(&rx_queue, 0);
  rx_queue.peak = 0;
  __atomic_store_n(&tx_head, 0, __ATOMIC_RELAXED);
  __atomic_store_n(&tx_tail, 0, __ATOMIC_RELEASE);
  __atomic_store_n(&tx_peak, 0, __ATOMIC_RELAXED);
  __atomic_store_n(&client_connected, 0, __ATOMIC_RELEASE);
  __atomic_store_n(&browser_connected, 0, __ATOMIC_RELEASE);
  usb_connected = false;
  __atomic_store_n(&rx_drops, 0, __ATOMIC_RELAXED);
  __atomic_store_n(&tx_drops, 0, __ATOMIC_RELAXED);
}

uint8_t __not_in_flash_func(z80_terminal_io_read)(uint8_t port) {
  if (port == TERM_STATUS_PORT) {
    /* Lock-free: core 0 is the only RX consumer and TX producer, so a racing
     * core 1 update can only make this poll conservative for one cycle. */
    bool connected = z80_terminal_client_connected();
    uint8_t value = 0;
    if (ring_count(&rx_queue))
      value |= TERM_STATUS_RX_READY;
    if (!connected || tx_used() <= TERM_TX_DEPTH - TERM_TX_ROOM_BYTES)
      value |= TERM_STATUS_TX_ROOM;
    if (connected)
      value |= TERM_STATUS_CLIENT;
    return value;
  }
  if (!ring_count(&rx_queue))
    return 0;
  critical_section_enter_blocking(&terminal_lock);
  uint8_t value = 0;
  if (rx_queue.count) {
    value = rx_queue.data[rx_queue.head];
    ring_drop_oldest(&rx_queue);
  }
  critical_section_exit(&terminal_lock);
  return value;
}

/* Lock-free, so a core 1 lock holder never stalls an OUT. */
void __not_in_flash_func(z80_terminal_io_write)(uint8_t port, uint8_t value) {
  if (port != TERM_DATA_PORT || !z80_terminal_client_connected())
    return;
  uint32_t tail = __atomic_load_n(&tx_tail, __ATOMIC_RELAXED);
  uint32_t used = tail - __atomic_load_n(&tx_head, __ATOMIC_ACQUIRE);
  if (used >= TERM_TX_DEPTH) {
    __atomic_fetch_add(&tx_drops, 1, __ATOMIC_RELAXED);
    return;
  }
  tx_data[tail & (TERM_TX_DEPTH - 1)] = value;
  /* The peak is published first, so a reader that sees the byte sees it. */
  if (++used > __atomic_load_n(&tx_peak, __ATOMIC_RELAXED))
    __atomic_store_n(&tx_peak, used, __ATOMIC_RELAXED);
  __atomic_store_n(&tx_tail, tail + 1, __ATOMIC_RELEASE);
}

/* Core 1 functions that hold terminal_lock run from SRAM, so an XIP miss
 * cannot extend core 0's wait for the lock. */
void __not_in_flash_func(z80_terminal_receive)(const uint8_t *data,
                                               size_t length) {
  if (data == NULL)
    return;
  for (size_t index = 0; index < length; ++index) {
    critical_section_enter_blocking(&terminal_lock);
    if (rx_queue.count == TERM_RX_DEPTH) {
      ring_drop_oldest(&rx_queue);
      __atomic_fetch_add(&rx_drops, 1, __ATOMIC_RELAXED);
    }
    ring_add(&rx_queue, data[index] == '\n' ? '\r' : data[index]);
    critical_section_exit(&terminal_lock);
  }
}

size_t z80_terminal_peek(uint8_t *data, size_t capacity) {
  if (data == NULL || capacity == 0)
    return 0;
  return tx_peek(data, capacity);
}

size_t z80_terminal_supply(uint8_t *data, size_t capacity) {
  if (data == NULL || capacity == 0)
    return 0;
  return tx_remove(data, capacity);
}

bool z80_terminal_output_pending(void) { return tx_used() != 0; }

bool __not_in_flash_func(z80_terminal_browser_try_receive)(const uint8_t *data,
                                                           size_t length) {
  if (data == NULL || length == 0 || length > TERM_RX_DEPTH)
    return false;
  critical_section_enter_blocking(&terminal_lock);
  bool accepted = z80_terminal_browser_connected() &&
                  TERM_RX_DEPTH - rx_queue.count >= length;
  if (accepted)
    for (size_t i = 0; i < length; ++i)
      ring_add(&rx_queue, data[i] == '\n' ? '\r' : data[i]);
  critical_section_exit(&terminal_lock);
  return accepted;
}

void z80_terminal_browser_connect(void) {
  critical_section_enter_blocking(&terminal_lock);
  clear_queues();
  __atomic_store_n(&browser_connected, 1, __ATOMIC_RELEASE);
  __atomic_store_n(&client_connected, 1, __ATOMIC_RELEASE);
  critical_section_exit(&terminal_lock);
}

void z80_terminal_set_connected(bool connected) {
  critical_section_enter_blocking(&terminal_lock);
  __atomic_store_n(&client_connected, connected, __ATOMIC_RELEASE);
  if (!connected)
    tx_discard();
  critical_section_exit(&terminal_lock);
}

void z80_terminal_browser_disconnect(void) {
  critical_section_enter_blocking(&terminal_lock);
  if (z80_terminal_browser_connected()) {
    __atomic_store_n(&browser_connected, 0, __ATOMIC_RELEASE);
    __atomic_store_n(&client_connected, usb_connected, __ATOMIC_RELEASE);
    clear_queues();
  }
  critical_section_exit(&terminal_lock);
}

bool z80_terminal_browser_connected(void) {
  return __atomic_load_n(&browser_connected, __ATOMIC_ACQUIRE) != 0;
}

void z80_terminal_usb_connected(bool connected) {
  critical_section_enter_blocking(&terminal_lock);
  if (!z80_terminal_browser_connected()) {
    __atomic_store_n(&client_connected, connected, __ATOMIC_RELEASE);
    if (usb_connected != connected)
      clear_queues();
  }
  usb_connected = connected;
  critical_section_exit(&terminal_lock);
}

void __not_in_flash_func(z80_terminal_usb_receive)(uint8_t value) {
  critical_section_enter_blocking(&terminal_lock);
  if (usb_connected && !z80_terminal_browser_connected()) {
    if (rx_queue.count == TERM_RX_DEPTH) {
      ring_drop_oldest(&rx_queue);
      __atomic_fetch_add(&rx_drops, 1, __ATOMIC_RELAXED);
    }
    ring_add(&rx_queue, value == '\n' ? '\r' : value);
  }
  critical_section_exit(&terminal_lock);
}

size_t z80_terminal_usb_supply(uint8_t *data, size_t capacity) {
  if (data == NULL || capacity == 0 || !usb_connected ||
      z80_terminal_browser_connected())
    return 0;
  return tx_remove(data, capacity);
}

uint32_t z80_terminal_rx_drop_count(void) {
  return __atomic_load_n(&rx_drops, __ATOMIC_RELAXED);
}

uint32_t z80_terminal_tx_drop_count(void) {
  return __atomic_load_n(&tx_drops, __ATOMIC_RELAXED);
}

size_t z80_terminal_rx_room(void) {
  return TERM_RX_DEPTH - ring_count(&rx_queue);
}

z80_terminal_buffer_stats_t z80_terminal_get_buffer_stats(void) {
  uint32_t tx = tx_used();
  uint32_t tx_max = __atomic_load_n(&tx_peak, __ATOMIC_RELAXED);
  critical_section_enter_blocking(&terminal_lock);
  z80_terminal_buffer_stats_t stats = {
      (uint32_t)rx_queue.count, TERM_RX_DEPTH, (uint32_t)rx_queue.peak,
      tx, TERM_TX_DEPTH, tx_max,
  };
  critical_section_exit(&terminal_lock);
  return stats;
}

bool __not_in_flash_func(z80_terminal_client_connected)(void) {
  return __atomic_load_n(&client_connected, __ATOMIC_ACQUIRE) != 0;
}
