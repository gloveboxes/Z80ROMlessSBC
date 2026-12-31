#ifndef Z80SBC_SRAM_H
#define Z80SBC_SRAM_H

#include <stdbool.h>
#include <stdint.h>

enum {
  Z80_SRAM_BANK_RUNTIME_BYTES = 0x100,
  Z80_SRAM_BANK_RESIDENT_BYTES = 0x2200,
  Z80_SRAM_BANK_INIT_BYTES = Z80_SRAM_BANK_RUNTIME_BYTES + Z80_SRAM_BANK_RESIDENT_BYTES,
};

bool z80_sram_prepare_loader(void);
/* Loader session required. Probe A16 isolation, initialize bank-1 page zero,
 * service, allocator, authoritative BDOS and mirrored BIOS from the validated
 * 64 KiB bank-0 boot image. Logs separate load/readback passes. False means
 * the board must not run; every exit selects bank 0. */
bool z80_sram_prepare_banked_memory(const uint8_t *base_image);
/* Called at each logged bank-1 step; Z80_SRAM_BANK_INIT_BYTES is the total. */
typedef void (*z80_sram_progress_t)(bool verifying, unsigned completed);
void z80_sram_on_bank_progress(z80_sram_progress_t callback);
bool z80_sram_write_byte(uint16_t address, uint8_t value);
bool z80_sram_read_byte(uint16_t address, uint8_t *value);
bool z80_sram_load(uint16_t address, const uint8_t *data, uint32_t length);
bool z80_sram_verify(uint16_t address, const uint8_t *data, uint32_t length);
bool z80_sram_pattern_test(bool complement);
bool z80_sram_march_test(void);

#endif
