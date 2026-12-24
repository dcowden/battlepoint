# BallPoint narrow breadboard build

[1:1 diagram for the three-rail build](BallPoint_Three_Rail_Wiring.pdf) prints at actual size on US Letter. Check the one-inch square and align the ESP32 to I30 and A30 on the upper board. The diagram shows the optional DFPlayer Mini and three-pin stereo jack header. The HW-627 stays at the bottom of the lower breadboard, with its inputs on the left.

On the three-rail build, J6 occupies T:C10 through T:C04 in sensor pin order: LED, INT (leave open), SDA, SCL, 3.3 V, GND, 3.3 V. J12 uses T:C03 for EN and T:C02 for GND.

On the three-rail build, D1 replaces the wire from B:L+05 to B:J26 in the J8 stack-light supply. Put the striped end at B:J26, toward the NeoPixels.

[All-wire diagram, detail views, and checklist](BallPoint_Narrow.pdf) · [Jumper checklist CSV](jumpers.csv)

Stack the two 30-row breadboards **end to end** with both numbered row 30 ends pointing toward the ESP32 USB jack. **T** identifies the top board and **B** the bottom board. For example, **B:F29** is bottom board, column F, printed row 29. A rail position such as **TL+25** means top board, left positive rail, 25th rail hole counted from the top of that board.

| Side | Positive rail | Ground rail |
| --- | --- | --- |
| Left | TL+ and BL+ carry 3.3 V from the ESP32 | TL− and BL− |
| Right | TR+ and BR+ carry 5 V from the external bank | TR− and BR− |

**W01–W04** bridge the four corresponding rails at the seam. **W05** ties the left and right grounds together near the driver. Meter each rail segment end to end before wiring. If a rail is split, bridge that rail's own gap. The left and right positive rails stay separate.

The bank's USB-C breakout connects **V to BR+25** and **G to BR−25**. Power the ESP32 through its own USB jack. Its 3V3 pin feeds the left rail, and its header marked 5V stays open. The right positive rail powers the HW-627 and NeoPixel.

## Placement and wires

- Put the ESP32 at **T:J30–J12** and **T:B30–B12**, USB up. Install W07 and W19–W25 before seating the board. Use flat insulated jumpers, with the long runs in the trench and no wire pinched beneath a header. The all-wire drawing shows their paths through the module outline.
- Put the HW-627 at **B:G07–G02** and **B:C07–C02**, LED end up. The top ends are **EEP** and **IN4**. The bottom ends are **ULT** and **IN1**. Move laterally within the same rows if needed for the module spacing. Leave the orange PWM wire on the right side, apart from the encoder and pot wires. [HW-627 module pinout](https://olerast.com/en/tools/pinout/drv8833-module)
- Connect the two motor leads directly to **B:J06** and **B:J05**. Those five-hole groups already carry OUT1 and OUT2, respectively. Keep the motor and bank power leads short near this end.

| Connector | Holes, top to bottom | Pins, top to bottom |
| --- | --- | --- |
| Color sensor | T:J10–J04 | LED, INT, SDA, SCL, 3V3, GND, VIN |
| Local switch | T:A10–A09 | GPIO27, GND |
| Speed pot | B:J30–J28 | 3.3 V, wiper, GND |
| Optointerrupter | B:H25–H23 | TX, RX, common/GND |
| NeoPixel | B:A28–A26 | 5 V, DIN, GND |
| Motor | B:J06–J05 | OUT1, OUT2 |

The color sensor's **INT** and **3V3** remain open. Its **VIN** gets 3.3 V. If its breakout lacks I²C pull-ups, use 4.7 kΩ from SDA to 3.3 V and from SCL to 3.3 V. Wire numbers in the drawing match the exact hole pairs in the checklist.

| Part | Value | Holes |
| --- | --- | --- |
| R1, optical emitter series | 470 Ω | BL+05 to B:I25 |
| R2, encoder pull-up | 10 kΩ | BL+06 to B:I24 |
| R3, NeoPixel series | 330 Ω | B:E30 to B:B27 |
| C2, motor bulk capacitor | 100 µF, 10 V or higher | Positive B:A04, negative B:B05 |

Before powering up, meter continuity between all four ground segments and confirm the 3.3 V and 5 V rails are isolated. The ESP32 alone should put 3.3 V on the left rail. The bank alone should put 5 V on the right rail. The **26 jumpers** and circuit connections were verified in software against the side-by-side layout and the bench firmware. The physical assembly has not been tested.
