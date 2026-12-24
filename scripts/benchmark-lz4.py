# /// script
# requires-python = ">=3.10"
# dependencies = ["lz4==4.4.5", "pyelftools==0.32", "unicorn==2.1.4"]
# ///
"""Compare two Stage 10 Pico 2 W ELFs. Run with uv run scripts/benchmark-lz4.py.

Save the baseline Release ELF before rebuilding the same target with the same
toolchain. The benchmark counts emulated Cortex-M33 instructions in the linked
compressor and its callees. It does not measure RP2350 cycles or flash stalls.
"""

import argparse
from collections import defaultdict
from pathlib import Path
import random
from statistics import mean
from struct import pack

from elftools.elf.elffile import ELFFile
from lz4.block import decompress
from unicorn import UC_ARCH_ARM, UC_HOOK_CODE, UC_MODE_MCLASS, UC_MODE_THUMB, Uc
from unicorn.arm_const import (
    UC_ARM_REG_LR, UC_ARM_REG_PC, UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_R2,
    UC_ARM_REG_R3, UC_ARM_REG_SP, UC_CPU_ARM_CORTEX_M33,
)


class PicoEncoder:
    def __init__(self, path):
        self.cpu = Uc(UC_ARCH_ARM, UC_MODE_MCLASS | UC_MODE_THUMB)
        self.cpu.ctl_set_cpu_model(UC_CPU_ARM_CORTEX_M33)
        self.cpu.mem_map(0x10000000, 0x400000)
        self.cpu.mem_map(0x20000000, 0x82000)
        with path.open("rb") as stream:
            elf = ELFFile(stream)
            symbols = elf.get_section_by_name(".symtab")
            self.entry = symbols.get_symbol_by_name("LZ4_compress_fast_extState")[0]["st_value"]
            # Use the linked buffers and the same header offsets as pump_output().
            self.state = symbols.get_symbol_by_name("_ZN12_GLOBAL__N_1L17compression_stateE")[0]["st_value"]
            self.source = symbols.get_symbol_by_name("_ZN12_GLOBAL__N_1L6stagedE")[0]["st_value"] + 5
            self.destination = symbols.get_symbol_by_name("_ZN12_GLOBAL__N_1L10compressedE")[0]["st_value"] + 7
            for segment in elf.iter_segments(type="PT_LOAD"):
                if segment["p_filesz"]:
                    self.cpu.mem_write(segment["p_vaddr"], segment.data())
        self.cpu.hook_add(UC_HOOK_CODE, self.count_instruction)

    def count_instruction(self, cpu, address, size, user_data):
        self.instructions += 1

    def compress(self, data):
        stack = 0x20080000
        end = 0x103FF000
        capacity = len(data) - 18
        guard = b"\xa5" * 8
        self.cpu.mem_write(self.source, data)
        self.cpu.mem_write(self.destination - 1, b"\xa5" * (1 + capacity) + guard)
        # The fifth and sixth arguments are the output limit and acceleration.
        self.cpu.mem_write(stack, pack("<II", capacity, 1))
        self.cpu.reg_write(UC_ARM_REG_SP, stack)
        self.cpu.reg_write(UC_ARM_REG_LR, end | 1)
        self.cpu.reg_write(UC_ARM_REG_R0, self.state)
        self.cpu.reg_write(UC_ARM_REG_R1, self.source)
        self.cpu.reg_write(UC_ARM_REG_R2, self.destination)
        self.cpu.reg_write(UC_ARM_REG_R3, len(data))
        self.instructions = 0
        self.cpu.emu_start(self.entry | 1, end, count=100_000)
        if self.cpu.reg_read(UC_ARM_REG_PC) != end:
            raise RuntimeError("Compressor exceeded its instruction budget")
        length = self.cpu.reg_read(UC_ARM_REG_R0)
        if (length > capacity or
                self.cpu.mem_read(self.destination - 1, 1) != guard[:1] or
                self.cpu.mem_read(self.destination + capacity, len(guard)) != guard):
            raise RuntimeError("Compressor exceeded its output buffer")
        return bytes(self.cpu.mem_read(self.destination, length)), self.instructions


def workloads(minimum, maximum):
    rng = random.Random(12010)
    for size in range(minimum, maximum + 1):
        yield "Blank fill", b" " * size
        ansi = b"".join(
            f"\x1b[{row};{col}H\x1b[{rng.randrange(30, 38)}m"
            f"{rng.choice(('   ', '  2', '  4', ' 16', '128'))}".encode()
            for row in range(2, 22) for col in (4, 10, 16, 22)
        )
        yield "ANSI updates", ansi[:size]
        listing = b"".join(
            f"{rng.choice('ABCD')}: {rng.choice(('TOOLS', 'HELLO', 'README', 'OUTPUT', 'Z80ASM'))}"
            f"{rng.randrange(10)}.COM  {rng.randrange(100)}K\r\n".encode()
            for _ in range(64)
        )
        yield "Directory listing", listing[:size]
        yield "Mixed bytes", rng.randbytes(size // 2) + (b" CP/M " * size)[:size - size // 2]
        yield "Random text", bytes(rng.randrange(32, 127) for _ in range(size))
        yield "Random bytes", rng.randbytes(size)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("baseline", type=Path)
    parser.add_argument("candidate", type=Path)
    args = parser.parse_args()
    baseline, candidate = PicoEncoder(args.baseline), PicoEncoder(args.candidate)
    before, after = defaultdict(list), defaultdict(list)
    blocks = fallbacks = 0
    for name, data in workloads(256, 1024):
        expected, baseline_count = baseline.compress(data)
        actual, candidate_count = candidate.compress(data)
        if actual != expected:
            raise RuntimeError(f"Wire bytes differ for {name} at {len(data)} bytes")
        if actual:
            if decompress(actual, uncompressed_size=len(data)) != data:
                raise RuntimeError(f"Round trip failed for {name} at {len(data)} bytes")
            blocks += 1
        else:
            fallbacks += 1
        before[name].append(baseline_count)
        after[name].append(candidate_count)

    before["All frames"] = [count for counts in before.values() for count in counts]
    after["All frames"] = [count for counts in after.values() for count in counts]
    print(f"{'Workload':<18} {'Baseline mean':>14} {'Candidate mean':>14} {'Reduction':>10}"
          f" {'Baseline max':>14} {'Candidate max':>14}")
    for name, counts in before.items():
        old, new = mean(counts), mean(after[name])
        print(f"{name:<18} {old:14.1f} {new:14.1f} {1 - new / old:10.2%}"
              f" {max(counts):14d} {max(after[name]):14d}")
    print(f"{blocks} byte-identical LZ4 blocks decoded successfully and "
          f"{fallbacks} identical raw fallback decisions.")


if __name__ == "__main__":
    main()
