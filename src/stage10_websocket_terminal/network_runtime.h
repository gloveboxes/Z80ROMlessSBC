#ifndef Z80_NETWORK_RUNTIME_H
#define Z80_NETWORK_RUNTIME_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

bool z80_network_poll(bool allow_portal);
uint32_t z80_network_generation(void);
/* Maximum online CYW43 poll gap since boot, in microseconds. */
uint32_t z80_network_poll_gap_max_us(void);
/* Core 1 only. Phase names must be string literals. */
void z80_network_phase_done(const char *phase);
void z80_network_pass_done(void);
typedef struct {
  const char *phase;
  uint32_t at_us, gap_us, phase_us, blocks, commit_us, erase_us, program_us;
} z80_poll_event_t;
typedef struct {
  uint32_t thresholds[4], flash_over_100, blocks_max, network_max_us;
  z80_poll_event_t peak, last_slow;
} z80_poll_stats_t;
bool z80_network_poll_stats(z80_poll_stats_t *stats);
void z80_network_core1_service(bool allow_portal);
/* Keep supervisor transport alive while disk/application workers are paused. */
void z80_network_terminal_core1_service(void);

#ifdef __cplusplus
}
#endif
#endif
