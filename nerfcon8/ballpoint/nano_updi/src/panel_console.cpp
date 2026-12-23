#include <Arduino.h>
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

#include "../../common/panel_protocol.h"
#include "panel_image.h"
#include "panel_monitor.h"
#include "panel_target.h"

namespace {

constexpr uint8_t kPresetCount = sizeof(presets) / sizeof(presets[0]);
constexpr uint8_t kNoPreset = UINT8_MAX;
uint8_t preset = kNoPreset;
uint8_t moduleId = 1;
uint8_t address = 0x30;
bool writeFlash = true;

const __FlashStringHelper* presetName(uint8_t index) {
  return reinterpret_cast<const __FlashStringHelper*>(presets[index].name);
}

void showSettings() {
  Serial.print(F("Type: "));
  if (preset == kNoPreset) Serial.print(F("select with type N"));
  else Serial.print(presetName(preset));
  Serial.print(F(" | ID: "));
  Serial.print(moduleId);
  Serial.print(F(" | I2C: "));
  if (address) {
    Serial.print(F("0x"));
    Serial.print(address, HEX);
  } else {
    Serial.print(F("set with addr"));
  }
  Serial.print(F(" | Mode: "));
  Serial.println(writeFlash ? F("flash + EEPROM") : F("EEPROM only"));
}

void menu() {
  Serial.println(F("\nBallpoint Nano UPDI | Target ATtiny1624"));
  Serial.println(F("type N     Select a module profile"));
  for (uint8_t i = 0; i < kPresetCount; ++i) {
    Serial.print(F("  "));
    Serial.print(i + 1);
    Serial.print(F("  "));
    Serial.println(presetName(i));
  }
  Serial.println(F("id N       Set module ID (1-255)"));
  Serial.println(F("addr 0xNN  Override I2C address (0x08-0x77 except 0x29)"));
  Serial.println(F("mode both  Write embedded panel firmware and profile"));
  Serial.println(F("mode eeprom  Write only the profile"));
  Serial.println(F("show       Show current selection"));
  Serial.println(F("probe      Read target signature"));
  Serial.println(F("program    Program and verify selected regions"));
  Serial.println(F("test [0xNN]  Watch input changes over I2C"));
  Serial.println(F("stop       Stop the I2C test"));
  Serial.println(F("help       Show this menu"));
  showSettings();
}

long number(const char* text) {
  char* end;
  const long value = strtol(text, &end, 0);
  return end != text && *end == '\0' ? value : -1;
}

void operate(bool write) {
  if (write && (preset == kNoPreset || !address)) {
    Serial.println(F("Select a type and valid I2C address first."));
    return;
  }
  if (panel_monitor::stop()) Serial.println(F("I2C test stopped"));
  Serial.println(F("Connecting to target..."));
  Serial.flush();
  uint32_t signature;
  if (!target::connect(signature)) {
    Serial.println(F("No readable target. Check socket power, orientation, and the D6 resistor."));
  } else {
    Serial.print(F("Signature: 0x"));
    Serial.println(signature, HEX);
    if (signature != target::kSignature) {
      Serial.println(F("Expected ATtiny1624 (0x1E942A). No memory written."));
    } else if (write) {
      bool ok = true;
      if (writeFlash) {
        Serial.println(F("Writing and verifying flash..."));
        Serial.flush();
        ok = target::programFlash(panelFirmware, sizeof(panelFirmware));
        if (!ok) Serial.println(F("Flash write or verification failed."));
      }
      if (ok) {
        uint8_t profile[sizeof(presets[0].image)];
        memcpy_P(profile, presets[preset].image, sizeof(profile));
        profile[3] = moduleId;
        profile[4] = address;
        profile[sizeof(profile) - 1] = ballpoint::panel::crc8(profile, sizeof(profile) - 1);
        Serial.println(F("Writing and verifying EEPROM..."));
        Serial.flush();
        if (target::programEeprom(profile, sizeof(profile))) Serial.println(F("Programmed and verified."));
        else Serial.println(F("EEPROM write or verification failed."));
      }
    }
  }
  if (!target::disconnect()) Serial.println(F("Could not restart the target. Cycle socket power."));
}

void command(char* line) {
  char* argument = strchr(line, ' ');
  if (argument) {
    *argument++ = '\0';
    while (*argument == ' ') ++argument;
  } else {
    argument = line + strlen(line);
  }
  if (!strcmp(line, "help") || !strcmp(line, "?") || !*line) {
    menu();
  } else if (!strcmp(line, "show")) {
    showSettings();
  } else if (!strcmp(line, "probe")) {
    operate(false);
  } else if (!strcmp(line, "program")) {
    operate(true);
  } else if (!strcmp(line, "test")) {
    const long value = *argument ? number(argument) : address;
    if (value >= 0x08 && value <= 0x77 && value != 0x29) {
      panel_monitor::start(value);
    } else {
      Serial.println(F("Use test 0xNN with the module's I2C address."));
    }
  } else if (!strcmp(line, "stop")) {
    Serial.println(panel_monitor::stop() ? F("I2C test stopped") : F("I2C test is idle"));
  } else if (!strcmp(line, "type")) {
    const long value = number(argument);
    if (value >= 1 && value <= kPresetCount) {
      preset = value - 1;
      showSettings();
    } else {
      Serial.println(F("Choose a type number from help."));
    }
  } else if (!strcmp(line, "id")) {
    const long value = number(argument);
    if (value >= 1 && value <= 255) {
      moduleId = value;
      address = moduleId <= 8 ? 0x2F + moduleId : 0;
      showSettings();
    } else {
      Serial.println(F("ID must be 1-255."));
    }
  } else if (!strcmp(line, "addr")) {
    const long value = number(argument);
    if (value >= 0x08 && value <= 0x77 && value != 0x29) {
      address = value;
      showSettings();
    } else {
      Serial.println(F("Use an I2C address from 0x08 to 0x77, excluding 0x29."));
    }
  } else if (!strcmp(line, "mode")) {
    if (!strcmp(argument, "both") || !strcmp(argument, "eeprom")) {
      writeFlash = !strcmp(argument, "both");
      showSettings();
    } else {
      Serial.println(F("Use mode both or mode eeprom."));
    }
  } else {
    Serial.println(F("Unknown command. Type help."));
  }
}

}  // namespace

void setup() {
  target::begin();
  Serial.begin(115200);
  menu();
  Serial.print(F("> "));
}

void loop() {
  static char line[36];
  static uint8_t length = 0;
  static bool overflow = false;
  static bool previousCr = false;
  if (!length && !overflow) panel_monitor::poll(millis());
  if (!Serial.available()) return;
  const int next = Serial.read();
  if (next == '\n' && previousCr) {
    previousCr = false;
    return;
  }
  previousCr = next == '\r';
  if (next == '\r' || next == '\n') {
    Serial.println();
    if (overflow) Serial.println(F("Command too long."));
    else {
      while (length && line[length - 1] == ' ') --length;
      line[length] = '\0';
      command(line);
    }
    length = 0;
    overflow = false;
    Serial.print(F("> "));
  } else if ((next == '\b' || next == 127) && length && !overflow) {
    --length;
    Serial.print(F("\b \b"));
  } else if (next >= ' ' && next <= '~' && !overflow) {
    if (length == sizeof(line) - 1) overflow = true;
    else if (next != ' ' || length) {
      line[length++] = char(tolower(next));
      Serial.write(next);
    }
  }
}
