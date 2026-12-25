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
typedef struct {
  uint32_t thresholds[4]; /* Cumulative gaps >= 5, 10, 50 and 100 ms. */
  uint32_t blocks_max;
} z80_poll_stats_t;
void z80_network_poll_stats(z80_poll_stats_t *stats);
void z80_network_core1_service(bool allow_portal);
/* Keep supervisor transport alive while disk/application workers are paused. */
void z80_network_terminal_core1_service(void);

#ifdef __cplusplus
}
#endif
#endif
