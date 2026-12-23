# Compact ATtiny1624 Qwiic breakout

Each carrier is **35.2 × 24.2 mm**. Four fit on a **2.88 × 2 in** blank, with **0.80 mm** gaps. The centered panel has side margins of **0.976 mm** and top/bottom margins of **0.80 mm**.

![Top of the compact ATtiny1624 carrier](board-top.png)

The compact version retains the original pinout, Qwiic header, two 3.3 kΩ pull-ups, 100 nF bypass and required 0 Ω ground link. Each of the twelve signal rows has separate Signal, 3.3 V and GND pads. The wire pads are **2.54 × 1.85 mm**. All copper and parts are on the top, with no drilled holes. Minimum trace width is **0.50 mm** and minimum copper gap is **0.40 mm**.

- [KiCad project](ATtiny1624_Qwiic_Compact.kicad_pro)
- [Single-board Gerbers](ATtiny1624_Qwiic_Compact_Gerbers.zip)
- [Four-board LightBurn job with masks and paste stencil](ATtiny1624_Qwiic_4up.lbrn2)
- [Pinout and programming notes](../gpio_breakout_pcb/README.md#wire-pads)
- [Laser pass sequence and Python generator](../../../../control_squares/kicad/LIGHTBURN.md)

The KiCad schematic and PCB checks passed with zero violations or unrouted connections. The panel was opened and checked in LightBurn. The layout has not been etched or assembled.

## Programming contacts

With J1 at the bottom, the fourth row down on the right provides three UPDI programming contacts. The three pad centers are spaced 3.50 mm apart, left to right.

| Board pad | Existing Nano programmer |
| --- | --- |
| Inner · UPDI / PA0 | D6 through the existing 2 kΩ series resistor |
| Middle · VDD | 5 V with the Qwiic cable unplugged and the Nano supplying the target |
| Outer · GND | GND |

Leave the row exposed and use a 3.50 mm pitch three-pogo fixture for repeated programming. For a plug, solder a short three-wire pigtail to the same pads and put the connector at the other end. The board can keep its existing footprint and one-sided assembly. [Nano programmer wiring and commands](../../nano_updi/README.md#breadboard-socket)

