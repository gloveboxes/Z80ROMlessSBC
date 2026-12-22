# Frequency Qualification (Optional)

The project breadboard runs stably at 20 MHz. See the
[20 MHz oscilloscope measurement](../hardware/oscilloscope.md#20-mhz-no-io-clock-measurement)
for the recorded clock evidence and capture procedure. Phase 9 and the 20 MHz
Phase 10 target use that configuration after SRAM loading and verification.
The SMT PCB runs stably at an overclocked 30 MHz using its Phase 10 target.

!!! warning "30 MHz SMT overclock"
    A 30 MHz clock gives 16.67 ns per half-cycle before propagation and skew.
    The [Z84C0020PEC](../reference/datasheets.md) specifies at least 20 ns
    HIGH and LOW. The SMT board's SN74AHCT32DR gates WAIT#, SRAM OE# and
    the Pico data driver. It does not change the CPU clock limits or the
    35 ns SRAM access time. The 240 MHz Pico also runs outside its rating.

    For a new PCB assembly, qualify the hardware from 1 MHz before testing
    the 30 MHz run clock.
    Measure CLK at the CPU, WAIT# setup, SRAM read data and write strobes,
    and bus turnaround after an IN. Repeat cold boots, `BANKED`, disk
    readback and terminal traffic with Wi-Fi active. Use disposable data
    during testing and stop on any mismatch or reset.

Additional frequency testing is optional. Complete the normal phase tests;
use this check if you change the wiring, components, or clock configuration,
or want measurements from your own board.

1. On the breadboard, run the [20 MHz soak test](20mhz-soak.md). On the
   PCB, follow the [hardware qualification procedure](../pcb/smt-design-considerations.md#hardware-qualification).
2. Measure the clock using the [oscilloscope guide](../hardware/oscilloscope.md).
3. Repeat the applicable Phase 9/10 boot, disk, and terminal checks. Record
   the measured frequency, firmware revision, and any errors.

A clock capture confirms frequency; functional tests confirm operation under
the tested workload. If a check fails, resolve it before continuing.
