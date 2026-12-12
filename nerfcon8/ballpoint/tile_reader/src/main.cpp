#include <Adafruit_TinyUSB.h>

#include "tile_radio.h"
#include "tile_reader_config.h"

namespace {

using namespace ballpoint;

constexpr size_t kTileCount = sizeof(kWatchedTiles) / sizeof(kWatchedTiles[0]);
static_assert(kTileCount > 0 && kTileCount <= kMaxTileNumber, "Set a nonempty station allowlist");

struct RadioSample {
  RadioPayload payload;
  uint32_t receivedAt;
  int8_t rssi;
};

constexpr uint8_t kQueueSize = 32;
alignas(4) volatile RadioPayload rxPayload;
RadioSample rxQueue[kQueueSize];
volatile uint8_t readIndex = 0;
volatile uint8_t writeIndex = 0;

TilePresence tiles[kTileCount];
bool pending[kTileCount];
uint32_t lastRefresh = 0;

void startReceiver() {
  NRF_RADIO->PACKETPTR = reinterpret_cast<uint32_t>(&rxPayload);
  NRF_RADIO->EVENTS_RSSIEND = 0;
  NRF_RADIO->SHORTS = RADIO_SHORTS_READY_START_Msk | RADIO_SHORTS_ADDRESS_RSSISTART_Msk;
  NVIC_ClearPendingIRQ(RADIO_IRQn);
  NVIC_SetPriority(RADIO_IRQn, configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY);
  NRF_RADIO->INTENSET = RADIO_INTENSET_END_Msk;
  NVIC_EnableIRQ(RADIO_IRQn);
  NRF_RADIO->TASKS_RXEN = 1;
}

bool popSample(RadioSample& sample) {
  const uint32_t previousMask = __get_PRIMASK();
  __disable_irq();
  const bool available = readIndex != writeIndex;
  if (available) {
    sample = rxQueue[readIndex];
    readIndex = (readIndex + 1) % kQueueSize;
  }
  __set_PRIMASK(previousMask);
  return available;
}

void processSample(const RadioSample& sample) {
  TileReport report{};
  if (!decodeRadio(sample.payload, report)) return;
  for (size_t i = 0; i < kTileCount; ++i) {
    if (report.tile == kWatchedTiles[i]) {
      if (tiles[i].update({report, sample.rssi}, sample.receivedAt)) pending[i] = true;
      return;
    }
  }
}

bool configureAllowlist() {
  bool seen[kMaxTileNumber + 1]{};
  for (size_t i = 0; i < kTileCount; ++i) {
    const uint8_t tile = kWatchedTiles[i];
    if (tile == 0 || tile > kMaxTileNumber || seen[tile]) return false;
    seen[tile] = true;
    tiles[i].report.tile = tile;
    pending[i] = true;
  }
  return true;
}

bool configured = false;

void sendPendingReport() {
  static size_t nextTile = 0;
  if (Serial1.availableForWrite() < int(kUartBufferSize)) return;
  for (size_t offset = 0; offset < kTileCount; ++offset) {
    const size_t index = (nextTile + offset) % kTileCount;
    if (!pending[index]) continue;
    char line[kUartBufferSize];
    const size_t length = encodeUart(tiles[index].report, tiles[index].rssi, line);
    if (length) Serial1.write(reinterpret_cast<const uint8_t*>(line), length);
    pending[index] = false;
    nextTile = (index + 1) % kTileCount;
    return;
  }
}

}  // namespace

// Like the XC tracker, hand off CRC-valid DMA frames to the main loop before parsing or writing UART.
extern "C" void RADIO_IRQHandler() {
  if (!NRF_RADIO->EVENTS_END) return;
  NRF_RADIO->EVENTS_END = 0;
  const uint8_t next = (writeIndex + 1) % kQueueSize;
  if (NRF_RADIO->CRCSTATUS && next != readIndex) {
    RadioSample& sample = rxQueue[writeIndex];
    for (size_t i = 0; i < kRadioPayloadSize; ++i) sample.payload.bytes[i] = rxPayload.bytes[i];
    sample.receivedAt = tick2ms(xTaskGetTickCountFromISR());
    const unsigned rssi = NRF_RADIO->EVENTS_RSSIEND ? NRF_RADIO->RSSISAMPLE : 0;
    sample.rssi = -int8_t(rssi > 127 ? 127 : rssi);
    __DMB();
    writeIndex = next;
  }
  NRF_RADIO->EVENTS_RSSIEND = 0;
  NRF_RADIO->TASKS_START = 1;
}

void setup() {
  Serial.begin(115200);
  Serial1.begin(ballpoint::kUartBaud);
  configured = configureAllowlist();
  if (!configured) {
    Serial.println("Ballpoint: invalid tile allowlist");
    return;
  }
  if (configureTileRadio()) {
    startReceiver();
    Serial.println("Ballpoint tile reader ready");
  } else {
    Serial.println("Ballpoint tile reader: radio clock failed");
  }
}

void loop() {
  if (!configured) {
    delay(100);
    return;
  }

  RadioSample sample;
  for (uint8_t i = 0; i < kQueueSize && popSample(sample); ++i) processSample(sample);

  const uint32_t now = millis();
  const bool refresh = now - lastRefresh >= kUartRefreshMs;
  if (refresh) lastRefresh = now;
  for (size_t i = 0; i < kTileCount; ++i) {
    const bool expired = tiles[i].expire(now, kRadioExpiryMs);
    if (expired || refresh) pending[i] = true;
  }

  sendPendingReport();
  delay(1);
}
