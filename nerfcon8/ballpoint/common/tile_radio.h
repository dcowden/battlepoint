#pragma once

#include <Arduino.h>
#include <nrf.h>

#include "tile_protocol.h"

namespace ballpoint {

// Raw-radio setup adapted from xc_split_tracker's direct nRF52840 link.
inline bool configureTileRadio() {
  NRF_CLOCK->EVENTS_HFCLKSTARTED = 0;
  NRF_CLOCK->TASKS_HFCLKSTART = 1;
  const uint32_t start = millis();
  while (!NRF_CLOCK->EVENTS_HFCLKSTARTED && !(NRF_CLOCK->HFCLKSTAT & CLOCK_HFCLKSTAT_SRC_Msk)) {
    if (millis() - start >= 20) return false;
    delay(1);
  }

  NRF_RADIO->INTENCLR = 0xFFFFFFFF;
  NRF_RADIO->PREFIX0 = 0xB7;
  NRF_RADIO->BASE0 = 0x89ABCDEF;
  NRF_RADIO->TXADDRESS = 0;
  NRF_RADIO->RXADDRESSES = 1;
  NRF_RADIO->FREQUENCY = 80;  // 2400 + 80 MHz
  NRF_RADIO->MODE = RADIO_MODE_MODE_Nrf_1Mbit;
  NRF_RADIO->PCNF0 = 0;
  NRF_RADIO->PCNF1 = (RADIO_PCNF1_ENDIAN_Big << RADIO_PCNF1_ENDIAN_Pos) |
                    (4 << RADIO_PCNF1_BALEN_Pos) |
                    (kRadioPayloadSize << RADIO_PCNF1_STATLEN_Pos) |
                    (kRadioPayloadSize << RADIO_PCNF1_MAXLEN_Pos);
  NRF_RADIO->CRCCNF = RADIO_CRCCNF_LEN_Two;
  NRF_RADIO->CRCINIT = 0xFFFF;
  NRF_RADIO->CRCPOLY = 0x11021;
  NRF_RADIO->EVENTS_END = 0;
  return true;
}

}  // namespace ballpoint
