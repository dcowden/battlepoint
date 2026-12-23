# BallPoint breadboard build

[Top-down drawing and numbered wire maps](BallPoint_Breadboard.pdf) · [Jumper checklist CSV](jumpers.csv)

For an enclosure one breadboard wide, use the [narrow end-to-end layout](narrow/README.md).

Use the two 30-row boards side by side, with the ESP32 above the HW-627 on the left and the connectors on the right. The drawing follows the photo with row 30 at the top and row 1 at the bottom. Left and right terminal holes have prefixes `L:` and `R:`. For example, `R:E19` is right board, column E, printed row 19. Rail holes are counted **from the top**, separately from the terminal rows. `M+25` is the last hole on the center-left positive rail.

| Pair, left to right | Positive rail | Ground rail |
| --- | --- | --- |
| Outer left | L+ at 3.3 V | L− |
| Center left, beside the HW-627 | M+ at 5 V from the power bank | M− |
| Center right, beside the logic connectors | S+ at 3.3 V from the ESP32 | S− |
| Outer right | R+ at 3.3 V | R− |

Bridge the ground rails and join the three 3.3 V rails using W01–W05. Meter each rail from end to end first. If a rail is split, bridge its own gap using free holes on both sides. Keep **M+ separate from L+, S+, and R+**. Power the ESP32 from its own USB jack. For the separate 5 V input, land the breakout **V at M+25** and **G at M−25**. The 5 V rail feeds HW-627 VCC and the NeoPixel. The ESP32 header marked **5V** is left open. Use short, snug wires for the power-bank feed, driver power, and motor outputs.

## Parts and connector positions

- **ESP32:** USB up, BOOT toward the left. Place the rows at **L:J30–J12** and **L:B30–B12**, with space for the jumpers in I and A. Fit the three low-profile links at **L:I17**, **L:I14**, and **L:I13** before inserting the ESP32. Those are on the same five-hole strips as GPIO21, GPIO22, and GPIO23.
- **HW-627:** LED end up. Place the headers at **L:G07–G02** and **L:C07–C02**. Check the underside labels against **EEP / IN4** at row 7 and **ULT / IN1** at row 2. The left-side motor outputs are **OUT1 at row 6** and **OUT2 at row 5**. The right side has **GND at row 5**, **VCC at row 4**, **IN2 at row 3**, and **IN1 at row 2**. If a module uses a different lateral offset, keep these printed row numbers and use free holes on the same side of the trench. [HW-627 pinout](https://olerast.com/en/tools/pinout/drv8833-module)

The field leads run down each connector from the first hole listed. Use existing plug tails, or jumper leads from the screw terminal if its pitch differs from the breadboard.

| Connector | Holes, top to bottom | Lead order, top to bottom |
| --- | --- | --- |
| TCS34725 | R:A21–A15 | LED, INT, SDA, SCL, 3V3, GND, VIN |
| NeoPixel | R:A13–A11 | 5 V, DIN, GND |
| Local switch | R:J22–J21 | GPIO27, GND |
| Speed pot | R:J17–J15 | 3.3 V, wiper, GND |
| Optointerrupter | R:H10–H08 | TX, RX, common/GND |
| Motor | R:A06–A05 | OUT1, OUT2 |

The TCS34725's **INT** and **3V3** positions stay isolated. **VIN** gets 3.3 V. If the breakout lacks I²C pull-ups, add 4.7 kΩ from SDA to 3.3 V and another from SCL to 3.3 V. The NeoPixel uses the direct GPIO23 signal through R3. Its data input is DIN.

| Part | Value | Holes |
| --- | --- | --- |
| R1, IR emitter series | 470 Ω | S+17 to R:I10 |
| R2, GPIO35 pull-up | 10 kΩ | S+18 to R:I09 |
| R3, NeoPixel series | 330 Ω | R:E14 to R:B12 |
| C2, motor bulk capacitor | 100 µF, 10 V or higher | Positive L:A04, negative L:B05 |

## Check before connecting the conveyor

With power off, check that all four ground rails are common and that motor 5 V is isolated from the three 3.3 V rails. With only the ESP32 USB connected, check for 3.3 V on L+, S+, and R+. Then power the bank input and check for 5 V on M+ and the driver's VCC row. If a rail or driver terminal sags when the motor starts, check the supply and the breadboard contacts on the motor power path.

The terminal-row, rail, and jumper connectivity was checked in software against the bench firmware pin assignments. Physical fit and current delivery still need a bench check.
