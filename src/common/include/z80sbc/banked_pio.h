#ifndef Z80SBC_BANKED_PIO_H
#define Z80SBC_BANKED_PIO_H

#include <stdbool.h>
#include <stdint.h>

/* Core 0 only. A PIO0 state machine runs the Z80 clock (PIO0 IRQ flags
 * 1..2, shared with the status OLED's I2C) and PIO1 runs the whole I/O engine,
 * claimed exclusively; PIO2 is left to the CYW43 SPI driver. Requires the
 * 120 or 240 MHz supervisor clock to stay fixed after allocation;
 * GP8/A16 is handed to PIO only when bank 1 has been verified.
 *
 * Every Z80 cycle completes in PIO. OUT 07h drives A16; other OUTs are queued
 * and applied through write_handler. An IN waits, with WAIT held, for
 * read_handler's value, which PIO drives onto the bus; IN 07h is answered
 * with the bank status. The handlers, which are required and receive context,
 * run from the PIO1 IRQ in bus order. fault_handler receives a GPIO snapshot
 * of a cycle with neither or both strobes active and must not return. */
bool z80_banked_pio_rearm(uint8_t (*read_handler)(uint8_t port, void *context),
                          void (*write_handler)(uint8_t port, uint8_t value,
                                                void *context),
                          void *context,
                          void (*fault_handler)(uint32_t controls));
/* Service queued cycles now; for paths that must observe every completed OUT. */
void z80_banked_pio_drain(void);
/* Optional core-0 readiness gate for one port. False defers that port's IN
 * reply until poll/drain; it must not block. Configure before rearm; NULL
 * removes the gate. Other ports never consult it. */
void z80_banked_pio_set_read_gate(uint8_t port, bool (*ready)(void));
/* Core 0 only. Answers the next length INs from port with data[0..length-1]
 * directly in the PIO1 IRQ, without read_handler, then calls done (an SRAM
 * function) from the IRQ after the last reply. A new stream replaces the
 * current one; length 0 stops it. data must stay unchanged until done or
 * replacement. The stream survives disable and rearm. */
void z80_banked_pio_set_read_stream(uint8_t port, const uint8_t *data,
                                    uint16_t length, void (*done)(void));
void z80_banked_pio_disable(void);
bool z80_banked_pio_clock_start(uint32_t hz);
void z80_banked_pio_clock_stop(void);
void z80_banked_pio_clock_resume(void);
bool z80_banked_pio_poll(void);
typedef struct {
  uint32_t reads, writes, pins;
  unsigned clock_pc, io_pc, irqs;
  bool active, running;
#ifdef Z80_IO_PROFILING
  uint8_t port, value;
  bool read;
#endif
} z80_banked_pio_status_t;
#ifdef Z80_IO_PROFILING
/* Core-0 service cost in clk_sys cycles since the previous call (which
 * resets the window): per IN service work from request to reply,
 * per OUT to apply it. PIO-to-IRQ entry latency and the Z80's own wait
 * states, deferred readiness polling and worker wait time are not included.
 * The max ports identify the cycles that set each maximum. */
typedef struct {
  bool available;
  uint8_t in_max_port, out_max_port;
  uint32_t in_count, in_max_cycles, out_count, out_max_cycles;
  uint64_t in_cycles, out_cycles;
} z80_banked_pio_latency_t;
z80_banked_pio_latency_t z80_banked_pio_take_latency(void);
#endif
z80_banked_pio_status_t z80_banked_pio_status(void);

#endif
