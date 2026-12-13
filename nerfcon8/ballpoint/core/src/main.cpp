#include <Arduino.h>

#include "panel_inputs.h"
#include "sound.h"
#include "tile_inputs.h"

namespace {

using namespace ballpoint;

constexpr int kDfPlayerRxPin = 33;
constexpr int kDfPlayerTxPin = 32;
TileInputs tileInputs;
PanelInputs panelInputs;

}  // namespace

void setup() {
  Serial.begin(115200);
  sound_init(kDfPlayerRxPin, kDfPlayerTxPin);
  play_random_startup();
  if (!panelInputs.begin()) Serial.println("Ballpoint core | panel I2C failed to start");
  if (!tileInputs.begin(true)) Serial.println("ESP-NOW tile receiver failed to start");
}

void loop() {
  const uint32_t now = millis();
  tileInputs.poll(now);
  panelInputs.poll(now);
  delay(1);
}
