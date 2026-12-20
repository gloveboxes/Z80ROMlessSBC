"""Run SETTINGS.COM and its DXSVC assembly on CP/M with modeled service replies."""
from collections import deque
from pathlib import Path
import shutil
import unittest

import cpm_boot_z80_test as boot

ROOT = Path(__file__).resolve().parents[3]


class SettingsExecution(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        boot.CpmBootExecution.setUpClass()
        program = ROOT / "build/z80-fixtures/settings/SETTINGS.COM"
        cls.disk = boot.build_images.install_files(boot.CpmBootExecution.disks[2],
                                                   {"SETTINGS.COM": program.read_bytes()},
                                                   (), shutil.which("cpmcp"))

    def setUp(self):
        self.case = boot.CpmBootExecution()
        self.case.setUp()
        self.case.disks[2] = bytearray(self.disk)
        self.env = {}
        self.requests = []
        self.status = 0
        self.group = None
        self.request = bytearray()
        self.reply = deque()
        self.model_polls = 0
        self.model_start_error = None
        self.model_reply = b"\x02\x00llama3.2:latest,qwen3:8b"
        self.reboot_error = False
        self.case.machine.set_input_callback(self.read_port)
        self.case.machine.set_output_callback(self.write_port)
        self.case.until_prompt()

    def read_port(self, address):
        port = address & 0x17
        if port == 2:
            return self.status
        if port == 4:
            self.assertTrue(self.reply)
            byte = self.reply.popleft()
            if not self.reply and self.status == 2:
                self.status = 0
            return byte
        return self.case.read_port(address)

    def write_port(self, address, value):
        port = address & 0x17
        if port == 2:
            if value in (0, 1):
                self.status = 0
                self.reply.clear()
            else:
                self.assertEqual(self.status, 0)
                self.group = value
                self.status = 3
                self.request.clear()
        elif port == 3:
            self.assertEqual(self.status, 3)
            self.request.append(value)
            if len(self.request) >= 2 and len(self.request) == 2 + int.from_bytes(self.request[:2], "little"):
                self.handle(self.group, bytes(self.request[2:]))
        else:
            self.case.write_port(address, value)

    def respond(self, data=None, error=None):
        if error is not None:
            self.status = 255
            data = bytes([error])
        elif data is None:
            self.status = 1
            return
        else:
            self.status = 2
        self.reply.extend(len(data).to_bytes(2, "little") + data)

    def handle(self, group, payload):
        self.requests.append((group, payload))
        if group == 0x30:
            op, length = payload[:2]
            key = payload[2:2 + length].decode("ascii")
            rest = payload[2 + length:]
            if op == 2:
                self.assertEqual(rest, b"")
                if key in self.env:
                    self.respond(self.env[key])
                else:
                    self.respond(error=20)
            elif op == 3:
                self.assertEqual(len(rest) - 2, int.from_bytes(rest[:2], "little"))
                self.env[key] = rest[2:]
                self.respond()
            else:
                self.fail(f"Unexpected ENV operation {op}")
        elif group == 0x50:
            if payload == b"\x06":
                self.model_polls = 0
                self.respond(error=self.model_start_error)
            elif payload == b"\x07":
                self.model_polls += 1
                self.respond(b"\x01\x00" if self.model_polls == 1 else self.model_reply)
            else:
                self.fail(f"Unexpected chat request {payload!r}")
        elif group == 0x21:
            self.assertEqual(payload, b"\x02\xa5")
            self.respond(error=18 if self.reboot_error else None)
        else:
            self.fail(f"Unexpected group {group}")

    def run_settings(self, lines):
        start = len(self.case.output)
        self.case.input.extend(b"C:SETTINGS\r")
        # Wait until the transient prompts for input. The CCP can buffer a
        # typeahead character while loading the program.
        for _ in range(1000):
            self.case.machine.ticks_to_stop = 10000
            self.case.machine.run()
            if self.case.output[start:].endswith(b"> "):
                break
        else:
            self.fail("SETTINGS did not show its menu")
        self.case.input.extend(("\r".join(lines) + "\r").encode("ascii"))
        output = self.case.until_prompt(start)
        self.assertIn(b"System settings", output)
        self.assertFalse(self.case.input)
        return output

    def test_edit_and_read_back(self):
        output = self.run_settings([
            "1", "Test Network", "2", "tiny", "2", "test-password",
            "3", "192.168.1.256", "3", "192.168.1.42",
            "4", "m", "local:latest", "5", "0", "5", "2048",
            "6", "2.1", "6", "0.7", "7", "test-api-key",
            "8", "lat=99&lon=0", "8", "lat=-33.9&lon=151.2",
            "9", "1", "9", "kelvin",
            "10", "Australia/Sydney", "10", "AEST-10AEDT,M10.1.0,M4.1.0/3",
            "0",
        ])
        self.assertEqual(output.count(b"Invalid value."), 7, output.decode("ascii"))
        self.assertNotIn(b"test-password", output)
        self.assertNotIn(b"test-api-key", output)
        self.assertEqual(self.env, {
            "WIFI_SSID": b"Test Network", "WIFI_PASSWORD": b"test-password",
            "CHAT_SERVER_IP": b"192.168.1.42", "CHAT_MODEL": b"local:latest",
            "CHAT_MAX_TOKENS": b"2048", "CHAT_TEMPERATURE": b"0.7",
            "OWM_KEY": b"test-api-key", "OWM_LOCATION": b"lat=-33.9&lon=151.2",
            "OWM_UNITS": b"metric", "TZ": b"AEST-10AEDT,M10.1.0,M4.1.0/3",
        })
        output = self.run_settings(["1", "", "2", "/clear", "0"])
        self.assertIn(b"[Test Network]", output)
        self.assertIn(b"[set]", output)
        self.assertNotIn(b"test-password", output)
        self.assertEqual(self.env["WIFI_PASSWORD"], b"")
        self.assertEqual(self.env["WIFI_SSID"], b"Test Network")

    def test_choose_unset_weather_units(self):
        output = self.run_settings(["9", "4", "12", "0", "0"])
        self.assertIn(b"Weather units [not set]", output)
        for option in (b"1. metric", b"2. imperial", b"3. standard"):
            self.assertIn(option, output)
        self.assertEqual(output.count(b"Invalid selection."), 2)
        self.assertNotIn("OWM_UNITS", self.env)

        output = self.run_settings(["9", "2", "9", "/clear", "9", "", "0"])
        self.assertIn(b"Weather units [imperial]", output)
        self.assertEqual(output.count(b"Weather units [not set]"), 2)
        self.assertEqual(self.env["OWM_UNITS"], b"")

        self.run_settings(["9", "3", "0"])
        self.assertEqual(self.env["OWM_UNITS"], b"standard")

    def test_model_address_required(self):
        output = self.run_settings(["4", "0"])
        self.assertIn(b"Ollama server IP is not set. Set option 3 first.", output)
        self.assertNotIn((0x50, b"\x06"), self.requests)
        self.env["CHAT_SERVER_IP"] = b"invalid"
        output = self.run_settings(["4", "0"])
        self.assertIn(b"Invalid Ollama server IP", output)
        self.assertNotIn((0x50, b"\x06"), self.requests)

    def test_model_selection_and_failure(self):
        self.env["CHAT_SERVER_IP"] = b"192.0.2.42"
        output = self.run_settings(["4", "2", "0"])
        self.assertIn(b"1. llama3.2:latest", output)
        self.assertIn(b"2. qwen3:8b", output)
        self.assertEqual(self.env["CHAT_MODEL"], b"qwen3:8b")
        self.assertNotIn(b"Choose Ollama model from server", output)
        self.model_reply = b"\x03\x00Wi-Fi unavailable"
        output = self.run_settings(["4", "0", "0"])
        self.assertIn(b"Cannot list models: Wi-Fi unavailable", output)
        self.assertEqual(self.env["CHAT_MODEL"], b"qwen3:8b")
        self.model_start_error = 2
        output = self.run_settings(["4", "0", "0"])
        self.assertIn(b"Model discovery is unavailable (service error 2).", output)
        self.assertEqual(self.env["CHAT_MODEL"], b"qwen3:8b")
        self.model_start_error = None
        self.model_reply = b"\x02"
        output = self.run_settings(["4", "0", "0"])
        self.assertIn(b"Cannot list models (service error 19).", output)
        self.assertEqual(self.env["CHAT_MODEL"], b"qwen3:8b")

    def test_maximum_environment_values(self):
        timezone = "<" + "A" * 252 + ">0"
        password = "A" * 64
        self.run_settings(["2", password, "10", timezone, "0"])
        self.assertEqual(self.env["WIFI_PASSWORD"], password.encode("ascii"))
        self.assertEqual(self.env["TZ"], timezone.encode("ascii"))
        output = self.run_settings(["10", "", "0"])
        self.assertIn(timezone.encode("ascii"), output)

    def test_numeric_field_boundaries(self):
        output = self.run_settings([
            "3", "0000.1.2.3", "3", "001.2.3.255",
            "8", "lat=90", "8", "lat=90.000&lon=-180.000",
            "10", "UTC0DST,J0,365", "10", "UTC0:00:60",
            "10", "UTC+0:59:59DST,J1/-167:59:59,365",
            "0",
        ])
        self.assertEqual(output.count(b"Invalid value."), 4)
        self.assertEqual(self.env["CHAT_SERVER_IP"], b"001.2.3.255")
        self.assertEqual(self.env["OWM_LOCATION"], b"lat=90.000&lon=-180.000")
        self.assertEqual(self.env["TZ"], b"UTC+0:59:59DST,J1/-167:59:59,365")

    def test_reply_token_range(self):
        output = self.run_settings(["5", "1", "0"])
        self.assertIn(b"5. Maximum reply tokens (1-4096)", output)
        self.assertEqual(self.env["CHAT_MAX_TOKENS"], b"1")
        output = self.run_settings(["5", "4096", "5", "4097", "5", "65537",
                                    "5", "0", "0"])
        self.assertEqual(output.count(b"Invalid value."), 3)
        self.assertEqual(self.env["CHAT_MAX_TOKENS"], b"4096")

    def test_fixed_utc_offsets(self):
        output = self.run_settings(["10", "+11", "10", "", "0"])
        self.assertIn(b"no daylight saving", output)
        self.assertIn(b"Timezone [UTC-11] (POSIX TZ; offset sign reversed)", output)
        self.assertEqual(self.env["TZ"], b"UTC-11")
        for offset, stored in (("-03:30", b"UTC+03:30"), ("+05:45", b"UTC-05:45"),
                               ("+0", b"UTC-0")):
            with self.subTest(offset=offset):
                self.run_settings(["10", offset, "0"])
                self.assertEqual(self.env["TZ"], stored)
        output = self.run_settings(["10", "+24", "10", "-00:60", "10", "+1:5",
                                    "10", "+01:30:00", "0"])
        self.assertEqual(output.count(b"Invalid UTC offset"), 4)
        self.assertEqual(self.env["TZ"], b"UTC-0")

    def test_maximum_model_list(self):
        self.env["CHAT_SERVER_IP"] = b"192.0.2.42"
        names = [f"m{i:02d}" + "x" * 61 for i in range(16)]
        self.model_reply = b"\x02\x01" + ",".join(names).encode("ascii")
        output = self.run_settings(["4", "16", "0"])
        self.assertIn(b"Model list truncated.", output)
        self.assertIn(("16. " + names[-1]).encode("ascii"), output)
        self.assertEqual(self.env["CHAT_MODEL"], names[-1].encode("ascii"))

    def test_reboot_confirmation_and_failure(self):
        output = self.run_settings(["11", "n", "0"])
        self.assertIn(b"Reboot cancelled.", output)
        self.assertNotIn((0x21, b"\x02\xa5"), self.requests)
        self.reboot_error = True
        output = self.run_settings(["11", "y", "0"])
        self.assertIn(b"Reboot failed.", output)
        self.reboot_error = False
        output = self.run_settings(["11", "Y"])
        self.assertIn(b"Rebooting...", output)
        self.assertEqual(self.requests.count((0x21, b"\x02\xa5")), 2)


if __name__ == "__main__":
    unittest.main(verbosity=2)
