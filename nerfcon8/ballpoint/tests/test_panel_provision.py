import json
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path


MODULE = Path(__file__).resolve().parents[1] / "input_module"


class ProvisioningTests(unittest.TestCase):
    def generate(self, profile, output, address="0x33"):
        return subprocess.run(
            [sys.executable, str(MODULE / "provision.py"), str(profile),
             "--id", "4", "--address", address, "--output", str(output)],
            capture_output=True, text=True, check=False,
        )

    def test_profiles_encode_wiring_and_identity(self):
        cases = {
            "pot": bytes((1, 1, 4, 255, 255, 255, 255, 255, 255, 255)),
            "team_switch": bytes((1, 2, 4, 5, 255, 255, 255, 255, 255, 255)),
            "bcd_pair": bytes((1, 3, 8, 9, 10, 11, 4, 5, 6, 7)),
        }
        with tempfile.TemporaryDirectory() as temp:
            for profile, expected in cases.items():
                with self.subTest(profile=profile):
                    output = Path(temp) / f"{profile}.bin"
                    result = self.generate(profile, output)
                    self.assertEqual(result.returncode, 0, result.stderr)
                    image = output.read_bytes()
                    self.assertEqual(len(image), 87)
                    self.assertEqual(image[:16], b"BP\x01\x04\x33\x01" + expected)

    def test_rejects_bad_pin_assignments(self):
        cases = (("pot", ["PA3"], "PA3"), ("pot", ["PB2"], "ADC"),
                 ("team_switch", ["PA4", "PA4"], "PA4"))
        with tempfile.TemporaryDirectory() as temp:
            profile = Path(temp) / "bad.json"
            output = Path(temp) / "bad.bin"
            for kind, pins, reason in cases:
                with self.subTest(kind=kind, pins=pins):
                    profile.write_text(json.dumps({"controls": [{"id": 1, "type": kind, "pins": pins}]}))
                    result = self.generate(profile, output)
                    self.assertNotEqual(result.returncode, 0)
                    self.assertIn(reason, result.stderr)
                    self.assertFalse(output.exists())

    def test_rejects_reserved_addresses(self):
        with tempfile.TemporaryDirectory() as temp:
            output = Path(temp) / "reserved.bin"
            result = self.generate("pot", output, "0x07")
            self.assertNotEqual(result.returncode, 0)
            self.assertIn("I2C address", result.stderr)
            self.assertFalse(output.exists())

    def test_attiny1624_presets_match_direct_and_scanned_bcd_wiring(self):
        expected = {
            "bcd_pair": bytes((1, 3, 4, 5, 6, 7, 11, 10, 1, 2)),
            "single_panel": bytes((3, 5, 7, 11, 10, 1, 2, 3, 255, 255)),
        }
        with tempfile.TemporaryDirectory() as temp:
            output = Path(temp) / "panel.bin"
            for name, entry in expected.items():
                with self.subTest(name=name):
                    path = MODULE / "profiles" / "attiny1624" / f"{name}.json"
                    result = self.generate(path, output)
                    self.assertEqual(result.returncode, 0, result.stderr)
                    image = output.read_bytes()
                    self.assertEqual(len(image), 87)
                    offset = 26 if name == "single_panel" else 6
                    self.assertEqual(image[offset:offset + 10], entry)

    def test_attiny1624_reserves_i2c_and_updi(self):
        with tempfile.TemporaryDirectory() as temp:
            profile = Path(temp) / "bad.json"
            output = Path(temp) / "bad.bin"
            for pin in ("PA0", "PB0", "PB1"):
                profile.write_text(json.dumps({"mcu": "attiny1624", "controls": [
                    {"id": 1, "type": "button", "pins": [pin]},
                ]}))
                result = self.generate(profile, output)
                self.assertNotEqual(result.returncode, 0)
                self.assertIn(pin, result.stderr)

    def test_one_module_can_provision_two_controls(self):
        with tempfile.TemporaryDirectory() as temp:
            profile = Path(temp) / "mixed.json"
            profile.write_text(json.dumps({"controls": [
                {"id": 7, "type": "pot", "pins": ["PA4"]},
                {"id": 9, "type": "team_switch", "pins": ["PA5", "PA6"]},
            ]}))
            output = Path(temp) / "mixed.bin"
            result = self.generate(profile, output)
            self.assertEqual(result.returncode, 0, result.stderr)
            image = output.read_bytes()
            self.assertEqual(image[5], 2)
            self.assertEqual(image[6:9], bytes((7, 1, 4)))
            self.assertEqual(image[16:20], bytes((9, 2, 5, 6)))


if __name__ == "__main__":
    unittest.main()
