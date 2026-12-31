"""Run the DXSVC LED display assembly with a modeled port 16h display."""
from pathlib import Path
import unittest

from z80 import Z80Machine

ROOT = Path(__file__).resolve().parents[3]
PORT = 0x16
RESULT_PORT = 0x06

# (call, bytes sent when the display is present, or None when skipped)
CASES = (
    ("led_dec(0)", [1, 0, 0]),
    ("led_dec(9999)", [1, 0x0F, 0x27]),
    ("led_dec(-1)", [1, 0xFF, 0xFF]),
    ("led_dec(-999)", [1, 0x19, 0xFC]),
    ("led_dec(10000)", None),
    ("led_dec(-1000)", None),
    ("led_dec(40000u)", None),
    ("led_dec(65535u)", None),
    ("led_dec(65536L)", None),
    ("led_dec(0x1000000L)", None),
    ("led_dec(-65537L)", None),
    ("led_dec(-65536L)", None),
    ("led_hex(0)", [2, 0, 0]),
    ("led_hex(0xBEEFu)", [2, 0xEF, 0xBE]),
    ("led_hex(0xFFFFu)", [2, 0xFF, 0xFF]),
    ("led_hex(0x10000UL)", None),
    ("led_hex(0x1000000UL)", None),
    ("led_hex(-1)", None),
    ('led_text("AbZ~")', [3, *b"AbZ~"]),
    ('led_text("12.34")', [3, 0x31, 0xB2, 0x33, 0x34]),
    ('led_text("Hi")', [3, *b"Hi  "]),
    ('led_text("..5.")', [3, 0xAE, 0xB5, 0x20, 0x20]),
    ('led_text("HELLO")', None),
    ('led_text("A\\n")', None),
    ('led_text("\\351")', None),
    ("led_clear()", [3, *b"    "]),
    ("led_bright(0)", [4, 0]),
    ("led_bright(15)", [4, 15]),
    ("led_bright(16)", None),
    ("led_bright(-1)", None),
)
SOURCE = '#include "DXSVC.H"\nvoid outp(unsigned port, unsigned value);\nint main(void)\n{\n' + "".join(
    f"    outp({RESULT_PORT}, {call});\n" for call, _ in CASES) + "    return 0;\n}\n"


class LedApiExecution(unittest.TestCase):
    def execute(self, program: str, present: int):
        machine = Z80Machine()
        image = (ROOT / f"build/z80-fixtures/led/{program}.COM").read_bytes()
        machine.memory[0x100:0x100 + len(image)] = image
        machine.memory[0] = 0x76  # HALT on return to CP/M.
        machine.memory[5:8] = bytes((0xC3, 0x00, 0xF0))
        machine.memory[0xF000] = 0xC9
        machine.pc, machine.sp = 0x100, 0xEFFE
        calls, sent, reads = [], [], 0

        def read(address):
            nonlocal reads
            self.assertEqual(address & 0xFF, PORT)
            reads += 1
            return present

        def write(address, value):
            nonlocal sent, reads
            if address & 0xFF == RESULT_PORT:
                calls.append((value, reads, sent))
                sent, reads = [], 0
            else:
                self.assertEqual(address & 0xFF, PORT)
                sent.append(value)

        machine.set_input_callback(read)
        machine.set_output_callback(write)
        machine.ticks_to_stop = 5_000_000
        machine.run()
        self.assertTrue(machine.halted)
        return calls

    def test_ranges_packets_and_absent_display(self):
        for program in ("LEDASM", "LEDREF"):
            for present in (1, 0, 0xFF):
                calls = self.execute(program, present)
                self.assertEqual(len(calls), len(CASES))
                for (call, packet), actual in zip(CASES, calls):
                    with self.subTest(program=program, present=present, call=call):
                        if packet is None:
                            self.assertEqual(actual, (0, 0, []))
                        elif present == 1:
                            self.assertEqual(actual, (1, 1, packet))
                        else:
                            self.assertEqual(actual, (0, 1, []))


if __name__ == "__main__":
    unittest.main(verbosity=2)
