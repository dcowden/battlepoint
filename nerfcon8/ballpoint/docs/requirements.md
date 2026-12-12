# NerfCon 8 Ballpoint requirements

Draft for iteration. This station measures capture progress by counting balls that pass through its feeder. The ESP32 runs the game locally.

## Firmware projects

| PlatformIO project | Responsibility | Starter state |
| --- | --- | --- |
| `core/` | ESP32 game state, settings, conveyor, ball counting, audio and rollsign messages | The `esp32dev` target receives tile reports, polls panel inputs and plays a legacy DFPlayer startup clip. The separate `conveyor_bench` environment tests DRV8833 motor control, raw TCS34725 readings and one color event per detected passage. |
| `tile_reader/` | nRF52 receiver for custom 2.4 GHz tile packets and serial bridge to the ESP32 | The nRF52840 target filters, expires and forwards tile reports. |
| `tile/` | Firmware for the existing nRF52 Control Squares tiles | Preserves the magnetometer and indicator mapping and broadcasts presence over the raw nRF52840 radio. |
| `input_module/` | ATtiny1614 panel input modules | One flash image, with separate EEPROM profiles for speed, team and the paired BCD wheels. |
| `rollsign/` | ATtiny1614 rollsign controller | UART homing and positioning, optical pitch and index sensing, and DRV8411A motor control. |

Open each project folder separately in VS Code with PlatformIO. From `nerfcon8/ballpoint`, build a project with `pio run -d <project folder>`. This builds locally without uploading.

## Functional requirements

### Tile presence and radio

- Reuse the installed nRF52 Control Squares hardware. Preserve the tile's sensing and status indication when replacing BLE with a custom 2.4 GHz link. The copied baseline uses a QMC5883P magnetometer, a NeoPixel, and a tile ID such as `CS-01`. The separate ESP32-C3 Control Squares variant is a different hardware target. Confirm the installed revision before flashing.
- Each station has a configurable tile ID allowlist. The reader listens for those IDs and sends the ESP32 presence changes and status over a dedicated serial link. Count each eligible occupied tile at most once, regardless of retransmissions.
- The link must distinguish an empty tile from a tile that has stopped reporting. The [tile link specification](tile-link.md) defines the implemented versioned reports, radio channel, UART framing, state refresh and expiry. Verify timing and reliability on the bench.
- The reader's allowlist is configured per station at build time. Full reports at boot and periodically let the core recover after either MCU restarts. The core expires reports if its UART goes silent.

### Conveyor

- The speed potentiometer sets the base feed speed. During play, commanded speed is proportional to the number of eligible occupied tiles and changes when the pot or occupied count changes. Zero occupied tiles means zero commanded speed. Clamp the output to the driver and mechanism's usable range.
- Proposed model is `command = clamp(base_per_tile × occupied_count, 0, max_command)`. Calibrate the pot mapping and determine whether duty cycle is sufficient or actual speed needs feedback.
- Keep motor drive disabled at boot, outside active play, and when required input is unavailable. Confirm the final driver's fault behavior on the bench.
- The [conveyor bench build](conveyor-bench.md) uses a 5 V DRV8833 driver, GPIO25 PWM and a speed pot on GPIO34. A held switch on GPIO27 supplies one red occupant through the proximity interface. The PWM range while occupied is 25–100%, with a configurable floor. The interface can combine occupancy sources by team for the game firmware.

### Ball detection and scoring

- Use the I²C TCS34725 to detect ball passages and classify each as red, blue, yellow, or unknown. Count one event per physical ball, even when a ball spans multiple samples. Reject unknown samples as scoring events and verify the fastest expected ball spacing on the real feeder.
- In red mode, red and yellow balls each score one. In blue mode, blue and yellow balls each score one. The opposing color scores zero. Score only during active play. The neutral-mode scoring rule is open.
- The count of accepted balls drives capture progress. The configured ball target determines victory. Calibrate the sensor with the actual balls and lighting, and decide whether a separate passage trigger is needed if the color sensor cannot separate adjacent balls reliably.

### Control panel

- ATtiny1614 modules read the speed potentiometer, two four-bit BCD wheels and three-position team switch. The ESP32 polls them on I²C. The [panel input module guide](panel-inputs.md) defines wiring, EEPROM provisioning, module IDs and the wire format. A module can report multiple controls if its PCB has pins for them.
- Input values refresh during operation as soon as they are stable. The firmware averages the pot samples, debounces the switch and wheels, and reports invalid BCD digits or contradictory switch contacts as unavailable. The BCD module reports `00` as zero. Decide what zero means for game rules.
- Decide what happens to accumulated score if team color changes mid-game and whether lowering the target to or below the current score immediately declares a winner. These choices must be explicit before field use.

### Game events and rollsign

- The ESP32 owns the game state and publishes game start, stop, capture in progress, capture completion, and winner events, using the older Battlepoint game and event managers as references. The ball target and count replace time-based capture progress for Ballpoint.
- The ESP32 maps the current game state, score and target to an absolute display position or screen. The dedicated ATtiny1614 rollsign handles homing, motion and position tracking. The [rollsign guide](rollsign.md) defines the UART commands, acknowledgments, wiring and optical belt layout. ESP32 command integration is pending.
- Specify start, stop and reset inputs, whether victory is local to one station or coordinated across stations, and which state the sign shows when idle. Confirm the UART wiring and cable length at the station.

### Audio

- Play cues for game start, stop, capture in progress, capture complete and winner. Audio playback must leave the game loop free to service the sensor, panel, motor and serial links.
- Use a DFPlayer Mini with the existing Battlepoint SD card. Ballpoint copies the ESP32 Clock's [`sound.cpp`](../core/src/sound.cpp) and [`sound.h`](../core/src/sound.h), including its 49 playback IDs and its indexed `play()` calls. Keep the card's existing files and ordering.
- The DFPlayer uses UART1 at 9600 baud, 8N1. Connect DFPlayer TX to ESP32 GPIO33 (RX), DFPlayer RX to ESP32 GPIO32 (TX), and join ground. The tile reader remains on UART2. Core initialization plays one of the legacy startup clips and retains the Clock's behavior of stopping startup if the DFPlayer fails to initialize.

## Decisions for the next iteration

1. Confirm the actual tile board and ESP32 board, available flash partitions, UART allocation and motor driver interface. Bench-test the input modules with the physical controls.
2. Agree on eligible occupancy for red, blue and neutral stations, neutral behavior, live threshold and team changes, start and stop controls, and whether stations coordinate a winner.
3. Bench-test two tiles and one reader for identity filtering, simultaneous occupancy, packet loss, expiry, and reset recovery. Bench-test rollsign positioning and tune motor currents with the actual belt.
4. Measure ball spacing and color repeatability at full feed speed. Verify one score per matching or yellow ball, no score for the opposing color, immediate panel updates, proportional speed, and one win event when the target is reached.
5. Verify startup playback on the existing DFPlayer SD card and check event playback while the feeder is running once game events are wired up.

## Prior firmware references

- [`control_squares/pio_firmware_nrf52840`](../../../control_squares/pio_firmware_nrf52840) supplies the nRF52840 tile baseline. Its BLE implementation also scans for player tags. The Ballpoint radio currently reports `PT-UNK` for the player field.
- [`controlpoint/platformio_cpp_tests/lib/battlepoint/src`](../../../controlpoint/platformio_cpp_tests/lib/battlepoint/src) contains legacy game state, control-point events and audio dispatch.
- [`controlpoint/platformio/src/sounds`](../../../controlpoint/platformio/src/sounds) and [`sound.h`](../../../controlpoint/platformio/src/sound.h) contain the legacy audio assets and DFPlayer track mapping.
