#pragma once

#include <stddef.h>
#include <stdint.h>

namespace ballpoint {

enum class Team : uint8_t { Red, Blue };

struct TeamCounts {
  uint32_t red;
  uint32_t blue;

  bool occupied() const { return red != 0 || blue != 0; }
};

class Proximity {
 public:
  virtual ~Proximity() = default;
  virtual TeamCounts poll(uint32_t now) = 0;
};

// Sources report current occupancy for distinct inputs. Polling never accumulates old counts.
class CombinedProximity final : public Proximity {
 public:
  template <size_t N>
  explicit CombinedProximity(Proximity* const (&sources)[N]) : sources_(sources), count_(N) {}

  TeamCounts poll(uint32_t now) override {
    TeamCounts total{};
    for (size_t i = 0; i < count_; ++i) {
      const TeamCounts source = sources_[i]->poll(now);
      total.red += source.red;
      total.blue += source.blue;
    }
    return total;
  }

 private:
  Proximity* const* const sources_;
  const size_t count_;
};

}  // namespace ballpoint
