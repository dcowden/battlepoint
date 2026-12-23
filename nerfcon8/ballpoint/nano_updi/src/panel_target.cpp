#include "panel_target.h"

#include <Arduino.h>
#include <util/atomic.h>

#include "NVM.h"
#include "UPDI_hi_lvl.h"

namespace target {
namespace {

constexpr uint16_t kFlashBase = 0x8000;
constexpr uint8_t kFlashPageSize = 64;
constexpr uint8_t kEepromPageSize = 32;
constexpr uint8_t kNvmBusy = 0x03;
constexpr uint8_t kNvmWriteError = 0x04;
constexpr uint8_t kProgramming = 0x08;
bool programming = false;

bool readByte(uint16_t address, uint8_t& value) {
  bool received;
  ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
    SYS::clearTimeouts();
    value = UPDI::lds_b(address);
    received = !(SYS::checkTimeouts() & WAIT_FOR_TARGET);
  }
  return received;
}

bool writeValue(uint16_t address, uint16_t value, bool word = false) {
  bool acknowledged;
  ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
    SYS::clearTimeouts();
    UPDI_io::put(UPDI::SYNCH);
    UPDI_io::put(word ? 0x45 : 0x44);  // STS with a 16-bit address.
    UPDI_io::put(uint8_t(address));
    UPDI_io::put(uint8_t(address >> 8));
    acknowledged = UPDI_io::get() == UPDI::ACK;
    if (acknowledged) {
      UPDI_io::put(uint8_t(value));
      if (word) UPDI_io::put(uint8_t(value >> 8));
      acknowledged = UPDI_io::get() == UPDI::ACK;
    }
  }
  return acknowledged;
}

bool waitReady() {
  const unsigned long start = millis();
  do {
    uint8_t status;
    if (!readByte(NVM::NVM_base + NVM::STATUS, status) || (status & kNvmWriteError)) return false;
    if (!(status & kNvmBusy)) return true;
  } while (millis() - start < 250);
  return false;
}

bool nvmCommand(uint8_t command) {
  return waitReady() && writeValue(NVM::NVM_base + NVM::CTRLA, command) && waitReady();
}

bool writePage(uint16_t address, const uint8_t* page, uint8_t size, uint8_t command) {
  if (!nvmCommand(NVM::PBC)) return false;
  if (command == NVM::WP) {
    for (uint8_t i = 0; i < size; i += 2) {
      const uint16_t word = page[i] | (uint16_t(page[i + 1]) << 8);
      if (!writeValue(address + i, word, true)) return false;
    }
  } else {
    for (uint8_t i = 0; i < size; ++i) {
      if (!writeValue(address + i, page[i])) return false;
    }
  }
  if (!nvmCommand(command)) return false;
  for (uint8_t i = 0; i < size; ++i) {
    uint8_t stored;
    if (!readByte(address + i, stored) || stored != page[i]) return false;
  }
  return true;
}

}  // namespace

void begin() {
  // The Arduino core sets Timer1 to PWM mode. UPDI uses it as a timeout counter.
  TCCR1A = 0;
  TCCR1B = 0;
  SYS::init();
  UPDI_io::init();
}

bool connect(uint32_t& signature) {
  signature = 0;
  programming = false;
  ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
    SYS::clearTimeouts();
    UPDI_io::put(UPDI_io::double_break);
    UPDI::stcs(UPDI::Control_A, 0x06);
    const uint8_t mode = UPDI::CPU_mode();
    if (!(SYS::checkTimeouts() & WAIT_FOR_TARGET) && !(mode & 1)) {
      if (mode & kProgramming) {
        programming = true;
      } else {
        UPDI::write_key(UPDI::NVM_Prog);
        programming = UPDI::CPU_reset() && UPDI::CPU_mode<kProgramming>() == kProgramming &&
                      !(SYS::checkTimeouts() & WAIT_FOR_TARGET);
      }
    }
  }
  if (!programming) return false;
  for (uint8_t i = 0; i < 3; ++i) {
    uint8_t byte;
    if (!readByte(NVM::Sig_base + i, byte)) return false;
    signature = (signature << 8) | byte;
  }
  return true;
}

bool disconnect() {
  if (!programming) return true;
  bool reset;
  ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
    SYS::clearTimeouts();
    reset = UPDI::CPU_reset();
    UPDI::stcs(UPDI::Control_B, 0x04);
  }
  programming = false;
  return reset;
}

bool programFlash(const uint8_t* image, uint16_t size) {
  if (!programming || size == 0 || size > 16384 || !nvmCommand(NVM::CHER)) return false;
  uint8_t page[kFlashPageSize];
  for (uint16_t offset = 0; offset < size; offset += sizeof(page)) {
    for (uint8_t i = 0; i < sizeof(page); ++i) {
      page[i] = offset + i < size ? pgm_read_byte(image + offset + i) : 0xFF;
    }
    if (!writePage(kFlashBase + offset, page, sizeof(page), NVM::WP)) return false;
  }
  return true;
}

bool programEeprom(const uint8_t* image, uint8_t size) {
  if (!programming || !size) return false;
  // Write the first page (the profile header) last.
  uint16_t offset = ((size - 1) / kEepromPageSize) * kEepromPageSize;
  for (;;) {
    uint8_t page[kEepromPageSize];
    for (uint8_t i = 0; i < sizeof(page); ++i) {
      if (offset + i < size) page[i] = image[offset + i];
      else if (!readByte(NVM::EEPROM_base + offset + i, page[i])) return false;
    }
    if (!writePage(NVM::EEPROM_base + offset, page, sizeof(page), NVM::ERWP)) return false;
    if (offset == 0) return true;
    offset -= kEepromPageSize;
  }
}

}  // namespace target
