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

// The board definition in Arduino-ESP32 4.0.0 supplies these as quoted
// string-valued -D options. GCC response-file parsing strips the intended
// quotes in this Bazel toolchain path, so restore the canonical board strings
// after all command-line definitions have been processed.
#undef USB_MANUFACTURER
#define USB_MANUFACTURER "Arduino"

#undef USB_PRODUCT
#define USB_PRODUCT "Nano ESP32"

#endif  // AVR_PIGWEED_NANO_ESP32_BUILD_CONFIG_H_
