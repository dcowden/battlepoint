#pragma once

#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>

#include "espnow_tile_protocol.h"

namespace ballpoint {

inline bool beginEspNowTileRadio() {
  WiFi.persistent(false);
  return WiFi.mode(WIFI_STA) && esp_wifi_set_ps(WIFI_PS_NONE) == ESP_OK &&
         esp_wifi_set_channel(kEspNowTileChannel, WIFI_SECOND_CHAN_NONE) == ESP_OK &&
         esp_now_init() == ESP_OK;
}

}  // namespace ballpoint
