#pragma once

#include <Arduino.h>
#include <WiFi.h>
#include <atomic>

#include "espnow_tile_radio.h"

class EspNowReporter {
 public:
  bool begin() {
    using namespace ballpoint;
    if (!beginEspNowTileRadio()) return false;
    esp_now_peer_info_t peer{};
    memcpy(peer.peer_addr, kBroadcastAddress, sizeof(kBroadcastAddress));
    peer.channel = kEspNowTileChannel;
    peer.ifidx = WIFI_IF_STA;
    ready_ = esp_now_add_peer(&peer) == ESP_OK && esp_now_register_send_cb(onSent) == ESP_OK;
    if (!ready_) esp_now_deinit();
    return ready_;
  }

  void update(uint32_t now, char state, float strength) {
    using namespace ballpoint;
    if (!ready_ || sending_.load() || now - lastAttempt_ < 10) return;
    const bool changed = state != lastState_;
    const uint32_t stagger = BALLPOINT_TILE_NUMBER % 43;
    const uint32_t interval = retry_ ? 35 + stagger : 2000 + 11 * stagger;
    if (!changed && now - lastSent_ < interval) return;

    char payload[kEspNowTileBufferSize];
    const TileReport report{static_cast<TileState>(state), BALLPOINT_TILE_NUMBER,
                            "PT-UNK", espNowTileStrength(strength)};
    const size_t size = encodeEspNowTile(report, payload);
    if (size == 0) return;
    lastAttempt_ = now;
    sending_.store(true);
    if (esp_now_send(kBroadcastAddress, reinterpret_cast<const uint8_t*>(payload), size) != ESP_OK) {
      sending_.store(false);
      return;
    }
    lastSent_ = now;
    lastState_ = state;
    retry_ = changed;
    if (changed) Serial.println(payload);
  }

 private:
  static_assert(BALLPOINT_TILE_NUMBER >= 1 && BALLPOINT_TILE_NUMBER <= ballpoint::kMaxTileNumber,
                "Tile number must be 1 through 99");
  static void onSent(const uint8_t*, esp_now_send_status_t) { sending_.store(false); }

  static constexpr uint8_t kBroadcastAddress[] = {0xff, 0xff, 0xff, 0xff, 0xff, 0xff};
  static std::atomic_bool sending_;
  bool ready_ = false;
  bool retry_ = false;
  char lastState_ = '\0';
  uint32_t lastSent_ = 0;
  uint32_t lastAttempt_ = 0;
};
