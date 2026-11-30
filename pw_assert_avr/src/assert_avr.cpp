// File: pw_assert_avr/src/assert_avr.cpp
#include "pw_assert_avr/assert_avr.h"

#include <avr/interrupt.h>
#include <avr/io.h>
#include <avr/pgmspace.h>
#include <array>
#include <cstdint>

namespace {

pw_assert_avr_PanicHook g_panic_hook = nullptr;

#if !defined(ARDUINO) || defined(PW_ASSERT_AVR_ENABLE_UART_DIAGNOSTICS)
void TxChar(char c) {
#if defined(UDR0)
  while (!(UCSR0A & (1 << UDRE0))) {}
  UDR0 = static_cast<std::uint8_t>(c);
#elif defined(UDR1)
  while (!(UCSR1A & (1 << UDRE1))) {}
  UDR1 = static_cast<std::uint8_t>(c);
#else
  (void)c;
#endif
}

void TxString_P(const char* str) {
  if (str == nullptr) return;
  char c;
  while ((c = static_cast<char>(pgm_read_byte(str++))) != '\0') {
    TxChar(c);
  }
}

void TxStringRam(const char* str) {
  if (str == nullptr) return;
  while (*str != '\0') {
    TxChar(*str++);
  }
}

void TxInt(int value) {
  // Convert through the unsigned domain so INT_MIN is representable. Negating
  // INT_MIN in the signed domain is undefined behavior on both AVR and host.
  const bool negative = value < 0;
  unsigned int magnitude = static_cast<unsigned int>(value);
  if (negative) {
    magnitude = 0U - magnitude;
    TxChar('-');
  }

  std::array<char, sizeof(unsigned int) * 3U + 1U> buf{};
  std::size_t i = 0U;
  do {
    buf[i++] = static_cast<char>('0' + (magnitude % 10U));
    magnitude /= 10U;
  } while (magnitude != 0U);

  while (i > 0U) {
    TxChar(buf[--i]);
  }
}

const char kMsgHeader[] PROGMEM = "\r\n!!! [PW_ASSERT FAILED] ";
const char kFileSeparator[] PROGMEM = " : ";
const char kExpressionSeparator[] PROGMEM = " : ";
const char kMsgEnd[] PROGMEM = " !!!\r\n";
#endif  // raw UART diagnostics opt-in for Arduino

[[noreturn]] void HandleFailureImpl(const char* file,
                                    int line,
                                    const char* expression) {
  cli();

  if (g_panic_hook != nullptr) {
    g_panic_hook(line);
  }

#if !defined(ARDUINO) || defined(PW_ASSERT_AVR_ENABLE_UART_DIAGNOSTICS)
  // Bare-metal builds may use UART0 for diagnostics. Arduino builds must opt
  // in explicitly because the active HardwareSerial stream may carry HDLC.
  TxString_P(kMsgHeader);
  TxStringRam(file);
  TxString_P(kFileSeparator);
  TxInt(line);
  TxString_P(kExpressionSeparator);
  TxStringRam(expression);
  TxString_P(kMsgEnd);
#else
  // Diagnostics are intentionally disabled on Arduino to protect framed UART.
  (void)file;
  (void)expression;
#endif

  while (true) {
    __builtin_trap();
  }
}

}  // namespace

extern "C" {

void pw_assert_avr_SetPanicHook(pw_assert_avr_PanicHook hook) {
  g_panic_hook = hook;
}

void pw_assert_avr_HandleFailure(const char* file,
                                 int line,
                                 const char* expression) {
  HandleFailureImpl(file, line, expression);
}

[[noreturn]] void pw_assert_HandleFailure(void) {
  HandleFailureImpl(nullptr, 0, nullptr);
}

}  // extern "C"
