#pragma once

#include <stdint.h>

namespace panel_monitor {

void start(uint8_t address);
bool stop();
void poll(uint32_t now);

}  // namespace panel_monitor
