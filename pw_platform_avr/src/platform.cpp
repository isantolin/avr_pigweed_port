#include "pw_platform_avr/platform.h"

#if defined(__AVR__)

#include <Arduino.h>
#include <avr/pgmspace.h>
#include <avr/wdt.h>

#include <stddef.h>

extern "C" {
extern char* __brkval;
extern char __heap_start;
}

namespace pw::platform::avr {

uint32_t NowMicros() {
  return static_cast<uint32_t>(::micros());
}

void DelayMilliseconds(uint32_t milliseconds) { ::delay(milliseconds); }

void WritePwm(uint8_t pin, uint8_t duty) {
  ::analogWrite(pin, static_cast<int>(duty));
}

void WatchdogKick() { wdt_reset(); }

void InitWatchdog(bool enabled) {
  if (enabled) {
    wdt_enable(WDTO_4S);
  }
}

uint32_t GetFreeMemory() {
  int stack_marker;
  const uintptr_t heap_end =
      __brkval == nullptr ? reinterpret_cast<uintptr_t>(&__heap_start)
                          : reinterpret_cast<uintptr_t>(__brkval);
  return static_cast<uint32_t>(reinterpret_cast<uintptr_t>(&stack_marker) -
                               heap_end);
}

void InitStackCanary(uint32_t canary) {
  char* heap_ptr = (__brkval == nullptr ? &__heap_start : __brkval);
  *reinterpret_cast<volatile uint32_t*>(heap_ptr) = canary;
}

bool CheckStackBoundary(uint32_t canary) {
  char* heap_ptr = (__brkval == nullptr ? &__heap_start : __brkval);
  return *reinterpret_cast<volatile uint32_t*>(heap_ptr) == canary;
}

bool RunSramScratchProbe() {
  // Bounded stack scratch probe. This does not sweep heap or application SRAM.
  volatile uint8_t scratch[32];
  static const uint8_t patterns[] PROGMEM = {0x00, 0xFF, 0x55, 0xAA};

  for (size_t pattern_index = 0; pattern_index < sizeof(patterns);
       ++pattern_index) {
    const uint8_t pattern = pgm_read_byte(&patterns[pattern_index]);
    for (size_t i = 0; i < sizeof(scratch); ++i) {
      scratch[i] = static_cast<uint8_t>(pattern ^ static_cast<uint8_t>(i));
    }
    for (size_t i = 0; i < sizeof(scratch); ++i) {
      const uint8_t expected =
          static_cast<uint8_t>(pattern ^ static_cast<uint8_t>(i));
      if (scratch[i] != expected) return false;
    }

    const uint8_t inverse = static_cast<uint8_t>(~pattern);
    for (size_t i = 0; i < sizeof(scratch); ++i) {
      scratch[i] = static_cast<uint8_t>(inverse ^ static_cast<uint8_t>(i));
    }
    for (size_t i = 0; i < sizeof(scratch); ++i) {
      const uint8_t expected =
          static_cast<uint8_t>(inverse ^ static_cast<uint8_t>(i));
      if (scratch[i] != expected) return false;
    }
  }
  return true;
}

uint8_t DigitalPinCount() {
  return static_cast<uint8_t>(NUM_DIGITAL_PINS);
}

bool HasHardwareSerial1() {
#if defined(HAVE_HWSERIAL1)
  return true;
#else
  return false;
#endif
}

size_t CopyBoardName(char* destination, size_t capacity) {
  if (destination == nullptr || capacity == 0U) return 0U;
#if defined(ARDUINO_AVR_MEGA2560) || defined(ARDUINO_AVR_MEGA)
  static const char board_name[] PROGMEM = "MEGA2560";
#elif defined(ARDUINO_AVR_YUN)
  static const char board_name[] PROGMEM = "YUN";
#elif defined(ARDUINO_AVR_LEONARDO)
  static const char board_name[] PROGMEM = "LEONARDO";
#elif defined(ARDUINO_AVR_UNO)
  static const char board_name[] PROGMEM = "UNO";
#else
  static const char board_name[] PROGMEM = "GENERIC";
#endif
  const size_t board_name_size = sizeof(board_name) - 1U;
  const size_t length = board_name_size < capacity - 1U
                            ? board_name_size
                            : capacity - 1U;
  for (size_t i = 0; i < length; ++i) {
    destination[i] = static_cast<char>(pgm_read_byte(&board_name[i]));
  }
  destination[length] = '\0';
  return length;
}

[[noreturn]] void EnterAtmega2560Bootloader() {
  *reinterpret_cast<volatile uint16_t*>(0x0800U) = 0x7777U;
  wdt_enable(WDTO_15MS);
  ::delay(20);
  __builtin_trap();
}

}  // namespace pw::platform::avr

#endif  // defined(__AVR__)
