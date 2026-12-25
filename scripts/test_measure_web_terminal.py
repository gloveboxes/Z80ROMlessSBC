import subprocess
import sys
import tempfile
import unittest
from pathlib import Path


SCRIPT = Path(__file__).with_name("measure-web-terminal.py")

START = """[webcompression] raw=4294967290 wire=100 frames=1 attempts=1 fallbacks=0
[webframes] total=1 small=0 medium=0 large=0 near=0 full=1
[webperf] compression_us=4294967290 max_us=100 would_block=0 poll_gap_max_us=876
"""
END = """[webcompression] raw=2042 wire=1636 frames=2 attempts=3 fallbacks=1
[webframes] total=3 small=0 medium=0 large=0 near=0 full=3
[webperf] compression_us=34 max_us=100 would_block=1 poll_gap_max_us=900
"""


class TerminalMeasurement(unittest.TestCase):
    def run_log(self, log, seconds="0.5"):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "status.txt"
            path.write_text(log)
            return subprocess.run([sys.executable, str(SCRIPT), str(path), "--seconds", seconds],
                                  text=True, capture_output=True)

    def test_counter_wrap(self):
        result = self.run_log(START + END)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("Compression time 40 us\n", result.stdout)
        self.assertIn("Throughput 4.00 KiB/s", result.stdout)
        self.assertIn("Payload saved 25.0%, compressor 20.0 us/KiB", result.stdout)
        self.assertIn("Attempts 2, fallbacks 1, TCP blocks 1", result.stdout)

    def test_reject_bad_intervals(self):
        for log in (START, START + START, START + END + END,
                    START + END.replace("full=3", "full=2")):
            self.assertNotEqual(self.run_log(log).returncode, 0)
        self.assertNotEqual(self.run_log(START + END, "0").returncode, 0)
