#include <Adafruit_TinyUSB.h>

#include "tile_radio.h"
#include "tile_reader_reports.h"

namespace {

using namespace ballpoint;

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

TileReaderReports reports;
bool radioReady = false;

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

void sendPendingReport() {
  if (Serial1.availableForWrite() < int(kUartBufferSize)) return;
  char line[kUartBufferSize];
  const size_t length = reports.takePending(line);
  if (length) Serial1.write(reinterpret_cast<const uint8_t*>(line), length);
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
  radioReady = configureTileRadio();
  if (radioReady) {
    startReceiver();
    Serial.println("Ballpoint tile reader ready");
  } else {
    Serial.println("Ballpoint tile reader: radio clock failed");
  }
}

void loop() {
  if (!radioReady) {
    delay(100);
    return;
  }

  RadioSample sample;
  for (uint8_t i = 0; i < kQueueSize && popSample(sample); ++i) {
    reports.receive(sample.payload, sample.rssi, sample.receivedAt);
  }

  reports.update(millis());
  sendPendingReport();
  delay(1);
}
