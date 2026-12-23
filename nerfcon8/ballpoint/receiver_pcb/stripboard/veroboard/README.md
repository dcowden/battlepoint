# BallPoint receiver on classic Veroboard

Use **single-sided continuous-strip board at 2.54 mm pitch**, with **28 holes per strip and 30 strips**. With half-pitch margins, the board is **71.1 × 76.2 mm**. This layout uses **37 cuts, 16 insulated jumpers, and two USB-C wires**. The layout shares continuous copper for driver power, the motor outputs, the local switch signal, the pot wiper, and sensor SDA. [Alternating-rail build for comparison](../README.md)

[Build drawings, wire maps, and 1:1 template](BallPoint_Veroboard.pdf) · [Jumper checklist](jumpers.csv) · [Complete pin and hole table](pins.csv) · [Reference schematic](../../rev_d/BallPoint_Receiver.kicad_sch)

## Build

1. Orient the copper strips **left to right**. Column A is on the left in the component-side view. Row 01 is at the ESP32 antenna edge. Use the printed 1:1 template to check the fit of both modules and the JST-XH headers before trimming. If a 2.50 mm JST-XH header binds in the 2.54 mm holes, use a pigtail with a 2.54 mm carrier header at the positions shown.
2. Flip the board **left to right** for the cut map. Clear the copper ring around each red-marked hole. Preserve the adjacent holes. Two straight columns account for 25 of the 37 cuts. Check each break with a meter before installing the jumpers or sockets.
3. Install the insulated jumpers using pages 2 and 3. Their W numbers match the checklist. Keep wires flat under the modules and keep the encoder wiring away from the motor wiring. Use wire sized for the motor current for the USB-C pigtails. The main **5 V and ground** strips are the left sections of **rows 22 and 23**, ending at the U-column cuts.
4. Fit the ESP32 sockets at **F01–F19** and **P01–P19**, with the antenna over the row 01 edge. Mount the HW-627 with **IN1 at R20** and **ULT at X20**. Support and insulate the female USB-C breakout with the receptacle facing out at the bottom edge. Connect its **V** to **Q22** and **G** to **Q23**. Leave the data pins open.
5. Before plugging in the modules, meter for shorts between the supply rails. With the bank connected, confirm 5 V at HW-627 VCC and J7 pin 3. Then fit the ESP32 and check 3.3 V at J8 pin 7 and J9 pin 2 before connecting those harnesses.

## Harnesses

These are the same cable pin orders as the alternating-rail layout. Pin 1 is the filled square on the component drawing.

| Connector | Pin 1 hole | Pin order 1 onward | Component-side direction |
| --- | --- | --- | --- |
| J5 motor and optointerrupter | AA27 | IR emitter anode, IR receiver output, ground, OUT1, OUT2 | Bottom to top |
| J6 local switch | B11 | Switch, ground | Top to bottom |
| J7 NeoPixel | B24 | DIN, ground, 5 V | Bottom to top |
| J8 TCS34725 | AA08 | LED, INT, SDA, SCL, 3V3, GND, VIN | Bottom to top |
| J9 speed pot | B07 | Ground, 3.3 V, wiper | Bottom to top |

J8's INT and 3V3 breakout terminals are isolated. J8's VIN receives 3.3 V. Use the sensor breakout's existing I²C pull-ups or fit 4.7 kΩ pull-ups to 3.3 V at the sensor if needed.

## Discrete parts

| Part | Holes | Value or orientation |
| --- | --- | --- |
| D1 | B19, F22 | 1N5822 Schottky, band at **B19** |
| R1 | W30, V27 | 470 Ω IR emitter series |
| R2 | I01, I06 | 10 kΩ encoder pull-up, mounted flat under the ESP32 |
| R3 | S02, V02 | 330 Ω NeoPixel data series |
| C2 | O22, P23 | 100 µF, 10 V or higher, **positive at O22** |

D1 blocks the ESP32 programming USB from feeding the motor supply. Disconnect the bank before connecting the programming cable. Copper connectivity is verified against revision D in software. Physical fit and operation still need a bench check.
