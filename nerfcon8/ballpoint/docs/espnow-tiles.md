# ESP-NOW Control Squares and Ballpoint

Open [`tile_c3/`](../tile_c3/platformio.ini) as a PlatformIO project to program the ESP32-C3 SuperMini already soldered onto a Control Squares carrier. This is based on the original ESP32-C3 project and uses its board definition, pin assignments, switch debounce, optional QMC5883P magnetometer and local NeoPixel behavior.

| Existing tile connection | SuperMini GPIO |
| --- | --- |
| Blue pressure pad, normally open to ground | GPIO1 |
| Red pressure pad, normally open to ground | GPIO2 |
| NeoPixel data | GPIO3 |
| Optional magnetometer SDA / SCL | GPIO8 / GPIO9 |

Set `BALLPOINT_TILE_NUMBER` in [`tile_c3/platformio.ini`](../tile_c3/platformio.ini) before each upload. The current setting is `1` for tile `CS-01`. Give every tile a unique ID from 1 through 99 across both radios. Ballpoint discovers IDs as they transmit.

## Upload and bench test

From `nerfcon8/ballpoint`, run each upload with the appropriate USB device connected.

```text
pio run -d tile_c3 -e tile_c3 -t upload
pio run -d core -e conveyor_espnow -t upload
```

| Ballpoint environment in `core/` | Use |
| --- | --- |
| `conveyor_espnow` | Conveyor, pot, optical encoder, TCS34725, ball NeoPixel, local switch and direct ESP-NOW reception. |
| `conveyor_bench` | Switch-only conveyor and ball sensor bench. |
| `esp32dev` | Ballpoint core with DFPlayer, panel inputs, direct ESP-NOW reception and optional nRF52840 UART reader on GPIO16. |

Use the [conveyor bench wiring](conveyor-bench.md) for `conveyor_espnow`. The ESP32 receives ESP-NOW on its onboard radio, so the ESP-NOW link needs no wiring to a reader.

1. Open the Ballpoint serial monitor at 115200 baud. Confirm `ESP-NOW tile receiver ready on channel 1`.
2. Press and release each tile pad. For `CS-01`, check `ESP-NOW CS-01,R,PT-UNK,0`, then `ESP-NOW CS-01,N,PT-UNK,0`. The blue pad sends `B`, and both pads held together send `T`. Press `Q` to see the latest red and blue counts.
3. With the conveyor clear, enter `RADIO ON`. A red or blue pad can now run the conveyor at the pot-selected bench speed. The physical hold-to-run switch also works. `RADIO OFF` returns to switch control. `STOP` stops the conveyor and disarms radio drive. To rearm after `STOP`, use `RUN` followed by `RADIO ON`.
4. With the local switch released and only one tile holding the conveyor on, power off that tile. Ballpoint clears its occupancy 7.5 seconds after the last report and prints state `U`.

The receiver monitors tiles at power-up. Radio-driven conveyor motion starts only after `RADIO ON` in the bench environment. The bench still uses occupancy as an on/off input and the pot as the speed setting.

## Packet and timing

Each ESP-NOW datagram carries the original Control Squares application text as `tile,state,player,strength`, for example `CS-04,R,PT-UNK,123`. The packet contains the CSV bytes without a terminator or BLE manufacturer header. `PT-UNK` is the unknown-player marker since the ESP-NOW tile performs no BLE tag scan. The last field is the rounded magnetic deviation from baseline, capped at `9999`. Switch-only tiles send `0`.

| State | Meaning | Team counts |
| --- | --- | --- |
| `R` | Red pad pressed | One red |
| `B` | Blue pad pressed | One blue |
| `T` | Both pads pressed | One of each |
| `N` | Empty | Zero |
| `M` | Magnet detected, team unknown | Zero |

The tile broadcasts on Wi-Fi channel 1 without joining a network. It sends at startup once its inputs are ready, repeats state changes once, and sends a heartbeat approximately every 2–2.5 seconds. Both ends can override `BALLPOINT_ESPNOW_CHANNEL` at build time. The Wi-Fi radio stays active, so battery runtime should be measured on the original carrier.

The [host protocol test](../tests/espnow_tile_test.cpp) covers the original payload format, team states, ID limits, strength and malformed datagrams.
