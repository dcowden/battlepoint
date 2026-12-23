# Nano UPDI programmer

This PlatformIO project turns a classic, 16 MHz ATmega328P Arduino Nano into a stand-alone ATtiny1624 programmer. The menu, target firmware, and EEPROM presets live on the Nano. It needs a serial terminal and uses D6 for the target UPDI connection. The UPDI transport comes from [jtag2updi revision 07be876](https://github.com/ElTangas/jtag2updi/tree/07be876105e0b9cfedf2723b0ac88780bcae50d8).

## Load the Nano

Open this folder in VS Code with PlatformIO. With the DIP socket empty, select `nano_old_bootloader` and use **Upload**. Use `nano` for a Nano with the newer bootloader. Both environments build the same programmer image. If you fitted a 10 µF reset capacitor for the earlier programmer firmware, disconnect it before uploading.

From a terminal in this folder, use the Nano's actual COM port.

```powershell
pio device list
pio run -e nano_old_bootloader -t upload --upload-port COM9
```

## Breadboard socket

![Top-down Nano and ATtiny1624 breadboard wiring](breadboard.png)

| From | To |
| --- | --- |
| Nano **5V** | Positive rail and ATtiny1624 **pin 1 (VDD)** |
| Nano **GND** | Ground rail and ATtiny1624 **pin 14 (GND)** |
| Nano **D6** | **2 kΩ** in series to ATtiny1624 **pin 10 (PA0 / UPDI)** |
| ATtiny1624 pin 1 | **100 nF ceramic** to pin 14, close to the socket |

Match pin 1 on the carrier to pin 1 of the socket. The Nano's USB supplies this 5 V bench fixture. Use it for the bare carrier, with no panel or ESP32 attached. Turn off USB power before inserting or removing the carrier. If your breadboard has split rails, keep each pair of rail connections on the same section or bridge the split. [Nano pinout](https://docs.arduino.cc/static/11f0c2880b9a2f2add7890e0de0ff192/A000005-full-pinout.pdf) · [ATtiny1624 pinout](https://onlinedocs.microchip.com/oxy/GUID-7056F141-DF07-46C5-A4B8-97EB46E9B945-en-US-12/GUID-FB911F82-41CD-40A2-82BE-947A57ED38FB.html)

The diagram shows the earlier programmer wiring. Use the 2 kΩ resistor listed above. The reset capacitor can be left out when using the menu. Opening the terminal may reset the Nano and display the startup menu.

## Use the serial menu

Insert the carrier with USB power off. After reconnecting USB, open COM9 at **115200 baud, 8N1**, with Enter sending CR, LF, or CRLF. The Nano accepts all three.

```powershell
pio device monitor --port COM9 --baud 115200 --eol CRLF
```

Press Enter or type `help` to display the menu. For example, to provision the single-chip panel as module 1:

```text
probe
type 3
id 1
mode both
show
program
```

`probe` reads the target signature. The correct result is **`0x1E942A`**. `program` checks that signature again, then verifies each written page. Stop if the signature differs from the ATtiny1624. Full programming erases the target flash and writes a new profile. Use `mode eeprom` to change the profile or ID when the matching firmware is already installed.

IDs 1–8 derive addresses `0x30`–`0x37` for the existing BallPoint receiver. For an alternate bus layout, set the ID first, then use `addr 0xNN` to override the address. `0x29` is reserved for the color sensor. The Nano's menu selections reset when it power-cycles. The written profile stays in the ATtiny's EEPROM.

The build embeds one ATtiny1624 input-module image and the JSON profiles from [the ATtiny1624 profile folder](../input_module/profiles/attiny1624). Rebuild and upload the Nano to distribute a firmware change or a new preset.

### Pot and team toggle

Select `type 6` for `pot_team`. The pot reports `c1` from 0 through 1024. The center-off toggle reports `c2` as −1 (red), 0 (neutral), or +1 (blue).

![ATtiny1624 pot and center-off team toggle wiring](pot-team-wiring.png)

## Test a programmed module

Use the Nano's 5 V socket fixture. With USB power off, connect **Nano A4 to socket pin 8 (SDA)** and **Nano A5 to socket pin 9 (SCL)**. Connect a **3.3 kΩ or 4.7 kΩ** resistor from each data line to the fixture's **5 V** rail. Both chips share the fixture ground. Keep the ESP32 and its 3.3 V bus disconnected during this 5 V test. The D6-to-UPDI connection can stay in place.

Two wheels on a BCD-only module use [direct wiring for `bcd_pair` (type 1)](bcd-bench-wiring.png). A module with a pot, team switch, and two wheels uses [diode-isolated wiring for `single_panel` (type 3)](bcd-scanned-wiring.png). Match the diagram to the preset already in the ATtiny's EEPROM.

Open the Nano's serial menu and enter `test`. It uses the address shown by `show`. You can also enter `test 0x31` to read module ID 2 at its default address. The Nano prints the first report, then prints again when inputs change. `stop` returns to idle. Test mode only reads the target over I²C. Updating the Nano to add this mode does not require reprogramming the ATtiny.

```text
> test 0x31
Testing I2C 0x31 | type stop to exit
ID 2 c1=0
ID 2 c1=10
ID 2 c1=11
```

For a direct BCD module, turn the tens wheel while the ones wheel is at zero and look for `0, 10, …, 90`. Then turn the ones wheel with tens at zero and look for `0, 1, …, 9`. The BCD value is `c1` on the direct preset and `c3` on the single-panel preset. `unavailable` means the module reported an invalid input reading. A `No I2C reply` message points to the module address, wiring, or power. A sustained invalid digit with good I²C communication points to the wheel wiring.

## Single-chip panel pin budget

The SOIC-14 ATtiny1624 has 12 signal pins. I²C occupies PB1 and PB0. UPDI occupies PA0. The pot uses one ADC pin and the center-off team toggle uses two GPIOs, leaving **six GPIOs for the win score**.

| Score selector | GPIO | Result |
| --- | ---: | --- |
| Six-position DIP switch | 6 | 64 settings. Binary `0–63`, or `1–64` if the firmware adds one. |
| Two BCD wheels, direct | 8 | Decimal `00–99`. Two pins over budget. |
| Two BCD wheels, diode-isolated scan | 6 | Decimal `00–99`. Four shared read lines, one select line per wheel, and eight Schottky diodes. |
| Two BCD wheels through a 74HC165 | 3 | Decimal `00–99`. Parallel load, clock, and serial data use three GPIOs. |

For the diode scan, the wheels need separate dry-contact commons. Use pulled-up sense inputs, one diode per bit contact with its cathode stripe toward the wheel, and select one wheel by driving its common low. Leave the other common high-impedance. This gives each asserted contact a path to ground and prevents an unselected wheel from linking sense lines. Verify each wheel's contact pattern with a continuity meter before wiring. [Diode matrix scanning](https://docs.qmk.fm/how_a_matrix_works) · [74HC165 data sheet](https://www.ti.com/product/SN74HC165)
