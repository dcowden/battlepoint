# ATtiny1624 Qwiic breakout

Open **ATtiny1624_Qwiic_Breakout.kicad_pro** in KiCad 9. This is a **36 × 36 mm**, single-sided carrier for soldering wires directly to an ATtiny1624. All copper and parts are on the top. The outline has no holes or vias.

![Top view with the Qwiic connector lands visible](board-top.png)

## Wire pads

Each row gives one signal a **2.54 × 2.70 mm** solder pad and two matching pads on the power rails. In the top view, the left bank reads **GND · VCC · signal** from left to right. The right bank reads **signal · VCC · GND**. VCC is the shared **3.3 V** rail when Qwiic is connected.

| Row from top | Left signal | Right signal |
| --- | --- | --- |
| 1 | PA4 | PA3 |
| 2 | PA5 | PA2 |
| 3 | PA6 | PA1 |
| 4 | PA7 | PA0 / UPDI |
| 5 | PB3 | PB0 / SCL |
| 6 | PB2 | PB1 / SDA |

J1 is the same top-entry **JST SH BM04B-SRSS-TB** used on the connector carrier, at 1.0 mm pitch. Its Qwiic pin order is **1 GND, 2 3.3 V, 3 SDA, 4 SCL**. Looking at the top view, pin 1 is on the **right**, marked by the dot. The SDA and SCL solder pads share the bus with J1. Reserve PA0 for UPDI programming. [SparkFun Qwiic pinout](https://www.sparkfun.com/qwiic)

## Assembly

| Ref | Part |
| --- | --- |
| U1 | ATtiny1624-SSU, 14-pin SOIC, 1.27 mm pitch |
| R1, R2 | 3.3 kΩ, 1206, I²C pull-ups |
| R3 | 0 Ω, 1206, required link from MCU ground to the ground rails |
| C1 | 100 nF ceramic, 1206 |
| J1 | JST SH BM04B-SRSS-TB, 4-pin, top entry |

The VCC and GND pads beside UPDI provide the programmer's other two connections. With the existing 5 V Nano fixture, disconnect Qwiic before applying Nano power. On a shared 3.3 V bus, account for the pull-ups on the other boards when deciding whether to fit R1 and R2. If PB0 and PB1 are repurposed as GPIO, leave J1 disconnected and omit R1 and R2 as needed. [Existing Nano programmer instructions](../../nano_updi/README.md)

## Laser ablation

Use [laser-ablate-top.svg](laser-ablate-top.svg) at **36 × 36 mm**, in top view, without mirroring. **Fill the black area to remove resist.** Clear shapes protect the copper. The SVG contains a filled compound path with cutouts, so check that the cutouts remain clear in the laser preview before running it. The outer square bounds the ablation artwork. The board outline is also in the Gerbers.

- Signal traces are **0.50 mm**. The main power and ground rails are **0.80 mm**.
- Minimum verified copper clearance is **0.40 mm**. The Qwiic connector dictates it with 0.60 mm lands on 1.00 mm pitch. The large solder pads have **0.80 mm or more** between neighboring lands.
- Use the Qwiic land gap as the process check on a scrap of the same copper-clad before making the full board. On a bare-copper build, inspect the connector and SOIC gaps for bridges before power-up.

The pad banks borrow the adjacent signal, voltage and ground contacts from [Keyestudio's sensor shield](https://docs.keyestudio.com/_/downloads/KS5035/en/latest/pdf/#page=5). The separated solder pads make it possible to terminate wires directly. The laser export follows the paint-resist process described in this [laser-ablation example](https://hackaday.com/2017/08/22/laser-etching-pcbs/).

KiCad ERC and PCB DRC with schematic parity passed with zero violations and zero unrouted connections. The board has not been etched or assembled.

