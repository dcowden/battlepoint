# Ballpoint tile link v1

The tile reports pressure-switch or magnetic occupancy to the nRF52840 tile reader. The reader discovers any valid Ballpoint tile it hears, keeps one current record per tile ID, and forwards updates over a one-way UART to the ESP32. The radio setup and receiver queue follow the direct nRF52840 link in [`xc_split_tracker`](https://github.com/dcowden/xc_split_tracker), local revision `679fc85`.

## Setup

Open `tile/` as the PlatformIO project for both nRF52840 boards and select an environment from [`tile/platformio.ini`](../tile/platformio.ini).

| Board | Tile transmitter | UART reader |
| --- | --- | --- |
| nice!nano | `tx_nano` | `rx_nano` |
| Seeed XIAO nRF52840 | `tx_xiao` | `rx_xiao` |

- Set `tile_number` in `[radio]` before each transmitter upload. Give the three tiles distinct IDs `1`, `2`, and `3`, corresponding to `CS-01`, `CS-02`, and `CS-03`. The firmware accepts IDs from 1 through 99.
- Each pressure switch is normally open and closes its team input to ground. For four pads, wire the two blue pads in parallel on the blue input and the two red pads in parallel on the red input. The firmware uses internal pull-ups and 20 ms debounce.
- Give each tile within radio range a unique ID. The reader accepts every valid Ballpoint ID from `CS-01` through `CS-99`.
- Wire the reader board's `Serial1` TX to ESP32 GPIO16 and connect ground. Use XIAO **D6/TX** or nice!nano **P0.06**. The ESP32 uses 3.3 V logic and reads `Serial2` at 115200 baud, 8N1. Its USB serial monitor at 115200 shows received state changes and local expiry.
- Build the nice!nano transmitter and XIAO reader from `ballpoint/` with `pio run -d tile -e tx_nano -e rx_xiao`. To upload an nRF52840 board, select its environment explicitly and add `-t upload`. Build the ESP32 core with `pio run -d core -e esp32dev`. Update the reader and ESP32 core firmware to receive the new `T` state.

| Transmitter connection | nice!nano | Seeed XIAO nRF52840 |
| --- | --- | --- |
| Blue pressure switch | P0.20 | D0 |
| Red pressure switch | P1.00 | D1 |
| Optional QMC5883P SDA | P0.22 | D4/SDA |
| Optional QMC5883P SCL | P0.24 | D5/SCL |
| Optional NeoPixel DIN | P0.17 | D2 |

At boot the tile checks for the magnetometer. A tile without one uses switch-only mode. With one attached, keep the player magnet away for the first second of calibration. Switch input takes precedence when either team switch is held. When both are released, the tile reports the magnetometer state if fitted, or empty otherwise. The switch indicator lights red, blue or purple for both teams, and goes dark when a switch-only tile is empty.

## Tile to reader over radio

The nRF52 radio uses 2480 MHz (`FREQUENCY=80`), Nordic proprietary 1 Mbps GFSK, a fixed 32-byte payload, and the tracker's hardware 16-bit CRC configuration. The Ballpoint address uses `BASE0=0x89ABCDEF` and prefix `0xB7`. BLE is disabled while the firmware owns the raw radio peripheral.

Each payload contains ASCII `BP1,team,tile,player,strength` followed by zero bytes to reach 32 bytes. For example, `BP1,R,CS-07,PT-UNK,1320`. The tile reports `R` for red, `B` for blue, `T` for both teams, `N` for empty, and `U` for unavailable during calibration or a sustained sensor failure. Switch, empty and unavailable reports have strength zero. For magnet reports, the sign of the filtered Z axis selects the team and strength is the filtered magnetic deviation rounded and capped at 9999.

The player field accepts one to eight uppercase letters, digits or hyphens. This version sends `PT-UNK` because it uses magnet sensing without the legacy BLE player scan. Actual signal strength replaces the legacy advertiser's hard-coded `2000`.

The tile sends on startup and on state changes. A change gets a second transmission after a randomized delay of roughly 35–100 ms. Otherwise the tile reports every 2–2.5 seconds, with jitter to reduce collisions between tiles. The reader marks a tile unavailable after 7.5 seconds without a valid report. An interrupt copies valid frames into a bounded queue so parsing and UART writes run in the main loop.

## Reader to ESP32 over UART

```text
BP1,R,CS-07,PT-UNK,1320,-72
BP1,T,CS-07,PT-UNK,0,-72
BP1,N,CS-07,PT-UNK,0,-70
BP1,U,CS-07,PT-UNK,0,0
```

Each line is the radio fields plus signed RSSI in dBm, terminated by LF. The ESP32 also accepts CRLF. RSSI `0` indicates no measurement, including an unavailable record synthesized after expiry. The radio's CRC covers the radio hop. UART v1 uses line boundaries, field validation and refresh for recovery.

The reader sends the first report it hears from each tile and refreshes discovered tiles every five seconds. It also sends each tile state or player change and radio expiry as they happen. Signal-only changes are picked up on the next refresh. The ESP32 discards malformed or overlong lines and marks each tile unavailable after 12 seconds without its report.

## Bench check

1. Start two tiles with different IDs. Apply the red and blue magnets and move them away, or press and release the team switches. Check that both IDs appear in the ESP32 log, with the expected team and release.
2. Power off one tile while occupied. Look for `U` within approximately 7.5 seconds of its last radio report and verify that the other tile continues reporting. Disconnect the reader UART while occupied and verify that the ESP32 logs `U` after about 12 seconds.
3. Restore the connections and reset either the reader or the ESP32 while the tile is occupied. Verify that delivery recovers on the next state update or refresh.
4. Boot a tile with only pressure switches connected. Verify idle `N`, blue `B`, red `R`, and both `T`. On a four-pad tile, press either pad in each team pair and verify the same team appears. On a tile with both types of input, hold a switch over an opposite-team magnet, then release the switch and check the transition back to the magnetic team.

The host-side protocol tests are in [`tests/tile_protocol_test.cpp`](../tests/tile_protocol_test.cpp). A C++11 or newer compiler can build them with `c++ -std=c++11 -Icommon tests/tile_protocol_test.cpp -o tile_protocol_test` from `ballpoint/`.
