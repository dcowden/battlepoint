# BallPoint ATtiny1624 input carrier

Open **BallPoint_Input_Carrier.kicad_pro** in KiCad 9. The carrier is **30 × 26 mm** (1.18 × 1.02 in). The parts, pads, traces and ground pour are on the component side. The board uses 0.20 mm traces and has no vias, through-hole pads or mounting holes. The Gerber archive includes top copper, mask, silkscreen, paste stencil and the board outline.

![Top view of the carrier, with bare connector lands visible](board-top.png)

## Parts

| Ref | Part |
| --- | --- |
| U1 | Microchip ATtiny1624-SSU, SOIC-14, 1.27 mm lead pitch. Match its pin-1 dot to the board triangle. |
| R1, R2 | 3.3 kΩ I²C pull-ups, 1206 |
| R3 | 0 Ω 1206 link between the MCU ground and the main ground pour. Fit this on every carrier. |
| C1 | 100 nF 1206 ceramic, X7R, 10 V or higher |
| J1, J2 | JST BM04B-SRSS-TB, 4-pin SH 1.0 mm top entry |
| J3, J4 | JST BM03B-SRSS-TB, 3-pin SH 1.0 mm top entry |
| J5, J6 | JST BM05B-SRSS-TB, 5-pin SH 1.0 mm top entry |

The supplied passive dimensions, 0.133 × 0.071 in, are about 3.38 × 1.80 mm. The board uses extended 1206 lands. JST calls its 1.0 mm series **SH**. Use SH cable housings and check the crimp order. JST PH housings use 2.0 mm pitch. [JST SH drawing](https://www.jst.com/wp-content/uploads/2025/06/eSH.pdf) · [JST PH specifications](https://www.jst.com/products/crimp-style-connectors-wire-to-board-type/ph-connector/) · [ATtiny1624 pinout](https://onlinedocs.microchip.com/oxy/GUID-7056F141-DF07-46C5-A4B8-97EB46E9B945-en-US-12/GUID-FB911F82-41CD-40A2-82BE-947A57ED38FB.html)

## Cable pinout

The table uses **connector pin numbers**, viewed from the board's component side with the text upright. A dot marks pin 1.

| Header | Pin 1 is at | 1 | 2 | 3 | 4 | 5 |
| --- | --- | --- | --- | --- | --- | --- |
| J1 I²C | Right | GND | 3.3 V | SDA | SCL | |
| J2 UPDI | Right | NC | GND | Target VDD | UPDI | |
| J3 POT | Left | GND | VDD | Wiper | | |
| J4 TEAM | Right | Blue | Red | GND | | |
| J5 BCD TENS | Top | Common/GND | Bit 1 | Bit 2 | Bit 4 | Bit 8 |
| J6 BCD ONES | Right | Bit 4 | Bit 8 | Bit 1 | Bit 2 | Common/GND |

**J5 and J6 have different pin orders.** Match the bit labels on each wheel to the table. The wheel commons and the center-off toggle's common go to their cable's ground.

## Program and bench-test

Use the same PCB for either configuration. J3/J4 and J5 share PA4–PA6, so attach only the controls for the selected preset.

| BallPoint module | Nano menu | Attach |
| --- | --- | --- |
| Win score, ID 1, address 0x30 | `type 1`, `id 1`, `mode both`, `program` | The two BCD wheels on J5 and J6 |
| Speed and team, ID 2, address 0x31 | `type 6`, `id 2`, `mode both`, `program` | The pot on J3 and toggle on J4 |

With J1 and the controls unplugged, connect the Nano's 5 V to J2.3, GND to J2.2, and D6 through the existing 2 kΩ programming resistor to J2.4. Leave J2.1 open. Type `probe` first. The Nano should report ATtiny1624 signature `0x1E942A`. See the [Nano programmer instructions](../../nano_updi/README.md).

To bench-test through the Nano, keep its 5 V fixture isolated from the ESP32. Connect Nano A4 to J1.3 (SDA) and A5 to J1.4 (SCL), with common ground, then type `test 0x30` or `test 0x31`. With R1/R2 fitted, the carrier supplies the two pull-ups. If they are omitted, supply suitable pull-ups on the test fixture. With the ESP32, use 3.3 V on J1 and disconnect the 5 V programmer. On the shared I²C bus, fit R1/R2 where pull-ups are needed and account for any fitted on the receiver, other carrier or color sensor. In the receiver console, use `I2C` to check the address and `QQ` to watch live game settings.

KiCad ERC and PCB DRC, including schematic parity, passed. The board has not been assembled or tested in hardware.

