#include <stdio.h>

#include "hardware/clocks.h"
#include "hardware/flash.h"
#include "hardware/watchdog.h"
#include "hardware/sync.h"
#include "pico/multicore.h"
#include "pico/stdlib.h"
#include "pico/util/queue.h"
#include "z80sbc/clock.h"
#include "z80sbc/cpu.h"
#include "z80sbc/flash_disk.h"
#include "z80sbc/flash_layout.h"
#if PICO_ON_DEVICE
#include "pico/binary_info.h"
bi_decl(bi_program_feature(Z80_FLASH_LAYOUT_FEATURE));
#endif
#include "z80sbc/io_trap.h"
#include "z80sbc/banked_pio.h"
#include "z80sbc/io_ports.h"
#include "z80sbc/sram.h"
#include "z80sbc/supervisor.h"
#include "z80sbc/terminal.h"
#include "usb_console.h"
#include "../common/io_service.h"
#include "disk_diagnostic_image.h"
#include "core_coordination.h"
#include "status_report.h"

#ifdef Z80_STAGE10_NETWORK
#include "network_runtime.h"
#include "network_setup.h"
#include "web_terminal.h"
#include "led_display.h"
#include "oled_display.h"
#include "speaker_io.h"
#endif

enum {
#if defined(Z80_STAGE10_30MHZ)
  RUN_CLOCK_HZ = 30000000,
  SYSTEM_CLOCK_HZ = 240000000,
#elif defined(Z80_STAGE10_10MHZ)
  RUN_CLOCK_HZ = 10000000,
  SYSTEM_CLOCK_HZ = 120000000,
#else
  RUN_CLOCK_HZ = 20000000,
  SYSTEM_CLOCK_HZ = 120000000,
#endif
  DIAGNOSTIC_BYTES = Z80_FLASH_DISK_SLOT_COUNT * Z80_FLASH_DISK_SLOT_BYTES,
};

static bool boot_attempted;
static bool image_verified;
static bool running;
static bool core1_started;
static bool runtime_started;
static bool startup_failed;
static bool loading;
#ifdef Z80_STAGE10_NETWORK
static bool config_reboot_after_stop;
static bool config_reboot_ready;
static absolute_time_t config_reboot_deadline;
static bool web_reboot_active;
static absolute_time_t web_reboot_deadline;
_Alignas(8) static uint32_t core1_network_stack[8192 / sizeof(uint32_t)];
#endif
static bool stop_requested;
static bool flush_submitted;
static bool bios_announced;
static bool ccp_announced;
static bool boot_timed_out;
static bool reset_was_watchdog;
static z80_io_trap_reset_fault_t reset_fault;
static const char *boot_failure;
static uint32_t boot_markers;
static bool flash_resuming;
static absolute_time_t boot_deadline;
static volatile bool diagnostic_active;
static volatile uint32_t diagnostic_count;
static volatile uint32_t diagnostic_result;
static uint32_t diagnostic_next_progress;
static uint32_t diagnostic_fault_offset;
static uint8_t diagnostic_expected;
static uint8_t diagnostic_actual;

static void publish_cpu_state(void) {
  __atomic_store_n(&cpu_state,
                   (running ? CPU_RUNNING : 0) |
                   (stop_requested ? CPU_STOPPING : 0) |
                   (loading ? CPU_LOADING : 0), __ATOMIC_RELEASE);
}

static uint8_t __not_in_flash_func(virtual_read)(uint8_t port, void *context) {
  (void)context;
  switch (port) {
  case 0x00:
  case 0x01:
    return z80_terminal_io_read(port);
  case 0x10:
  case 0x11:
  case 0x12:
  case 0x13:
  case 0x14:
    return z80_flash_disk_io_read(port);
  case IO_SERVICE_COMMAND_PORT:
  case IO_SERVICE_REQUEST_PORT:
  case IO_SERVICE_RESPONSE_PORT:
  case IO_TIMER_PORT:
    return z80_io_port_in(port);
#ifdef Z80_STAGE10_NETWORK
  case Z80_SPEAKER_PORT:
    return z80_speaker_in();
  case Z80_LED_DISPLAY_PORT:
    return z80_led_display_in();
#endif
  default:
    return 0xFF;
  }
}

static void __not_in_flash_func(diagnostic_byte)(uint8_t value) {
  uint32_t offset = diagnostic_count;
  if (offset < DIAGNOSTIC_BYTES) {
    const uint8_t *source =
        (const uint8_t *)(XIP_BASE + Z80_FLASH_DISK_OFFSET);
    if (value != source[offset] && diagnostic_result == 0) {
      diagnostic_fault_offset = offset;
      diagnostic_expected = source[offset];
      diagnostic_actual = value;
      diagnostic_result = 0xE1;
    }
  } else {
    diagnostic_result = 0xE1;
  }
  diagnostic_count = offset + 1;
}

static void __not_in_flash_func(boot_report)(uint8_t value) {
  if (diagnostic_active) {
    if (diagnostic_result == 0)
      diagnostic_result = value == 0x5A &&
                          diagnostic_count == DIAGNOSTIC_BYTES ? 0x5A : 0xE1;
  } else if (value == Z80_BOOT_REPORT_BIOS) {
    __atomic_fetch_or(&boot_markers, 1u, __ATOMIC_RELEASE);
  } else if (value == Z80_BOOT_REPORT_CCP) {
    __atomic_fetch_or(&boot_markers, 2u, __ATOMIC_RELEASE);
  }
}

static void __not_in_flash_func(virtual_write)(uint8_t port, uint8_t value,
                                              void *context) {
  (void)context;
  switch (port) {
  case 0x00:
    z80_terminal_io_write(port, value);
    break;
  case Z80_BOOT_REPORT_PORT:
    boot_report(value);
    break;
  case 0x06:
    if (diagnostic_active)
      diagnostic_byte(value);
    break;
  case 0x10:
  case 0x11:
  case 0x12:
  case 0x13:
  case 0x14:
    z80_flash_disk_io_write(port, value);
    break;
  case IO_SERVICE_COMMAND_PORT:
  case IO_SERVICE_REQUEST_PORT:
  case IO_SERVICE_RESPONSE_PORT:
  case IO_TIMER_PORT:
    z80_io_port_out(port, value);
    break;
#ifdef Z80_STAGE10_NETWORK
  case Z80_SPEAKER_PORT:
    z80_speaker_out(value);
    break;
  case Z80_LED_DISPLAY_PORT:
    z80_led_display_out(value);
    break;
#endif
  default:
    break;
  }
}

#ifdef Z80_STAGE10_NETWORK
// The shared I2C bus (OLED, speaker and LED display) is driven only from
// core 0, so a deferred speaker IN never waits on core 1's network and flash
// work.
static bool i2c_updates_allowed(void) {
  return running && !stop_requested && !loading &&
         !__atomic_load_n(&flash_pause_request, __ATOMIC_ACQUIRE);
}

static void core0_i2c_service(bool display_updates) {
  z80_speaker_service();
  z80_led_display_service(display_updates);
  z80_oled_service(display_updates);
}

static void core0_show_booting(bool active) {
  z80_oled_set_booting(active);
  // Leave no shared-bus transfer in flight across synchronous SRAM loading.
  while (!z80_oled_quiescent() || !z80_speaker_quiescent())
    core0_i2c_service(true);
}

static void show_bank1_progress(bool verifying, unsigned completed) {
  z80_oled_show_boot_progress(verifying, 1, completed, Z80_SRAM_BANK_INIT_BYTES);
}

static void show_boot_failure(const z80_boot_status_t *status) {
  char detail[20];
  const char *reason = detail;
  switch (status->error) {
  case Z80_BOOT_ERROR_WRITE:
  case Z80_BOOT_ERROR_READ:
  case Z80_BOOT_ERROR_MISMATCH:
    snprintf(detail, sizeof(detail), "%s B0 @%04X",
             status->phase == Z80_BOOT_LOAD ? "LOAD" : "VERIFY", status->address);
    break;
  case Z80_BOOT_ERROR_BANK1:
    reason = "B1 MEMORY FAULT";
    break;
  case Z80_BOOT_ERROR_MANIFEST:
  case Z80_BOOT_ERROR_PAYLOAD_CRC:
    reason = "BAD BOOT IMAGE";
    break;
  case Z80_BOOT_ERROR_JOURNAL:
    reason = "DISK JOURNAL";
    break;
  case Z80_BOOT_ERROR_LOADER:
    reason = "LOADER CONTROLS";
    break;
  default:
    reason = "SEE USB LOG";
    break;
  }
  z80_oled_show_boot_failure(reason);
}

static void core0_bus_wait(void) {
  core0_i2c_service(false);
  z80_io_trap_drain_writes();
}
#endif

static void hold_cpu(void) {
  z80_io_trap_disable();
  z80_cpu_fail_closed();
  running = false;
  image_verified = false;
  stop_requested = false;
  diagnostic_active = false;
}

static const char *fault_name(z80_flash_fault_point_t point) {
  static const char *const names[] = {
    "none", "after journal data", "after journal header",
    "after target erase", "after partial target program",
    "after target verification", "after journal header clear",
    "safe-execute entry failure", "safe-execute exit failure",
  };
  return point <= Z80_FLASH_FAULT_SAFE_EXECUTE_EXIT
             ? names[(unsigned int)point] : "invalid";
}

static bool observe_boot(const z80_boot_status_t *status, void *context) {
  (void)context;
  static const char *const phases[] = {
    "journal recovery", "manifest/CRC validation", "SRAM load",
    "SRAM verify", "verified; RESET held LOW",
  };
#ifdef Z80_STAGE10_NETWORK
  if (status->completed % 4096u == 0 &&
      (status->phase == Z80_BOOT_LOAD || status->phase == Z80_BOOT_VERIFY))
    z80_oled_show_boot_progress(status->phase == Z80_BOOT_VERIFY, 0,
                                status->completed, status->total);
#endif
  if (status->completed % 4096u == 0 &&
      (!Z80_STAGE09_AUTOBOOT ||
       (__atomic_load_n(&usb_state, __ATOMIC_ACQUIRE) & USB_CONNECTED))) {
    printf("[boot] %s: %lu/%lu\n", phases[status->phase],
           (unsigned long)status->completed, (unsigned long)status->total);
  }
  if (Z80_STAGE09_AUTOBOOT)
    return true;
  return !__atomic_load_n(&load_cancelled, __ATOMIC_ACQUIRE) &&
         (__atomic_load_n(&usb_state, __ATOMIC_ACQUIRE) & USB_CONNECTED);
}

static void load_image(void) {
  if (boot_attempted || running || runtime_started) {
    printf("\n[diag] Load already attempted; stop and reboot Pico to reload.\n");
    return;
  }
  boot_attempted = true;
  loading = true;
  __atomic_store_n(&load_cancelled, 0, __ATOMIC_RELEASE);
  publish_cpu_state();
  if (!Z80_STAGE09_AUTOBOOT)
    printf("\n[boot] Load/verify only; x cancels at a 256-byte boundary.\n");
#ifdef Z80_STAGE10_NETWORK
  core0_show_booting(true);
  z80_sram_on_bank_progress(show_bank1_progress);
#endif
  bool loaded = z80_flash_storage_init_observed(observe_boot, NULL);
  loading = false;
  publish_cpu_state();
  if (!loaded) {
    const z80_boot_status_t *status = z80_flash_boot_status();
    boot_failure = status_boot_error_name(status->error);
    hold_cpu();
    printf("[boot] FAIL: %s phase=%u completed=%lu address=%04x "
           "expected=%02x actual=%02x; RESET held LOW\n",
           status_boot_error_name(status->error), (unsigned int)status->phase,
           (unsigned long)status->completed, status->address,
           status->expected, status->actual);
#ifdef Z80_STAGE10_NETWORK
    show_boot_failure(status);  // Stays until reboot.
#endif
    return;
  }
#ifdef Z80_STAGE10_NETWORK
  core0_show_booting(false);
#endif
  image_verified = true;
  if (!Z80_STAGE09_AUTOBOOT)
    printf("[boot] PASS: 65536 bytes loaded and independently read back; "
           "CPU not running. Ctrl-] g starts CP/M at %lu MHz.\n",
           (unsigned long)(RUN_CLOCK_HZ / 1000000u));
}

static void start_cpm(void) {
  if (!image_verified || running || runtime_started) {
    printf("\n[diag] Start rejected: first load/verify with Ctrl-] l; "
           "a stopped run requires Pico reboot.\n");
    return;
  }
  __atomic_store_n(&boot_markers, 0, __ATOMIC_RELEASE);
  bios_announced = ccp_announced = false;
  boot_timed_out = false;
  z80_io_ports_init();
#ifdef Z80_STAGE10_NETWORK
  z80_banked_pio_set_read_gate(Z80_SPEAKER_PORT, z80_speaker_read_ready);
  // Core 0 waiting for BUSACK must keep finishing the speaker transfer that a
  // deferred IN is waiting for, and retrying that reply.
  z80_cpu_set_bus_wait_hook(core0_bus_wait);
#endif
  runtime_started = true;
  if (!z80_io_trap_enable(virtual_read, virtual_write, NULL) ||
      !z80_cpu_release_reset_and_run(RUN_CLOCK_HZ)) {
    boot_failure = "trap/clock start";
    hold_cpu();
    printf("[boot] FAIL: trap/clock start; RESET held LOW\n");
    return;
  }
  running = true;
#ifdef Z80_STAGE10_NETWORK
  z80_speaker_notify_active();
#endif
  __atomic_store_n(&workers_ready, 1, __ATOMIC_RELEASE);
  boot_deadline = make_timeout_time_ms(10000);
  if (!Z80_STAGE09_AUTOBOOT)
    printf("\n[boot] CPU released from reset; configured clock=%lu Hz. "
           "Waiting for BIOS evidence, not yet a CP/M PASS.\n",
           (unsigned long)z80_clock_get_hz());
}

static void start_disk_diagnostic(void) {
  if (!image_verified || runtime_started || running) {
    printf("\n[diag] Disk test requires Ctrl-] l and no prior run.\n");
    return;
  }
  image_verified = false;
  diagnostic_count = diagnostic_result = 0;
  diagnostic_fault_offset = UINT32_MAX;
  diagnostic_next_progress = 65536;
  if (!z80_cpu_load_and_verify(z80_disk_diagnostic,
                               sizeof(z80_disk_diagnostic))) {
    hold_cpu();
    printf("\n[diag] FAIL: disk diagnostic load/readback; RESET held LOW\n");
    return;
  }
  diagnostic_active = true;
  if (!z80_io_trap_enable(virtual_read, virtual_write, NULL) ||
      !z80_cpu_release_reset_and_run(RUN_CLOCK_HZ)) {
    hold_cpu();
    printf("\n[diag] FAIL: disk diagnostic start; RESET held LOW\n");
    return;
  }
  running = true;
#ifdef Z80_STAGE10_NETWORK
  z80_speaker_notify_active();
#endif
  boot_deadline = make_timeout_time_ms(300000);
  printf("\n[diag] Read-only Z80 INIR/OTIR disk test at %lu MHz: "
         "all 4 drives x 4096 records x 128 bytes. No disk writes. "
         "CP/M SRAM image replaced; reboot afterward.\n",
         (unsigned long)(RUN_CLOCK_HZ / 1000000u));
}

static core0_status_t status_state(void) {
  return (core0_status_t){
    .running = running,
    .boot_attempted = boot_attempted,
    .image_verified = image_verified,
    .bios_announced = bios_announced,
    .ccp_announced = ccp_announced,
    .reset_was_watchdog = reset_was_watchdog,
    .reset_fault = reset_fault,
    .boot_failure = boot_failure,
  };
}

static void print_status(bool requested) {
  core0_status_t state = status_state();
  status_print(&state, requested);
}

static void print_help(void) {
  core0_status_t state = status_state();
  status_print_help(&state);
}
static void diagnostic_command(int command) {
  if (command == 'l') {
    load_image();
  } else if (command == 'g') {
    start_cpm();
  } else if (command == 't') {
    start_disk_diagnostic();
  } else if (command == 's') {
    print_status(true);
  } else if (command == 'h') {
    print_help();
  } else if (command == 'x') {
    if (!running || diagnostic_active) {
      hold_cpu();
      printf("\n[diag] RESET held LOW; reboot required before a new run.\n");
      print_help();
    } else {
      stop_requested = true;
      flush_submitted = false;
      __atomic_store_n(&flash_pause_request, 1, __ATOMIC_RELEASE);
      printf("\n[diag] Stop requested; waiting for disk completion/flush.\n");
    }
  } else if (command == 'r') {
    if (running || stop_requested)
      printf("\n[diag] Reboot rejected: stop and flush with Ctrl-] x first.\n");
    else
      watchdog_reboot(0, 0, 0);
  } else if (command >= '0' && command <= '8') {
    if (!running) {
      printf("\n[diag] Fault command rejected: CPU is not running.\n");
      return;
    }
    z80_flash_fault_point_t point =
        (z80_flash_fault_point_t)(command - '0');
    z80_flash_disk_arm_fault(point);
    printf("\n[diag] Armed: %s; next disk write/flush may reboot Pico.\n",
           fault_name(point));
  } else {
    printf("\n[diag] Unknown command; Ctrl-] h for help.\n");
  }
}

static void service_control(void) {
#ifdef Z80_STAGE10_NETWORK
  if (z80_web_terminal_reboot_status() == Z80_WEB_REBOOT_REQUESTED) {
    if (config_reboot_after_stop || config_reboot_ready || stop_requested ||
        !running || diagnostic_active || z80_flash_disk_has_fatal_error()) {
      z80_web_terminal_set_reboot_status(Z80_WEB_REBOOT_REJECTED);
    } else if (z80_web_terminal_begin_reboot()) {
      web_reboot_active = true;
      web_reboot_deadline = make_timeout_time_ms(30000);
      config_reboot_after_stop = true;
      diagnostic_command('x');
    }
  }
  if (web_reboot_active &&
      z80_web_terminal_reboot_status() == Z80_WEB_REBOOT_TIMEOUT) {
    web_reboot_active = false;
    config_reboot_after_stop = config_reboot_ready = false;
    printf("\n[web] Reboot cancelled after network-side timeout; "
           "orderly stop remains pending.\n");
  }
  if (web_reboot_active && z80_flash_disk_has_fatal_error()) {
    web_reboot_active = false;
    config_reboot_after_stop = config_reboot_ready = false;
    z80_web_terminal_set_reboot_status(Z80_WEB_REBOOT_STORAGE_ERROR);
  }
  if (web_reboot_active && time_reached(web_reboot_deadline)) {
    web_reboot_active = false;
    config_reboot_after_stop = config_reboot_ready = false;
    // Keep draining/stopping; never force a reset through an unfinished write.
    z80_web_terminal_set_reboot_status(Z80_WEB_REBOOT_TIMEOUT);
    printf("\n[web] Reboot timed out; automatic restart cancelled. "
           "Orderly stop remains pending.\n");
  }
  if (config_reboot_ready && time_reached(config_reboot_deadline)) {
    config_reboot_ready = false;
    watchdog_reboot(0, 0, 0);
    return;
  }
#endif
  /* Peek without the queue lock, which would mask the PIO1 IRQ on every pass.
   * Core 0 is the only consumer, so a racing add is seen on the next pass. */
  uint16_t command;
  if (queue_get_level_unsafe(&control_commands) != 0 &&
      queue_try_remove(&control_commands, &command)) {
#ifdef Z80_STAGE10_NETWORK
    if (command == USB_CONFIG_REBOOT) {
      if (!running || diagnostic_active || z80_flash_disk_has_fatal_error()) {
        printf("\n[config] FAIL: automatic reboot rejected: CP/M is not "
               "running normally or storage has failed. CPU state unchanged; "
               "inspect Ctrl-] s before manual recovery.\n");
      } else {
        config_reboot_after_stop = true;
        if (!stop_requested)
          diagnostic_command('x');
      }
    } else if ((config_reboot_after_stop || config_reboot_ready) &&
               command != 's' && command != 'h' &&
               command != USB_REPORT_CONNECTION) {
      printf("\n[config] Orderly reboot in progress; command rejected.\n");
    } else
#endif
    if (command == USB_REPORT_CONNECTION) {
      if (!Z80_STAGE09_AUTOBOOT) {
        print_help();
        print_status(false);
      } else if (!running && !loading && boot_attempted) {
        printf("\n[boot] %s; RESET held LOW. Ctrl-] s for status, "
               "Ctrl-] r to reboot.\n",
               boot_failure != NULL ? "FAIL: automatic CP/M boot stopped"
                                    : "CP/M stopped");
        print_status(false);
      }
    } else if (startup_failed && command != 'r' && command != 's' &&
               command != 'h') {
      printf("\n[diag] Rejected: core 1 initialization failed; CPU held reset.\n");
    } else {
      diagnostic_command(command);
    }
  }
  publish_cpu_state();
}

static void service_run(void) {
  if (!running)
    return;
  if (diagnostic_active) {
    uint32_t interrupts = save_and_disable_interrupts();
    uint32_t count = diagnostic_count;
    uint32_t result = diagnostic_result;
    restore_interrupts(interrupts);
    if (result != 0 || time_reached(boot_deadline)) {
      hold_cpu();
      printf("\n[diag] %s: disk bytes checked=%lu/%u "
             "fault_offset=%08lx expected=%02x actual=%02x; "
             "RESET held LOW; Ctrl-] r then load CP/M again.\n",
             result == 0x5A ? "PASS" : "FAIL",
             (unsigned long)count, DIAGNOSTIC_BYTES,
             (unsigned long)diagnostic_fault_offset,
             diagnostic_expected, diagnostic_actual);
    } else if (count >= diagnostic_next_progress) {
      printf("[diag] disk bytes checked=%lu/%u\n",
             (unsigned long)count, DIAGNOSTIC_BYTES);
      diagnostic_next_progress += 65536;
    }
    return;
  }
  uint32_t markers = __atomic_load_n(&boot_markers, __ATOMIC_ACQUIRE);
  if ((markers & 1u) && !bios_announced) {
    bios_announced = true;
    if (!Z80_STAGE09_AUTOBOOT)
      printf("\n[boot] Observed BIOS cold-entry report from Z80.\n");
  }
  if ((markers & 2u) && !ccp_announced) {
    ccp_announced = true;
    if (!Z80_STAGE09_AUTOBOOT)
      printf("\n[boot] Observed BIOS handoff to CCP; "
             "confirm A>, DIR and transient/warm-boot tests manually.\n");
  }
  if (!boot_timed_out && (!bios_announced || !ccp_announced) &&
      time_reached(boot_deadline)) {
    boot_failure = "BIOS/CCP evidence timeout";
    printf("\n[boot] FAIL: BIOS/CCP evidence timeout; stopping safely. "
           "Rebuild/provision the matching boot package if markers are absent.\n");
    status_print_pio();
    stop_requested = true;
    boot_timed_out = true;
    __atomic_store_n(&flash_pause_request, 1, __ATOMIC_RELEASE);
  }
  if (z80_flash_disk_has_fatal_error()) {
#ifdef Z80_STAGE10_NETWORK
    if (config_reboot_after_stop) {
      config_reboot_after_stop = false;
      printf("\n[config] FAIL: storage error; automatic reboot cancelled.\n");
    }
    if (web_reboot_active) {
      web_reboot_active = false;
      z80_web_terminal_set_reboot_status(Z80_WEB_REBOOT_STORAGE_ERROR);
    }
#endif
    boot_failure = "fatal storage error";
    hold_cpu();
    printf("\n[diag] FAIL: fatal storage error; RESET held LOW. "
           "Reboot to recover; preserve USB log.\n");
    return;
  }
#ifdef Z80_STAGE10_NETWORK
  if (bios_announced && ccp_announced && !stop_requested &&
      z80_web_terminal_reboot_status() == Z80_WEB_REBOOT_IDLE)
    z80_web_terminal_set_reboot_status(Z80_WEB_REBOOT_CPM_READY);
#endif
  if (!stop_requested)
    return;
  if (flash_resuming) {
    if (!__atomic_load_n(&flash_paused, __ATOMIC_ACQUIRE)) {
      flash_resuming = false;
      flush_submitted = false;
      __atomic_store_n(&flash_pause_request, 1, __ATOMIC_RELEASE);
    }
    return;
  }
  if (__atomic_load_n(&flash_paused, __ATOMIC_ACQUIRE)) {
    // PIO completes OUTs ahead of core 0. Park the Z80 between machine cycles,
    // then apply every completed OUT before deciding, so the disk state seen
    // here is exactly what the Z80 has issued.
    if (!z80_cpu_request_bus(500000)) {
      boot_failure = "stop bus request";
      hold_cpu();
      printf("\n[diag] FAIL: Z80 did not release the bus for stop; "
             "RESET held LOW.\n");
      return;
    }
    uint32_t interrupts = save_and_disable_interrupts();
    z80_io_trap_drain_writes();
    bool quiescent = z80_flash_disk_quiescent();
#ifdef Z80_STAGE10_NETWORK
    quiescent = quiescent && z80_speaker_quiescent();
#endif
    if (quiescent)
      hold_cpu();
    restore_interrupts(interrupts);
    if (!quiescent && !z80_cpu_release_bus(500000)) {
      boot_failure = "stop bus release";
      hold_cpu();
      printf("\n[diag] FAIL: Z80 bus release after stop check; "
             "RESET held LOW.\n");
      return;
    }
    if (quiescent) {
#ifdef Z80_STAGE10_NETWORK
      if (config_reboot_after_stop) {
        config_reboot_after_stop = false;
        config_reboot_ready = true;
        config_reboot_deadline = make_timeout_time_ms(1000);
        if (web_reboot_active)
          z80_web_terminal_set_reboot_status(Z80_WEB_REBOOT_RESTARTING);
        printf("\n[config] Disks flushed; RESET held LOW, clock stopped. "
               "Rebooting in one second.\n");
      } else
#endif
      {
        printf("\n[diag] Disk quiescent; RESET held LOW, clock stopped. "
               "Ctrl-] r reboots/reloads the supervisor.\n");
        print_help();
      }
    } else {
      flash_resuming = true;
      __atomic_store_n(&flash_pause_request, 0, __ATOMIC_RELEASE);
    }
  } else if (!flush_submitted) {
    z80_flash_disk_request_flush();
    flush_submitted = true;
  }
}

int core0_main(void) {
  z80_safe_startup();
  reset_was_watchdog = watchdog_caused_reboot();
  reset_fault = z80_io_trap_take_reset_fault();
#if defined(Z80_STAGE10_30MHZ)
  set_sys_clock_pll(SYSTEM_CLOCK_HZ * 6u, 3, 2);
#else
  set_sys_clock_pll(SYSTEM_CLOCK_HZ * 10u, 5, 2);
#endif
  z80_terminal_queue_init();
  queue_init(&control_commands, sizeof(uint16_t), 4);
  z80_usb_console_prepare();
#ifdef Z80_STAGE10_NETWORK
  z80_network_setup_init();
#endif
  bool clock_ready = clock_get_hz(clk_sys) == SYSTEM_CLOCK_HZ;
#ifdef Z80_STAGE10_NETWORK
  multicore_launch_core1_with_stack(core1_main, core1_network_stack,
                                   sizeof(core1_network_stack));
#else
  multicore_launch_core1(core1_main);
#endif
  core1_started = true;
  absolute_time_t ready_deadline = make_timeout_time_ms(1000);
  while (!__atomic_load_n(&core1_ready, __ATOMIC_ACQUIRE) &&
         !time_reached(ready_deadline))
    tight_loop_contents();
  if (!clock_ready ||
      __atomic_load_n(&core1_ready, __ATOMIC_ACQUIRE) != 1) {
    z80_cpu_fail_closed();
    startup_failed = true;
    boot_failure = !clock_ready ? "supervisor clock mismatch"
                               : "core 1 USB/flash-safe initialization";
    while (true) {
      printf("FAIL: %s; CPU held reset\n", boot_failure);
      service_control();
      busy_wait_us_32(1000000);
      tight_loop_contents();
    }
  }
#ifdef Z80_STAGE10_NETWORK
  z80_speaker_notify();
  // Complete the bounded probe and command transfer before the synchronous
  // SRAM loader. The ATtiny85 handles playback independently during loading.
  while (!z80_speaker_quiescent())
    z80_speaker_service();
  z80_led_display_init();
#endif
  if (Z80_STAGE09_AUTOBOOT) {
    load_image();
    if (image_verified)
      start_cpm();
  }
  publish_cpu_state();
  while (true) {
#ifdef Z80_STAGE10_NETWORK
    // Also finish cues when the CPU is held in reset or a boot has failed.
    core0_i2c_service(i2c_updates_allowed());
#endif
    if (__atomic_load_n(&workers_ready, __ATOMIC_ACQUIRE)) {
      z80_flash_core0_service();
    }
    if (core1_started && z80_io_ports_reboot_requested()) {
      hold_cpu();
      watchdog_reboot(0, 0, 0);
      while (true)
        tight_loop_contents();
    }
    service_control();
    service_run();
    publish_cpu_state();
    tight_loop_contents();
  }
}
