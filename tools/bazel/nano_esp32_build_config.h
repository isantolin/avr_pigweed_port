#ifndef AVR_PIGWEED_NANO_ESP32_BUILD_CONFIG_H_
#define AVR_PIGWEED_NANO_ESP32_BUILD_CONFIG_H_

// The ESP-IDF response files can predefine these board identifiers as bare
// tokens. Arduino's chip-debug-report.cpp prints them with "%s", so they
// must be string literals. This header is force-included after command-line
// -D/-U options and therefore owns the final board identity for this target.
#undef ARDUINO_BOARD
#define ARDUINO_BOARD "NANO_ESP32"

#undef ARDUINO_VARIANT
#define ARDUINO_VARIANT "arduino_nano_nora"

#endif  // AVR_PIGWEED_NANO_ESP32_BUILD_CONFIG_H_
