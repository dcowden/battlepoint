# Ballpoint conveyor bench

The `conveyor_bench` environment in [`core/platformio.ini`](../core/platformio.ini) runs the DRV8833 conveyor with optical speed feedback, a speed pot, a hold-to-run switch and the TCS34725. It uses the same classic ESP32 target as Ballpoint and starts without the DFPlayer, tile reader, panel modules or rollsign attached.

Select [`conveyor_espnow`](espnow-tiles.md) to test this same setup with ESP32-C3 wireless tiles.

## Game profile

Select `ballpoint_game` in `core/` for multiplayer speed and scoring. It receives ESP-NOW directly, and an optional nRF52 tile reader connects to GPIO16 as described in the [tile link guide](tile-link.md).

The game polls two [ATtiny1624 panel modules](panel-inputs.md) over the color sensor's 3.3 V I²C bus. ID 1 at `0x30` supplies the win score from `c1`. ID 2 at `0x31` supplies the one-trigger speed from `c1` and team from `c2`. The speed setting maps 0–1000 to 30–120 RPM. The team switch reports −1 for red, 0 for neutral, and +1 for blue. Use 01–99 on the score wheels. Setting 00 uses the default.

Settings update while the game runs. After 250 ms without a valid module reply, the settings for that module fall back to their defaults. An unavailable control also uses its own default. The factory defaults are neutral, a 30 RPM one-trigger speed, the local hold-to-run switch enabled, and 10 balls to win. The game build gets its speed setting over I²C and leaves GPIO34 available.

For testing with the color breakout unplugged, keep an I²C pull-up from SDA to 3.3 V and a second from SCL to 3.3 V on the receiver. Any pull-ups fitted to the color breakout are disconnected along with it. `I2C` checks whether each address responds, and `Q` shows whether the game received valid panel reports.

From `nerfcon8/ballpoint`, upload with `pio run -d core -e ballpoint_game -t upload`. The game starts with a zero score on every boot. On the 115200-baud monitor, `STOP` pauses play and `RUN` resumes it. Press `Q` for one status row showing the team, score, tile counts, and conveyor readings. Press `QQ` quickly to toggle that row once per second. `panel1` and `panel2` show which modules have replied. `pot=-1` indicates the game is using the fallback minimum. `STATUS` shows the detailed view.

For a radio check with the conveyor off, enter `STOP` first. Watch for `RX ESP-NOW CS-01,N,PT-UNK,0` on the tile's idle heartbeat, then press and release each pad and look for `R`, `B`, `T` or `N` in the state field. The quick row includes `tiles=1 red=0 blue=0` when one tile is heard and both pads are released. The tile counts exclude the local switch. `PACKETS OFF` silences repeat packets while keeping state-change and timeout logs. `PACKETS ON` restores the full trace.

Zero active inputs stops the conveyor. One active input requests the speed set by the pot. Two request halfway from that speed to 175 RPM. Three or more request 175 RPM. With the pot halfway up, the targets for 0, 1, 2, and 3 or more active inputs are 0, 75, 125, and 175 RPM. A `T` report (both pads pressed) contributes one active input on a neutral station and zero on a red or blue station. If a tile disappears, its slot drops out after the radio timeout.

The monitor prints `BALL` for every detected passage and `SCORE` for each ball the station accepts. Red and blue stations accept their own color plus green. Neutral accepts red and blue. Reaching the target prints `VICTORY` once, stops the motor, and sets the game status to `GAMEOVER`. Changing the team mode starts a new round at zero and prints `GAME NEW`. Release any held conveyor input before starting the new round. An explicit `STOP` keeps the conveyor paused until `RUN`.

During a running game, three seconds of continuous occupancy at the TCS34725 stops the conveyor, including during a speed test. The monitor prints `GAMEOVER reason=CHUTE_BLOCKED`, and the NeoPixel stays orange. This preserves the score without awarding a victory. Clear the chute, then change team mode or reboot to start the next round. Changing modes while the chute is blocked starts a paused round. The cutoff uses the same Clear thresholds as ball detection and also detects a chute that is already blocked at startup. It applies to `ballpoint_game`.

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
| ESP32 GPIO34 | Speed pot wiper for `conveyor_bench` and `conveyor_espnow` |
| Speed pot outer lugs | 3.3 V and GND on the controller reading the pot. Swap these two wires if the knob increases the speed setting in the wrong direction. |
| ESP32 GPIO27 | Normally open switch to GND. Firmware enables the internal pull-up and assigns this pin to red. |
| Optical interrupter TX | ESP32 3.3 V through a 470 Ω series resistor. This is the bare IR LED anode. |
| Optical interrupter RX | ESP32 GPIO35, with a 10 kΩ pull-up from GPIO35 to 3.3 V. |
| Grounds | Join ESP32 GND, DRV8833 GND, motor supply negative, TCS34725 GND, pot ground, NeoPixel GND and the optical interrupter's common pin. |

With the 36-window wheel on the gearbox output, a clear window should pull RX near 0 V. A solid tooth should let RX rise near 3.3 V. GPIO35 is an input-only pin and uses the external pull-up in the table. Verify the voltages and common-ground pinout with a meter before connecting RX. With motor power off, turn the wheel one revolution and check that the edge count in `STATUS` increases by 36.

The bench counts a blocked interval when the beam clears, provided both the preceding clear interval and the blocked interval lasted at least 0.5 ms. Speed uses the time between the starts of accepted blocked intervals. To test by hand, start with the beam clear, then insert and remove an opaque card. The count should advance once, on removal.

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

The bench uploader uses 230400 baud. If `esptool` identifies the ESP32 but reports that it cannot communicate with the flash chip, power down the assembly, remove the ESP32 from the breadboard, and try again with just USB connected. Leave the development board's `CLK`, `CMD`, `D0`–`D3`, and `GPIO12` pins free for this test. A flash ID of `ff:ffff` means the flash chip did not answer the ID request. If that persists on the bare board, try a known-good data cable and direct USB port, then compare with another ESP32. [Espressif upload troubleshooting](https://docs.espressif.com/projects/esptool/en/latest/esp32/troubleshooting.html) · [ESP32 boot strapping pins](https://docs.espressif.com/projects/esptool/en/latest/esp32/advanced-topics/boot-mode-selection.html)

Hold the switch to run the belt at the pot's RPM setting. The input needs a stable 20 ms press, including when held at boot. The motor starts at the greater of 75% duty and the duty estimated for the target speed. Two usable encoder pulses hand control to the speed loop. If startup fails to get usable feedback within 750 ms, or feedback is lost for 750 ms while running, the drive stops. Release the switch before retrying. Releasing it sets PWM to zero as soon as the input is read and lets the motor coast.

| Command | Behavior |
| --- | --- |
| `RUN` | Re-enable switch control after a serial `STOP`. The motor runs only while a source reports occupancy. |
| `STOP` | Set duty to zero and disable conveyor control until `RUN` or a reboot. |
| `STATUS` | Show target and measured RPM, encoder edge count, PID gains, pot ADC, PWM, occupancy and the latest color reading. |
| `Q` | Show a single status row after a short pause to allow a second keypress. |
| `QQ` | Toggle one status row per second. Send both keys within 400 ms. |
| `PID <kp> <ki> <kd>` | Set the speed-loop gains for this session. The unloaded bench defaults are `0.0015 0.004 0`. PWM is expressed as a fraction from 0 to 1. |
| `STEP <rpm> <ms>` | Record 500 ms at zero, apply the chosen speed for 1–20 s, then cut drive and record the coast for 1.5 s. |
| `SPEEDTEST` | Sweep through 40, 60, 80, 100, 120, 140, 160, and 170 RPM with 3.75 seconds at each target. The 30-second drive ends automatically. |
| `AUTOTUNE` | Record a 0 → 100 → 0 RPM pulse with one second of drive. Then hold 175 RPM for five seconds and step directly down to 7 RPM for eight seconds. |
| `I2C` | Report idle SDA and SCL levels and probe the color sensor at `0x29`. The game also probes panel addresses `0x30` and `0x31`. The color sensor accepts TCS3472-family IDs `0x44` and `0x4D`. |
| `RAW ON` | Stream `ms,pot_adc,pwm_permille,red,green,blue,clear` CSV rows. The game build calls the second field `panel_pot`. |
| `RAW OFF` | Stop CSV streaming. Ball detection and `STATUS` continue. |
| `LIGHT ON` / `LIGHT OFF` | Turn the onboard white LED on or off. It starts on at boot. After a change, the detector skips two samples and waits for an empty chute. |
| `STACK` | Show the stack-light test color and brightness. |
| `STACK <RED\|BLUE\|YELLOW\|GREEN> [0-255]` | Set all 10 stack-light pixels to one color. Omit brightness to reuse the previous value. |
| `STACK BRIGHTNESS <0-255>` | Change stack-light brightness for the current color. |
| `STACK OFF` | Turn off all 10 stack-light pixels and keep the selected brightness for the next color. |
| `STACK AUTO` | Restore the live score meter in `ballpoint_game`. |
| `AUDIO STATUS` | While the motor is stopped, query the DFPlayer Mini on UART1 and report the microSD track count. |
| `STACK FLASH <RED\|BLUE\|YELLOW\|GREEN>` | Run the two-pulse ball flash without feeding a ball in `ballpoint_game`. |
| `COLOR AUTOTUNE` | In `ballpoint_game`, pause scoring and run the conveyor at 75 RPM to calibrate with 10 blue, 10 green, and 10 red balls. Enter again for progress. |
| `COLOR AUTOTUNE 4X` / `COLOR AUTOTUNE 16X` | Try the selected sensor gain for this run. The receiver saves it with a successful calibration and restores the previous gain if the run fails or is cancelled. |
| `COLOR AUTOTUNE CANCEL` | End the session and keep the previous calibration. |
| `SETTINGS SHOW` / `SETTINGS SAVE` | Show receiver settings or commit the current settings to EEPROM. |
| `DRIVE <startup PWM> <20 RPM PWM>` | In `ballpoint_game`, adjust the minimum startup duty and 20 RPM feedforward in thousandths while stopped. Save verified values with `SETTINGS SAVE`. |
| `SETTINGS FALLBACK <team> <min RPM> <win> <local>` | Set the fallback team (`-1` red, `0` neutral, `1` blue), one-trigger speed (30–120 RPM), win target, and local switch enable (`0` or `1`). |
| `THRESHOLDS <enter> <exit>` | Set the Clear thresholds for this session. The detector waits to see the empty chute before accepting another ball. |

### Stack-light test

Connect **GPIO18** to the stack strand's first **DIN**, the strand's **V+** to **5 V**, and its **GND** to the ESP32's ground. This output drives 10 NeoPixels in series at 800 kHz in GRB order, with a default brightness of 160/255. The ball indicator on GPIO23 has its own brightness. The test commands are available in `ballpoint_game`, `conveyor_espnow`, and `conveyor_bench`.

In `ballpoint_game`, red and blue teams fill the meter in their team color as the score approaches the target. Neutral uses the King of the Hill (KOTH) seesaw from the Target firmware. It starts with five blue and five red pixels, then shows each color's share of the scored red and blue balls. During play, a detected ball pulses all ten stack pixels in its color. Each pulse is 100 ms off and 100 ms on. After two pulses, the score meter returns with any point from that ball included. After the winning ball's pulses, the final meter flashes for one second on and one second off until the next round. A manual stack test lasts until the meter updates or you enter `STACK AUTO`.

### Field color calibration

Start `COLOR AUTOTUNE` with a powered conveyor and an empty chute under the lighting you will play in. The console summarizes 32 empty-chute samples and reports the Clear counts used to capture a possible passage, confirm a ball, and detect an empty chute. The batch order is blue, green, red. Load 10 balls of each color, with enough space for each ball to clear the sensor. After the first two batches, the conveyor stops for five seconds and then restarts. Wait for the console's feed message before loading the next color.

Each passage prints one line with raw RGBC, Clear rise, frame count, passage duration, and the previous profile's classification when available. A small fluctuation can be logged without increasing the ball count. At 16× gain, a ball needs a usable frame at least 10 Clear counts above the highest empty reading. The threshold increases if the empty readings vary. After the red batch, the conveyor pauses and the console prints the fitted Clear thresholds, gain and color profiles before writing a valid fit to EEPROM. An overlap or a failed write leaves the previous calibration active. Paste the `COLOR AUTOTUNE` lines to share the run. `STOP` or `COLOR AUTOTUNE CANCEL` aborts it.

The conveyor stays paused after calibration. Pass a ball of each color by hand and check the `BALL` messages before entering `RUN`. `SETTINGS SAVE` also saves manual Clear thresholds, PID gains, stack brightness, startup lamp state, and fallback game settings. Connected panel values take precedence over the fallback values at runtime.

```text
STACK RED 64
STACK BLUE
STACK YELLOW 128
STACK GREEN
STACK BRIGHTNESS 32
STACK OFF
```

### Example console session

Press `Q` or `QQ` without Enter in a terminal that sends each keystroke. End other commands with Enter. Commands and their options accept either case. The receiver echoes keystrokes during normal console use and pauses echo during `RAW ON` so it can stream clean CSV. Disable local echo in the terminal if each character appears twice. Lines beginning with `>` below are the commands you type, with `>` shown as notation. Sensor values, timestamps and the pot reading are examples.

```text
I: Ballpoint conveyor bench. Hold the switch to run. Press Q for status.
I: TCS34725 ready at I2C address 0x29

> STATUS
I: Motor OFF, pot ADC 2048, PWM 0/1000
Speed STOPPED, target 107.5 RPM, measured 0.0 RPM, encoder edges 0
PID Kp=0.0015 Ki=0.004 Kd=0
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

The pot requests **40–175 RPM** at the gearbox output, with a linear mapping across the configured ADC range. Actual speed depends on belt load, friction and tuning. Serial `STEP` tests can request speeds down to about 6.7 RPM, the speed that produces one rising edge every 250 ms with 36 windows. `kPotRawMin` and `kPotRawMax` default to 0 and 4095. Use the ADC values from `STATUS` at the two physical ends of the pot if those limits need calibration.

The speed loop runs every 20 ms using `PID_v1`, as in the [payload motor controller](../../../payload/motor_controller/motor_controller/MotorWithFeedback.cpp). The duty estimate adds a friction offset of `0.645` to the velocity feedforward, `0.00285 × target RPM`, and caps the result at full duty. The fit uses measured encoder averages of 39.5 and 87.9 RPM with mean PWM near 76% and 90%, respectively. The default gains are `Kp=0.0015`, `Ki=0`, and `Kd=0`. If you enable integral with `PID`, the correction and integrator are clamped to the PWM range available after subtracting the estimate, and the integrator starts at zero each time. Repeat the step-response tests with balls before choosing gains for normal operation.

### Speed response tests

`STEP`, `SPEEDTEST`, and `AUTOTUNE` command the motor over serial. Leave the run switch released and keep the conveyor clear when starting a test. Send `STOP` if you need to interrupt it. An encoder fault also ends the test. The tests release control back to the pot after the coast. A switch held when a test finishes has to be released before manual drive resumes.

Each `STEP DATA` row includes elapsed milliseconds, target RPM, measured RPM, PWM duty in thousandths and drive state. `STEP RESULT` reports the extrema and overshoot in the direction of the step. For a completed drive phase it also reports the mean, signed error compared with target, and speed range over the final 20% of the phase. `STEP DONE` marks the end of the trace. Use the trace to choose gains, then set them with `PID` and repeat under the same load.

The [proximity interface](../core/src/proximity.h) reports current red and blue occupancy. A held switch contributes one person to its configured team. `CombinedProximity` sums counts from distinct sources by team. A future tile source can report through the same interface. The current tile protocol reports an occupancy state per tile. Explicit headcounts would require a packet update.

## Ball detection and tuning

The TCS34725 handles both passage and color sensing. Start with its white LED and a matte-black backstop so balls raise the Clear reading above the empty-chute level. The detector uses a two-threshold latch like the [GemSort ESP32 project](https://github.com/Balaji-008/automated-color-based-gem-sorting-system). After seeing an empty chute it starts a passage when Clear reaches `enter` and emits one `BALL` log when Clear drops to `exit`. The NeoPixel flashes red, green or blue for 150 ms to match the reported color. It flashes white for `UNKNOWN`.

The bench tracks the empty-chute RGB levels between balls. For each passage it subtracts those levels from the sample with the highest unclipped Clear reading before classifying it. The log shows the original raw values for that sample and reports `RED`, `BLUE`, `GREEN` for the yellow-green reference ball, or `UNKNOWN` when the color signal is too weak or ambiguous. In `ballpoint_game`, detected `UNKNOWN` passages use blue for scoring under the usual team rules and log `score_color=BLUE`.

1. Verify that holding and releasing the switch starts and stops drive, then check direction and the loaded conveyor's minimum steady speed. Use `STATUS` to confirm that the encoder counts and the red occupancy count behave as expected. You can leave the motor off to test the color sensor by hand.
2. Use `RAW ON` to capture the empty chute and several passes of each ball color in the intended mount. The TCS34725 starts with 9.6 ms integration and 4× gain. If channels flatten near 4096 counts, review the gain, integration time or lighting. [TCS34725 datasheet](https://look.ams-osram.com/asset/c445632e-47db-4586-8b15-6b637d2dc915/TCS3472-DS000390.pdf)
3. Pick an `exit` above the highest empty-chute reading, then an `enter` above `exit` and at or below the weakest ball peak. The bench boots with `THRESHOLDS 50 48`, measured with an empty-path Clear reading of 45. Any overrides last until reboot. The [color classifier](../core/src/ball_passage.cpp) has the starting hue bands.
4. Check for one `BALL` line per ball, including a pair of same-color balls at the closest spacing and fastest speed. The detector needs at least one sample in the empty range between passages. `BALL` lines are interleaved with the raw rows. The raw CSV columns stay the same.
