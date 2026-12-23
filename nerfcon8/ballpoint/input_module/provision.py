"""Generate the board's EEPROM image independently of the AVR firmware build."""

import argparse
import json
from pathlib import Path


MAX_CONTROLS = 8
ENTRY_SIZE = 10
INPUT_TYPES = {
    "pot": (1, 1), "team_switch": (2, 2), "bcd_pair": (3, 8), "button": (4, 1),
    "bcd_scan": (5, 6),
}
PINS = {**{f"PA{i}": i for i in range(1, 8)}, **{f"PB{i}": i + 8 for i in range(4)}}
RESERVED_PINS = {"attiny1614": {"PA1", "PA2", "PA3"}, "attiny1624": {"PB0", "PB1"}}


def crc8(data):
    crc = 0
    for byte in data:
        crc ^= byte
        for _ in range(8):
            crc = ((crc << 1) ^ (0x07 if crc & 0x80 else 0)) & 0xFF
    return crc


def make_image(profile, module_id, address):
    if not 1 <= module_id <= 255:
        raise ValueError("module ID must be 1–255")
    if not 0x08 <= address <= 0x77:
        raise ValueError("I2C address must be 0x08–0x77")

    controls = profile.get("controls") if isinstance(profile, dict) else None
    if not isinstance(controls, list) or not 1 <= len(controls) <= MAX_CONTROLS:
        raise ValueError(f"profile needs 1–{MAX_CONTROLS} controls")
    mcu = profile.get("mcu", "attiny1614")
    if not isinstance(mcu, str) or mcu not in RESERVED_PINS:
        raise ValueError(f"unsupported MCU {mcu!r}")

    data = bytearray(b"BP")
    data.extend((1, module_id, address, len(controls)))
    used_ids = set()
    used_pins = set()
    for control in controls:
        if not isinstance(control, dict) or set(control) != {"id", "type", "pins"}:
            raise ValueError("a control needs id, type and pins")
        control_id, kind, pins = control["id"], control["type"], control["pins"]
        if type(control_id) is not int or not 1 <= control_id <= 255 or control_id in used_ids:
            raise ValueError(f"invalid or duplicate control ID {control_id!r}")
        if not isinstance(kind, str) or kind not in INPUT_TYPES:
            raise ValueError(f"unknown control type {kind!r}")
        kind_id, pin_count = INPUT_TYPES[kind]
        if not isinstance(pins, list) or len(pins) != pin_count:
            raise ValueError(f"{kind} needs {pin_count} pin(s)")

        used_ids.add(control_id)
        data.extend((control_id, kind_id))
        for pin in pins:
            if not isinstance(pin, str) or pin not in PINS or pin in RESERVED_PINS[mcu]:
                raise ValueError(f"pin {pin!r} is unavailable for controls on {mcu}")
            if pin in used_pins:
                raise ValueError(f"pin {pin} is assigned more than once")
            if kind == "pot" and PINS[pin] > 9:
                raise ValueError(f"pin {pin} has no supported ADC input")
            used_pins.add(pin)
            data.append(PINS[pin])
        data.extend([0xFF] * (8 - pin_count))

    data.extend([0xFF] * (ENTRY_SIZE * (MAX_CONTROLS - len(controls))))
    data.append(crc8(data))
    return bytes(data)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("profile", help="built-in name or path to a JSON profile")
    parser.add_argument("--id", required=True, type=lambda s: int(s, 0), help="module ID")
    parser.add_argument("--address", required=True, type=lambda s: int(s, 0), help="7-bit I2C address")
    parser.add_argument("--output", required=True, type=Path, help="path to a raw .bin EEPROM image")
    args = parser.parse_args()
    profile_path = Path(args.profile)
    if profile_path.suffix != ".json":
        profile_path = Path(__file__).with_name("profiles") / f"{args.profile}.json"
    if args.output.suffix.lower() != ".bin":
        parser.error("output must be a .bin file")

    try:
        profile = json.loads(profile_path.read_text(encoding="utf-8"))
        data = make_image(profile, args.id, args.address)
        args.output.write_bytes(data)
    except (OSError, ValueError) as exc:
        parser.error(str(exc))
    print(f"{args.output} ({len(data)} bytes) | {profile_path.stem} | ID {args.id} | I2C 0x{args.address:02X}")


if __name__ == "__main__":
    main()
