# Panel input modules

`input_module/` builds Arduino firmware for the ATtiny1614-SSN and ATtiny1624. Each PCB gets its pin layout, module ID and I²C address from EEPROM. The firmware reads and validates that record at boot. A blank chip or a bad record stays off the I²C bus.

For the ATtiny1624, use the [Nano programmer's serial menu](../nano_updi/README.md). Its presets use PB1 (pin 8) for SDA and PB0 (pin 9) for SCL. The wiring and CONFIG UART below apply to the ATtiny1614.

The `ballpoint_game` receiver uses the ATtiny1624 `bcd_pair` preset as ID 1 at `0x30` and `pot_team` as ID 2 at `0x31`. Connect both modules to the receiver's 3.3 V, GND, GPIO21/SDA and GPIO22/SCL. See the [game profile](conveyor-bench.md#game-profile) for mapping and fallback behavior.

## Hardware

| Signal | ATtiny1614 SOIC pin | Connection |
| --- | --- | --- |
| GND | 14 | Common ground |
| +3.3 V | 1 | Module supply |
| DATA 1 | PA1, pin 11 | SDA in RUN, module TX in CONFIG |
| DATA 2 | PA2, pin 12 | SCL in RUN, module RX in CONFIG |
| UPDI | PA0, pin 10 | SerialUPDI programmer |
| Mode | PA3, pin 13 | Open for RUN, grounded for CONFIG |

The mode switch is read at power-up. Unplug the I²C cable before switching to CONFIG and cross TX/RX with a 3.3 V UART adapter. CONFIG prints the provisioned ID, address and current values at 115200 baud, 8N1. It is read-only. UPDI handles EEPROM writes and remains available in either mode.

The ESP32 uses GPIO21/SDA and GPIO22/SCL with 3.3 V bus pull-ups and common ground. The firmware uses 100 kHz I²C. Leave UPDI unwired on the panel harness if programming is done through a separate pad.

| Profile | Default provisioning ID / address | Control 1 wiring | Value |
| --- | --- | --- | --- |
| [`pot`](../input_module/profiles/pot.json) | 1 / `0x30` | Wiper PA4, pot ends to 3.3 V and GND | 0–1024 |
| [`bcd_pair`](../input_module/profiles/bcd_pair.json) | 2 / `0x31` | Tens `PB0 PB1 PB2 PB3`, ones `PA4 PA5 PA6 PA7`, in bit order 1, 2, 4, 8 | 0–99 |
| [`team_switch`](../input_module/profiles/team_switch.json) | 3 / `0x32` | Red PA4, blue PA5, common to GND | Red −1, neutral 0, blue +1 |

Digital controls use pull-ups. The BCD profile assumes that each asserted bit closes to a common wired to ground. Check the thumbwheel's contact pattern and bit labels before wiring. BCD digits above 9 and a switch with both contacts closed produce unavailable values once stable. A `button` profile control uses one active-low input and reports 0 or 1.

## Build and provision

From `ballpoint/`, build once with `pio run -d input_module`. Use `input_module/.pio/build/attiny1614/firmware.hex` on all three PCBs. The firmware target uses a 10 MHz system clock with the factory-selected 20 MHz internal oscillator, divided by two in the Arduino core.

Generate a raw EEPROM image per physical module. These examples produce the default Ballpoint modules.

```text
python input_module/provision.py pot --id 1 --address 0x30 --output pot.bin
python input_module/provision.py bcd_pair --id 2 --address 0x31 --output bcd_pair.bin
python input_module/provision.py team_switch --id 3 --address 0x32 --output team_switch.bin
```

To flash and provision one device, connect the SerialUPDI adapter and substitute its COM port. Verify both regions. The first command erases flash and can erase EEPROM unless the device's EESAVE fuse is set. Always follow a full flash with the matching EEPROM file if EEPROM retention has not been verified. To replace only the profile, run just the second command. [Microchip programmer options](https://github.com/microchip-pic-avr-tools/pymcuprog/blob/main/help.md)

```text
pymcuprog write -t uart -u COM3 -d attiny1614 --erase --verify -f input_module/.pio/build/attiny1614/firmware.hex
pymcuprog write -t uart -u COM3 -d attiny1614 -m eeprom -o 0 --verify -f pot.bin
```

Select a built-in profile by name or pass a path to a JSON profile. Each entry in `controls` has an `id`, `type`, and ordered `pins` list. A pot plus a switch could use `pot` on `PA4` and `team_switch` on `PA5, PA6` with different control IDs. Module IDs and I²C addresses must be unique within a panel. The generator rejects reserved pins, reused pins and repeated control IDs. EEPROM begins at offset zero and holds an 87-byte profile with an identification marker, version and CRC-8. Firmware validates the pin usage again before enabling I²C.

## ESP32 polling and bench check

The ESP32 polls slots `0x30` through `0x37`, expecting IDs 1 through 8 respectively. Each slot is read about every 64 ms. Empty slots require no setup. A module expires after 250 ms without a valid reply. A legitimate zero remains distinct from an unavailable module or control. The core serial monitor logs changed reports. Game logic can use `PanelInputs::read(moduleId, controlId, now, value)` to get a fresh value.

Each read returns a 29-byte frame with marker `0xBC`, version `1`, module ID, control count, eight `(control ID, int16 little-endian value)` slots and a CRC-8 over the preceding bytes (polynomial `0x07`, initial value zero). Unused slots are zero-padded. Normal values are −1024 through 1024 and −32768 means the control is unavailable.

1. In CONFIG mode, check each module's identity and verify its full range or all switch positions. Turn both wheels independently to confirm tens, ones and bit order.
2. In RUN mode, attach the three modules together and leave the other five addresses empty. Confirm that the ESP32 shows IDs 1, 2 and 3 and reports changes to each input.
3. Unplug a module on the bench and confirm that it becomes unavailable. Reconnect it and verify that polling resumes. Try a blank module and verify it does not respond on the bus.
