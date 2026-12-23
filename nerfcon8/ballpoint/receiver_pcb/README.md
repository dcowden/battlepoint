# BallPoint receiver carrier, revision B

The latest layout is [revision D](rev_d/README.md). It uses the tiny Teansic USB-C breakout and connects the 5 V NeoPixel directly to GPIO23 through a 330 Ω resistor. [Revision C](rev_c/README.md) uses an Adafruit USB-C breakout.

The [alternating-rail build](stripboard/README.md) implements the revision D circuit with one cut and 24 jumpers. The [classic Veroboard build](stripboard/veroboard/README.md) uses continuous strips, 37 cuts, and 16 jumpers.

The [paired breadboard build](breadboard/README.md) follows the existing bench layout, with outer 3.3 V rail pairs and separate center 5 V and 3.3 V rail pairs.

Open [BallPoint_Receiver.kicad_pro](BallPoint_Receiver.kicad_pro) in KiCad 9. The carrier uses the 38-pin ESP32 board and HW-627 motor-driver module from the breadboard. The ESP32 mounts with the antenna above the notch and its programming USB facing inward. The HW-627 mounts with its **input row on J3, output row on J4, and IN1 across from ULT**. The footprint uses 25.40 mm ESP32 and 15.24 mm HW-627 row spacing, with 2.54 mm pitch within each socket. Dry-fit the modules to a 100% assembly print before drilling. [ESP32 DevKitC pinout and dimensions](https://docs.espressif.com/projects/esp-idf/en/v4.4-rc1/esp32/hw-reference/esp32/get-started-devkitc.html) · [HW-627 pin sequence](https://olerast.com/en/tools/pinout/drv8833-module)

## Harness

The carrier has shrouded vertical JST-XH board headers with female crimp housings on the harness. Genuine XH pitch is **2.50 mm**. Connector pin 1 is the square pad. Verify each harness conductor against the table before applying power. [JST XH dimensions](https://www.jst.com/products/crimp-style-connectors-wire-to-board-type/xh-connector/)

| Header | Pin order, starting at pin 1 |
| --- | --- |
| **J5** motor and optical encoder | IR emitter anode through 470 Ω, encoder output to GPIO35 with 10 kΩ pull-up, encoder common ground, HW-627 OUT1, HW-627 OUT2 |
| **J6** normally open switch | GPIO27, ground |
| **J7** NeoPixel | 5 V, data from GPIO23 through the AHCT buffer and 330 Ω, ground |
| **J8** TCS34725 | LED on GPIO26, INT open, SDA on GPIO21, SCL on GPIO22, breakout 3V3 open, ground, VIN supplied with 3.3 V |
| **J9** speed pot | 3.3 V, wiper on GPIO34, ground |

Use the working breadboard's pull-ups on the TCS34725 breakout. If that breakout has no I²C pull-ups, add 4.7 kΩ from SDA and SCL to 3.3 V at the sensor end. The motor uses bridge A with GPIO25 on IN1 and ground on IN2. The unused fault and sleep headers are open just as on the bench. U1 is a DIP-14 SN74AHCT125N. C1 is a 100 nF ceramic bypass and C2 is a 100 µF, 10 V or higher electrolytic. [AHCT125 datasheet](https://www.ti.com/product/SN74AHCT125/part-details/SN74AHCT125N) · [Bench wiring](../docs/conveyor-bench.md#Wiring)

## USB-C power

J10 mates with the **Adafruit 4090 downstream USB-C breakout** on a 2.54 mm 1×8 header. Install it with the USB-C receptacle protruding from the board edge and its CC2 end toward J10 pin 1. Only pad 7 (`VBUS`) and pad 8 (`GND`) are wired. The breakout has the USB-C sink resistors. The regulated 5 V power bank supplies the motor and logic, and handles its own charging. Verify the bank and cable hold 5 V during motor startup. [Adafruit 4090](https://www.adafruit.com/product/4090) · [Breakout pin order](https://media.digikey.com/pdf/Data%20Sheets/Adafruit%20PDFs/4090_Web.pdf#page=1)

Install **JP1** for normal operation from the power bank. Remove JP1 before connecting the ESP32's USB port to a computer. With JP1 removed, the programming cable can power the ESP32 without feeding the motor rail. Keep the motor supply disconnected when programming at the bench. [ESP32 power options](https://docs.espressif.com/projects/esp-idf/en/v4.4-rc1/esp32/hw-reference/esp32/get-started-devkitc.html#power-supply-options)

## Etch and assembly files

The **75.5 × 101.0 mm** (2.97 × 3.98 in) outline includes an antenna notch. Most routing is on the top copper. The bottom has the ground plane and short crossings. Signal tracks are at least 0.80 mm, motor and main supply tracks are 1.50 mm, and copper clearance is at least 0.50 mm. All connections are routed in copper.

- **Toner transfer:** Print [top](Toner_Top_100pct.pdf) and [bottom](Toner_Bottom_100pct.pdf) at **actual size**. Black is retained copper. The artwork is already oriented for toner against the respective copper faces. Align both prints using two widely separated header drill marks present on both layers, such as J1 pin 1 and J10 pin 8.
- **Laser paint removal:** Use the [top](Laser_Top_Remove_Black.svg) and [bottom](Laser_Bottom_Remove_Black.svg) masks viewed from their respective copper faces. Black is the paint to remove. Rasterize the complete SVG so the white copper shapes cut out the black field. Check the physical scale and run a scrap test at 0.50 mm isolation before etching.
- **Assembly:** The [1:1 assembly drawing](Assembly_100pct.pdf) shows the component side. Use the ESP32 and HW-627 socket spacing as scale checks.
- **Unplated vias:** [via-stitching.csv](via-stitching.csv) lists the ten 0.80 mm vias on 2.10 mm lands. Coordinates are relative to the top-left corner, viewed from the component side. Solder a short tinned wire through each via on both faces. On an unplated board, through-hole pins with copper on the component side need a top-side solder joint or a plated eyelet as well. Use sockets with enough standoff to reach their top pads.

KiCad reports zero unconnected items, zero PCB design-rule violations, zero schematic-to-board mismatches, and zero schematic ERC violations. Physical fit and operation are still to be verified. Before applying power to a home-etched board, check the via stitches and confirm isolation between 5 V and ground.
