# Ballpoint rollsign

Open [`rollsign/`](../rollsign/) as a separate PlatformIO project. It uses the same ATtiny1614 and 10 MHz Arduino megaTinyCore setup as the panel modules. Its UART accepts terminal commands or commands from the ESP32.

## Wiring

| ATtiny1614 SOIC pin | Connection |
| --- | --- |
| 1, 14 | 3.3 V logic and common ground |
| 2, PA4 | Forward bridge IPROPI voltage |
| 3, PA5 | Reverse bridge IPROPI voltage |
| 4, PA6 | Screen index detector, low when a hole is seen |
| 5, PA7 | Position pitch detector, low when a hole is seen |
| 6, PB3 | Reverse bridge IN2 |
| 7, PB2 | Forward bridge IN2 |
| 8, PB1 | Reverse bridge IN1, PWM |
| 9, PB0 | Forward bridge IN1, PWM |
| 10, PA0 | UPDI programmer |
| 11, PA1 | UART TX to ESP32 RX or adapter RX |
| 12, PA2 | UART RX from ESP32 TX or adapter TX |
| 13, PA3 | Dedicated optical home limit, high when the home zone is reached |

Wire each motor so bridge `IN1=0, IN2=1` takes up belt on its own spool. Forward travel uses the forward spool for traction. In reverse the reverse spool takes over. The paying-out spool applies torque in its own winding direction throughout.

Each IPROPI output needs its own sense resistor to ground. Choose it and the hardware VREF setting for the intended motor-current limit and keep the ADC input in range. The firmware uses VDD as its ADC reference. Filter PWM ripple on the ADC side of the sense resistor and preserve the driver’s hardware current-limit response at IPROPI. The TI datasheet gives the sense gain and VREF formula. [DRV8411A datasheet](https://www.ti.com/lit/ds/symlink/drv8411a.pdf)

The optical inputs have pull-ups. The home detector should pull PA3 low through normal travel and release it high throughout the home-end zone. That zone must start far enough from the physical end to stop safely and stay asserted past the normal stopping point. The far end is a software limit based on counted positions.

## Belt layout

- Put evenly spaced holes on the position track. This can be the tractor-hole track or a separate optical pitch track with crowned rollers. Adjacent pitch holes must have a distinct dark gap.
- Put each screen mark between two consecutive pitch holes. Use two distinct index holes for screen zero and one for each other screen. At the sensors, the entire mark must pass between the pitch holes in either direction. Keep enough separation between holes for both levels to remain stable for at least 300 µs, plus polling margin, at the fastest belt speed.
- From the home end heading forward, the home limit must clear before the pitch hole preceding the double mark. The pitch hole after that mark defines position 0. During homing, the firmware checks up to 12 complete pitch intervals after the first hole and rejects a single mark before the home mark.
- A screen registers at the pitch hole immediately after its index mark in the forward direction. The firmware can approach a lower screen by going one pitch past it and then reapproaching forward. Screen spacing may vary. `POS` stops at the requested pitch without requiring a screen mark there. The selected stopping point is within the sensed pitch hole.

```text
                        Forward travel →
Home limit:  ASSERTED ──┐____________________________________________
Position track:            O          O       O       O          O
Index track:                   o o                          o
Position:                              0       1       2          3
Screen:                                0                          1
```

## Commands

Use 115200 baud, 8N1 and 3.3 V UART levels, with a common ground. Send one uppercase command per line. CR, LF and CRLF work. Wait for the reply before sending a new line.

| Command | Behavior |
| --- | --- |
| `HOME` | Find the home zone, move out of it, then find the double mark and register position and screen 0. If the home sensor is already active, begin by moving out of the zone. |
| `SCREEN n` | Move to screen ordinal `n`, starting at 0. |
| `POS n` | Move to absolute pitch position `n`, starting at 0. |
| `STATUS` | Read state, pitch position, last screen at or before that position, limit level, both ADC readings and the fault code. Unknown positions and screens are `-1`. |
| `STOP` | Coast both motors and discard position. Use `HOME` before another movement command. |

`OK` acknowledges a command. Use `STATUS` to check completion (`HOLDING`) or a `FAULT`. `HOME`, `SCREEN` and `POS` return `ERR BUSY` while motion is active. `ERR NEED_HOME` means positioning needs a fresh home. `ERR RANGE` means the ordinal exceeds the configured range. The firmware faults if it runs out of travel seeking a screen, loses pitch pulses, sees an unexpected home limit, or drifts off the stopped pitch hole. It coasts both motors on a fault. A new `HOME` clears the fault and reestablishes position.

```text
> STATUS
STATE HOLDING POS 3 SCREEN 1 HOME 0 ADC 12 16 FAULT NONE
```

## Build and bench setup

1. Set `ROLLSIGN_LAST_POSITION` to the last usable pitch position before the far end, allowing room to brake. Add `build_flags = -DROLLSIGN_LAST_POSITION=<actual position>` to [`platformio.ini`](../rollsign/platformio.ini), substituting the measured integer. With the default of zero, `HOME` returns `ERR UNCONFIGURED` and the motors stay off.
2. From `ballpoint/`, run `pio run -d rollsign`. Program `rollsign/.pio/build/attiny1614/firmware.hex` through PA0 with the same SerialUPDI method used for the [panel modules](panel-inputs.md). UART on PA1/PA2 is for runtime commands.
3. Verify the three sensors and motor polarity with the belt unloaded before running a full-length move. Check that the home zone can clear within four pitch entries. Check first and last position and approach an intermediate screen from both directions.
4. Tune the drive duty, homing duty and travel/hold current targets in [`rollsign_config.h`](../rollsign/src/rollsign_config.h). The current settings are raw 10-bit ADC counts. During travel the payoff bridge regulates sensed current, blending brake and coast if passive braking is already too strong. At rest the winding bridge brakes and the payoff bridge holds reduced current. Verify that the gearbox and brake hold the belt inside the pitch hole throughout the spool diameter range. Changing spool radius changes belt tension at the same motor torque.
