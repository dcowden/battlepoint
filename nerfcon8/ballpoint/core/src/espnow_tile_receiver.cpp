#include "espnow_tile_receiver.h"

#include <Arduino.h>
#include <WiFi.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>

#include "espnow_tile_radio.h"

namespace ballpoint {
namespace {

struct Datagram {
  char data[kEspNowTileBufferSize - 1];
  uint8_t length;
};

QueueHandle_t receiveQueue = nullptr;
constexpr unsigned kReceiveQueueDepth = 32;

void receiveTilePacket(const uint8_t*, const uint8_t* data, int length) {
  Datagram packet{};
  if (length <= 0 || size_t(length) > sizeof(packet.data)) return;
  memcpy(packet.data, data, size_t(length));
  packet.length = uint8_t(length);
  xQueueSend(receiveQueue, &packet, 0);
}

}  // namespace

bool beginEspNowTileReceiver() {
  if (!beginEspNowTileRadio()) return false;
  receiveQueue = xQueueCreate(kReceiveQueueDepth, sizeof(Datagram));
  if (receiveQueue && esp_now_register_recv_cb(receiveTilePacket) == ESP_OK) {
    Serial.printf("ESP-NOW tile receiver ready on channel %u\n", unsigned(kEspNowTileChannel));
    return true;
  }
  esp_now_deinit();
  if (receiveQueue) vQueueDelete(receiveQueue);
  receiveQueue = nullptr;
  return false;
}

bool readEspNowTile(TileReport& report) {
  Datagram packet{};
  for (unsigned i = 0; receiveQueue && i < kReceiveQueueDepth; ++i) {
    if (xQueueReceive(receiveQueue, &packet, 0) != pdTRUE) break;
    if (decodeEspNowTile(packet.data, packet.length, report)) return true;
  }
  return false;
}

void logEspNowTile(const TileReport& report) {
  Serial.printf("ESP-NOW CS-%02u,%c,%s,%u\n", unsigned(report.tile), static_cast<char>(report.state),
                report.player, unsigned(report.strength));
}

}  // namespace ballpoint
