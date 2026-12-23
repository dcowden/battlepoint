#pragma once

#include <stddef.h>
#include <stdint.h>

class TwoWire;

namespace ballpoint {

struct RgbcSample {
  uint16_t red;
  uint16_t green;
  uint16_t blue;
  uint16_t clear;
};

class BallSensor {
 public:
  enum class Reading { Sample, NotReady, BusError };
  enum class Gain : uint8_t { X4 = 0x01, X16 = 0x02 };

  static constexpr uint8_t kIntegrationCycles = 4;  // 9.6 ms, 2.4 ms per cycle.
  static constexpr uint16_t kSampleIntervalMs = (kIntegrationCycles * 24u + 9u) / 10u + 2u;
  static constexpr uint16_t kSaturationCount = kIntegrationCycles >= 64 ? UINT16_MAX : kIntegrationCycles * 1024u;

  explicit BallSensor(TwoWire& wire) : wire_(wire) {}
  bool begin(Gain gain = Gain::X4);
  Reading read(RgbcSample& sample);
  uint8_t probeAddress();
  bool readId(uint8_t& id);
  static constexpr bool supportsId(uint8_t id) { return id == 0x44 || id == 0x4D; }

 private:
  bool writeRegister(uint8_t reg, uint8_t value);
  bool readRegisters(uint8_t command, uint8_t* bytes, size_t count);

  TwoWire& wire_;
};

}  // namespace ballpoint
