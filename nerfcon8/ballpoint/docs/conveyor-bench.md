# Ballpoint conveyor bench

The `conveyor_bench` environment in [`core/platformio.ini`](../core/platformio.ini) runs the DRV8833 conveyor, a speed pot, a hold-to-run switch and the TCS34725. It uses the same classic ESP32 target as Ballpoint and starts without the DFPlayer, tile reader, panel modules or rollsign attached.

## Wiring

Use the numbers printed next to the pins on the 38-pin ESP32 development board. These are GPIO numbers.

| Connection | Wire to |
| --- | --- |
| ESP32 GPIO25 | DRV8833 `AIN1` or `IN1`, the PWM input |
| DRV8833 `AIN2` or `IN2` | Ground |
| DRV8833 `AOUT1` and `AOUT2` | The two brushed DC motor leads. Swap the leads if the belt runs backward. |
| DRV8833 `VM`, `VMOT` or `VCC` | 5 V motor supply positive |
| DRV8833 `nSLEEP`, `SLP` or `EEP` | Leave open if the breakout already pulls it high. If it stays low with the driver powered, add a 47 kΩ pull-up to the motor +5 V rail. |
| DRV8833 `nFAULT`, `FLT` or `ULT` | Leave open for this bench build. |
| ESP32 GPIO34 | Speed pot wiper, usually the center lug |
| Speed pot outer lugs | ESP32 3.3 V and GND. Swap these two wires if the knob increases duty in the wrong direction. |
| ESP32 GPIO27 | Normally open switch to GND. Firmware enables the internal pull-up and assigns this pin to red. |
| Grounds | Join ESP32 GND, DRV8833 GND, motor supply negative, TCS34725 GND, pot ground and NeoPixel GND. |

Wire the seven-pin TCS34725 breakout in the following order, viewed as labeled on the board.

```text
TCS34725 breakout                 ESP32
LED ------------------------------ GPIO26 (open drain)
INT                                leave open
SDA ------------------------------ GPIO21
SCL ------------------------------ GPIO22
3V3                                leave open (regulator output)
GND ------------------------------ GND
VIN ------------------------------ 3.3 V

ESP32 GPIO23 --- 74AHCT125 buffer --- 330 Ω --- NeoPixel DIN
5 V ----------------------------------------- NeoPixel VDD
Common GND ---------------------------------- NeoPixel GND
```

The indicator uses one 800 kHz GRB NeoPixel. Power the buffer from the same 5 V as the pixel, tie its used `/OE` low and put the series resistor near `DIN`. Leave the pixel's `DOUT` open. Use a 5 V supply available while the ESP32 runs so the sensor can be tested with the motor supply off. [NeoPixel wiring guidance](https://learn.adafruit.com/adafruit-neopixel-uberguide/best-practices)

The seven-pin layout uses a high level on `LED` to turn on the onboard white light and a low level to turn it off. GPIO26 releases the line for on and pulls it low for off. Put the external indicator outside the sensor hood so its flash stays out of the color readings. [Matching breakout pinout](https://m.media-amazon.com/images/I/A1vNkIxvMxL.pdf#page=3)

Power the ESP32 from USB and feed the motor's 5 V supply directly to `VM`. Keep the pot and sensor bus at 3.3 V. If the sensor breakout lacks I²C pull-ups, add one 4.7 kΩ resistor from each signal to 3.3 V. Check the DRV8833 breakout's current rating against the motor. The bench uses one bridge in drive/coast mode. [DRV8833 datasheet](https://www.ti.com/lit/ds/symlink/drv8833.pdf) · [ESP32 GPIO reference](https://docs.espressif.com/projects/esp-idf/en/latest/esp32/api-reference/peripherals/gpio.html)

## Build and run

Open `core/` in VS Code. In the PlatformIO sidebar, expand `conveyor_bench` under **Project Tasks** and run **Upload**. Open the serial monitor at **115200 baud**. The bench can run with the DFPlayer and nRF52 reader unplugged. You can also test the motor and switch with the color sensor unplugged.

From a terminal in `core/`, use these commands. Close any open serial monitor before uploading.

```text
pio run -e conveyor_bench -t upload
pio device monitor -e conveyor_bench
```

The bench uploader uses 115200 baud. If `esptool` identifies the ESP32 but reports that it cannot communicate with the flash chip, power down the assembly, remove the ESP32 from the breadboard, and try again with just USB connected. Leave the development board's `CLK`, `CMD`, `D0`–`D3`, and `GPIO12` pins free for this test. A flash ID of `ff:ffff` means the flash chip did not answer the ID request. If that persists on the bare board, try a known-good data cable and direct USB port, then compare with another ESP32. [Espressif upload troubleshooting](https://docs.espressif.com/projects/esptool/en/latest/esp32/troubleshooting.html) · [ESP32 boot strapping pins](https://docs.espressif.com/projects/esptool/en/latest/esp32/advanced-topics/boot-mode-selection.html)

Hold the switch to run the belt at the pot setting. The input needs a stable 20 ms press, including when held at boot. Releasing it sets PWM to zero as soon as the input is read. The motor then coasts.

| Command | Behavior |
| --- | --- |
| `RUN` | Re-enable switch control after a serial `STOP`. The motor runs only while a source reports occupancy. |
| `STOP` | Set duty to zero and disable conveyor control until `RUN` or a reboot. |
| `STATUS` | Show motor state, pot value, duty in thousandths, red and blue counts, sensor light state, Clear thresholds, passage count and latest color sample. |
| `I2C` | Report the idle SDA and SCL levels, probe address `0x29` and read the sensor ID. The bench accepts TCS3472-family IDs `0x44` and `0x4D`. |
| `RAW ON` | Stream `ms,pot_adc,pwm_permille,red,green,blue,clear` CSV rows. |
| `RAW OFF` | Stop CSV streaming. Ball detection and `STATUS` continue. |
| `LIGHT ON` / `LIGHT OFF` | Turn the onboard white LED on or off. It starts on at boot. After a change, the detector skips two samples and waits for an empty chute. |
| `THRESHOLDS <enter> <exit>` | Set the Clear thresholds for this session. The detector waits to see the empty chute before accepting another ball. |

### Example console session

Send uppercase commands followed by Enter. Lines beginning with `>` below are the commands you type, with `>` shown as notation. Sensor values, timestamps and the pot reading are examples.

```text
I: Ballpoint conveyor bench. Hold the switch to run. Type STATUS for occupancy.
I: TCS34725 ready at I2C address 0x29

> STATUS
I: Motor OFF, pot ADC 2048, PWM 0/1000
I: Proximity red=0 blue=0, conveyor control ENABLED
I: Sensor light ON
I: Clear enter=50 exit=48, passages=0
I: TCS34725 R=18 G=17 B=10 C=45

> RAW ON
ms,pot_adc,pwm_permille,red,green,blue,clear
7420,2048,0,18,17,10,45
7432,2048,0,84,37,23,140
7444,2048,0,18,17,10,45
I: BALL 1 7444 ms RED R=84 G=37 B=23 C=140

> RAW OFF
I: Raw sample streaming OFF
```

In this example, a red ball passes the sensor by hand with the motor off. The indicator flashes when the `BALL` line appears. If the sensor is unplugged at boot, the console reports `W: TCS34725 unavailable, retrying`. If you miss the startup lines, `STATUS` works at any time.

`kMinimumConveyorDuty = 0.25f` in the [bench entry point](../core/src/bench/main.cpp) sets the floor while running. `kPotRawMin` and `kPotRawMax` default to 0 and 4095. Use the ADC values from `STATUS` at the two physical ends of the pot if those limits need calibration. The floor describes PWM duty. Actual belt speed depends on motor load.

The [proximity interface](../core/src/proximity.h) reports current red and blue occupancy. A held switch contributes one person to its configured team. `CombinedProximity` sums counts from distinct sources by team. A future tile source can report through the same interface. The current tile protocol reports an occupancy state per tile. Explicit headcounts would require a packet update.

## Ball detection and tuning

The TCS34725 handles both passage and color sensing. Start with its white LED and a matte-black backstop so balls raise the Clear reading above the empty-chute level. The detector uses a two-threshold latch like the [GemSort ESP32 project](https://github.com/Balaji-008/automated-color-based-gem-sorting-system). After seeing an empty chute it starts a passage when Clear reaches `enter` and emits one `BALL` log when Clear drops to `exit`. The NeoPixel flashes red, green or blue for 150 ms to match the reported color. It flashes white for `UNKNOWN`.

The bench tracks the empty-chute RGB levels between balls. For each passage it subtracts those levels from the sample with the highest unclipped Clear reading before classifying it. The log shows the original raw values for that sample and reports `RED`, `BLUE`, `GREEN` for the yellow-green reference ball, or `UNKNOWN` when the color signal is too weak or ambiguous. The passage count includes unknown colors.

1. Verify that holding and releasing the switch starts and stops drive, then check direction and the loaded conveyor's minimum reliable starting duty. Use `STATUS` to confirm the red count changes between 0 and 1. You can leave the motor off to test the sensor by hand.
2. Use `RAW ON` to capture the empty chute and several passes of each ball color in the intended mount. The TCS34725 starts with 9.6 ms integration and 4× gain. If channels flatten near 4096 counts, review the gain, integration time or lighting. [TCS34725 datasheet](https://look.ams-osram.com/asset/c445632e-47db-4586-8b15-6b637d2dc915/TCS3472-DS000390.pdf)
3. Pick an `exit` above the highest empty-chute reading, then an `enter` above `exit` and at or below the weakest ball peak. The bench boots with `THRESHOLDS 50 48`, measured with an empty-path Clear reading of 45. Any overrides last until reboot. The [color classifier](../core/src/ball_passage.cpp) has the starting hue bands.
4. Check for one `BALL` line per ball, including a pair of same-color balls at the closest spacing and fastest speed. The detector needs at least one sample in the empty range between passages. `BALL` lines are interleaved with the raw rows. The raw CSV columns stay the same.
