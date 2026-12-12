# Ballpoint tile link v1

The tile reports magnetic occupancy to the nRF52840 tile reader. The reader keeps one current record per configured tile and forwards updates over a one-way UART to the ESP32. The radio setup and receiver queue follow the direct nRF52840 link in [`xc_split_tracker`](https://github.com/dcowden/xc_split_tracker), local revision `679fc85`.

## Setup

- In [`tile/platformio.ini`](../tile/platformio.ini), set `BALLPOINT_TILE_NUMBER` to a unique number for each tile, from 1 through 99. `1` is `CS-01`. Flash the tile with the magnetometer clear for its first second of calibration. The sketch uses the legacy Arduino pin numbers 4 for the NeoPixel and 22/24 for SDA/SCL. Verify the board's pin mapping before uploading.
- In [`tile_reader_config.h`](../tile_reader/src/tile_reader_config.h), set `kWatchedTiles` to the IDs for this station. The initial allowlist is `{1}`. An invalid or duplicate ID prevents the reader from starting.
- Wire the reader board's `Serial1` TX to ESP32 GPIO16 and connect ground. Use 3.3 V logic. The ESP32 uses `Serial2` at 115200 baud, 8N1. Its USB serial monitor at 115200 shows received state changes and local expiry. The reader's USB serial is separate from the board-to-board link.
- Build each target from `ballpoint/` with `pio run -d tile`, `pio run -d tile_reader`, and `pio run -d core`. The existing nRF52840 Feather board definition and ESP32 Dev Module definition remain the build targets. Set the PlatformIO board definition and match the physical pin mapping if you use a different board.

## Tile to reader over radio

The nRF52 radio uses 2480 MHz (`FREQUENCY=80`), Nordic proprietary 1 Mbps GFSK, a fixed 32-byte payload, and the tracker's hardware 16-bit CRC configuration. The Ballpoint address uses `BASE0=0x89ABCDEF` and prefix `0xB7`. BLE is disabled while the firmware owns the raw radio peripheral.

Each payload contains ASCII `BP1,team,tile,player,strength` followed by zero bytes to reach 32 bytes. For example, `BP1,R,CS-07,PT-UNK,1320`. The tile reports `R` for red, `B` for blue, `N` for empty, and `U` for unavailable during calibration or a sustained sensor failure. Team still comes from the sign of the filtered Z axis. Magnitude is the filtered magnetic deviation rounded and capped at 9999. Empty and unavailable reports have strength zero.

The player field accepts one to eight uppercase letters, digits or hyphens. This version sends `PT-UNK` because it uses magnet sensing without the legacy BLE player scan. Actual signal strength replaces the legacy advertiser's hard-coded `2000`.

The tile sends on startup and on state changes. A change gets a second transmission after a randomized delay of roughly 35–100 ms. Otherwise the tile reports every 2–2.5 seconds, with jitter to reduce collisions between tiles. The reader marks a tile unavailable after 7.5 seconds without a valid report. An interrupt copies valid frames into a bounded queue so parsing and UART writes run in the main loop.

## Reader to ESP32 over UART

```text
BP1,R,CS-07,PT-UNK,1320,-72
BP1,N,CS-07,PT-UNK,0,-70
BP1,U,CS-07,PT-UNK,0,0
```

Each line is the radio fields plus signed RSSI in dBm, terminated by LF. The ESP32 also accepts CRLF. RSSI `0` indicates no measurement, including an unavailable record synthesized after expiry. The radio's CRC covers the radio hop. UART v1 uses line boundaries, field validation and refresh for recovery.

The reader sends the current state for each allowlisted tile at boot and every five seconds. It also sends each tile state or player change and radio expiry as they happen. Signal-only changes are picked up on the next refresh. The ESP32 discards malformed or overlong lines and marks each tile unavailable after 12 seconds without its report.

## Bench check

1. Configure one watched tile and one unwatched tile with different IDs. Start both empty, then apply the red and blue magnets and move them away. Check that only the watched tile appears in the ESP32 log, with the expected team, strength and release.
2. Power off the watched tile while occupied. Look for `U` within approximately 7.5 seconds of the last radio report. Disconnect the reader UART while occupied and verify that the ESP32 logs `U` after about 12 seconds.
3. Restore the connections and reset either the reader or the ESP32 while the tile is occupied. Verify that delivery recovers on the next state update or refresh.

The host-side protocol tests are in [`tests/tile_protocol_test.cpp`](../tests/tile_protocol_test.cpp). A C++11 or newer compiler can build them with `c++ -std=c++11 -Icommon tests/tile_protocol_test.cpp -o tile_protocol_test` from `ballpoint/`.
