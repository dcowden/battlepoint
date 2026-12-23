# BallPoint receiver on stripboard

Use the pictured **YUNGUI B0HB3F7N7W** pattern. The finished layout uses **25 columns × 28 rows** of the 2.54 mm grid, approximately **63.5 × 71.1 mm** with half-pitch edge margins. It takes **one copper cut, 24 insulated links, and two wires to the USB-C breakout**. The link count is the minimum for these component positions and rail assignments. The module antenna and USB-C receptacle project over opposite edges. [Board listing](https://www.amazon.com/dp/B0HB3F7N7W) · [Espressif antenna placement](https://docs.espressif.com/projects/esp-hardware-design-guidelines/en/latest/esp32/pcb-layout-design.html)

[Build drawings and 1:1 templates](BallPoint_Stripboard.pdf) · [Jumper checklist](jumpers.csv) · [Complete pin and hole table](pins.csv) · [Revision D schematic for reference](../rev_d/BallPoint_Receiver.kicad_sch)

Pages 2 and 3 show the power, ground, and signal wires with the same W01–W24 identifiers as the checklist. The power page also shows both USB-C wires. The [classic Veroboard build](veroboard/README.md) uses continuous strips, with 37 cuts and 16 jumpers.

## Preparing the board

1. Rotate the stock so the long rails run **top to bottom** and the groups of five run **left to right**. Keep five consecutive long rails with four five-hole groups between them. Use 28 consecutive holes along the rails in the regular 2.54 mm grid. The stock's outer 5.08 mm rows are outside the layout. Before cutting the substrate, use a meter to confirm that each rail is continuous, that every five-hole group is isolated from its neighboring rails, and that the short groups are horizontal.
2. Label the rails **A, G, M, S, Y** on the component side, from left to right. Label row **01** next to the ESP32 antenna edge. Rail A and S are ground, G and Y are 3.3 V, and M is 5 V.
3. Flip the board left to right and keep row 01 at the top. Make the only copper cut **between V18 and W18**. Use a narrow blade or a small burr between the holes so W18 remains solderable. This isolates HW-627 EEP from the harness ground. With the sockets empty, check that V18 is isolated from W18 and that W18 still connects to X18.
4. Fit the insulated links from the CSV before soldering the sockets. Keep links flat where they pass under modules. Use insulated wire sized for the motor current on the USB pigtails and links for HW-627 VCC and ground. Keep the encoder and color-sensor leads away from the motor leads.
5. Dry-fit both modules on the actual-size template. Mount the ESP32 with its antenna extending past row 01 and its programming USB pointing toward the lower edge. Its sockets are **B01–B19** and **L01–L19**. Mount the HW-627 with **IN1 at P13 and ULT at V13**. Keep its two rows 15.24 mm apart. The ESP32 rows are 25.40 mm apart.

The five-hole groups put opposing ESP32 pins on separate copper. On a continuous-strip board with this socket orientation, those opposing pins would need a break on each of the nineteen rows. The built-in long rails also let J6 share ground and J7 share ground without separate links. These placement choices follow the practice of reserving supply rails, sharing compatible tracks, and checking cuts before installing parts. [Electronics Club](https://electronicsclub.info/stripboard.htm) · [Everyday Practical Electronics](https://www.worldradiohistory.com/UK/Everyday-Electronics/1990s/Everyday-Practical-Electronics-1991-09.pdf#page=25)

## Harnesses

The table uses **connector pin order**, with pin 1 shown as a filled square in the component-side drawing. Use the marked pin-1 end of each keyed header to orient its mating plug. Genuine JST-XH pitch is 2.50 mm. Dry-fit each shroud on the 2.54 mm grid, especially the seven-pin connector. If a header binds, use a short 2.50 mm XH pigtail terminated in a 2.54 mm carrier header at the shown positions. [JST XH dimensions](https://www.jst.com/products/crimp-style-connectors-wire-to-board-type/xh-connector/)

| Connector | Pin 1 hole | Pin order 1 onward | Direction on the component side |
| --- | --- | --- | --- |
| J5 motor and optointerrupter | X20 | IR emitter anode, IR receiver output, ground, OUT1, OUT2 | Bottom to top |
| J6 local switch | B22 | Switch, ground | Right to left |
| J7 NeoPixel | R10 | **DIN, ground, 5 V** | Left to right |
| J8 TCS34725 | X08 | **LED, INT, SDA, SCL, 3V3, GND, VIN** | Bottom to top |
| J9 speed pot | F26 | **Ground, 3.3 V, wiper** | Left to right |

Repin the NeoPixel and pot harnesses to match the table. J5 and the TCS34725 keep their existing pin order. J8 INT and the breakout's 3V3 terminal are isolated. Feed the sensor's VIN with 3.3 V, as on the bench. Use the existing I²C pull-ups on the breakout, or add 4.7 kΩ pull-ups to 3.3 V at the sensor end if absent.

## Power and discrete parts

| Part | Location | Value or orientation |
| --- | --- | --- |
| J10 USB-C breakout | **V to Q15**, **G to S15** | Mount face up, mouth over the lower edge. Use the two insulated pigtails. Leave data pins open. |
| D1 | J21 and O21 | 1N5822, with its **band at J21** |
| R1 | Y24 and T20 | 470 Ω IR emitter series |
| R2 | G09 and E06 | 10 kΩ encoder pull-up. Mount flat under the ESP32 socket. |
| R3 | P07 and P10 | 330 Ω NeoPixel data series |
| C2 | Q21 and S21 | 100 µF, 10 V or higher. **Positive to Q21**. Ease the leads to the wider hole spacing. |

Support and insulate the tiny USB-C board separately so cable insertion force stays off the pigtails. Use the USB-A output on the 5 V power bank. D1 isolates the motor and NeoPixel supply from the ESP32's programming USB. Unplug the bank when programming.

Check 5 V, GND, and 3.3 V for shorts before fitting the modules. Apply bank power and confirm 5 V at HW-627 VCC and at J7 pin 3. Then fit the ESP32 and verify 3.3 V at J9 pin 2 and J8 pin 7 before connecting their cables. The copper and link connectivity has been checked against the carrier pin assignments in software. The physical board and motor startup are still to be tested.
