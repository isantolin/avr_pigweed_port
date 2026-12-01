// File: src/avr_uart_stream.h
#pragma once

#include <stddef.h>
#include <stdint.h>

#if defined(__AVR__)
#include <avr/io.h>

#include "pw_bytes/span.h"
#include "pw_status/status.h"
#include "pw_status/status_with_size.h"
#include "pw_stream/stream.h"
#endif

namespace avr_port {

struct AvrUartBaudConfig {
  uint16_t ubrr;
  bool use_u2x;
};

/// Computes AVR USART UBRRn and U2Xn settings matching Arduino HardwareSerial.
/// At 16 MHz and 115200 bps, 16x mode truncates to UBRR=7 (+8.5% baud error),
/// whereas U2X=1 selects UBRR=16 (+2.1% error, within 8N1 tolerance).
constexpr AvrUartBaudConfig ComputeAvrUartBaud(uint32_t f_cpu_hz,
                                               uint32_t baud_rate) {
  if (baud_rate == 0U || (f_cpu_hz / 4UL) < baud_rate) {
    return AvrUartBaudConfig{0U, true};
  }
  uint32_t ubrr = ((f_cpu_hz / 4UL / baud_rate) - 1UL) / 2UL;
  bool use_u2x = true;
  if (((f_cpu_hz == 16000000UL) && (baud_rate == 57600UL)) || (ubrr > 4095UL)) {
    use_u2x = false;
    ubrr = ((f_cpu_hz / 8UL) >= baud_rate)
               ? (((f_cpu_hz / 8UL / baud_rate) - 1UL) / 2UL)
               : 0UL;
    if (ubrr > 4095UL) {
      ubrr = 4095UL;
    }
  }
  return AvrUartBaudConfig{static_cast<uint16_t>(ubrr), use_u2x};
}

#if defined(__AVR__)

#if defined(UDR0)
inline void ConfigureAvrUsart0(uint32_t baud_rate, bool enable_rx = true) {
  const AvrUartBaudConfig cfg = ComputeAvrUartBaud(F_CPU, baud_rate);
  // Preserve read-only UDRE0 so SimAVR keeps its reset-ready TX state while
  // explicitly programming U2X0 and clearing MPCM0 / error bits on silicon.
  UCSR0A = static_cast<uint8_t>((UCSR0A & (1U << UDRE0)) |
                                (cfg.use_u2x ? (1U << U2X0) : 0U));
  UBRR0H = static_cast<uint8_t>(cfg.ubrr >> 8);
  UBRR0L = static_cast<uint8_t>(cfg.ubrr & 0xFFU);
  UCSR0C = static_cast<uint8_t>((1U << UCSZ01) | (1U << UCSZ00));
  UCSR0B = static_cast<uint8_t>((enable_rx ? (1U << RXEN0) : 0U) |
                                (1U << TXEN0));
}
#endif

#if defined(UDR1) || defined(__AVR_ATmega2560__)
inline void ConfigureAvrUsart1(uint32_t baud_rate, bool enable_rx = true) {
  const AvrUartBaudConfig cfg = ComputeAvrUartBaud(F_CPU, baud_rate);
  UCSR1A = static_cast<uint8_t>((UCSR1A & (1U << UDRE1)) |
                                (cfg.use_u2x ? (1U << U2X1) : 0U));
  UBRR1H = static_cast<uint8_t>(cfg.ubrr >> 8);
  UBRR1L = static_cast<uint8_t>(cfg.ubrr & 0xFFU);
  UCSR1C = static_cast<uint8_t>((1U << UCSZ11) | (1U << UCSZ10));
  UCSR1B = static_cast<uint8_t>((enable_rx ? (1U << RXEN1) : 0U) |
                                (1U << TXEN1));
}
#endif

enum class UartPort : uint8_t {
  kUsart0 = 0,
#if defined(UDR1) || defined(__AVR_ATmega2560__)
  kUsart1 = 1,
#endif
};

/// Hardware UART stream for bare-metal AVR and simavr simulation.
/// Supports both USART0 (standard) and USART1 (Mega2560 communicating with OpenWrt).
class AvrUartStream final : public pw::stream::NonSeekableReaderWriter {
 public:
  explicit AvrUartStream(uint32_t baud_rate, UartPort port = UartPort::kUsart0)
      : port_(port) {
#if defined(UDR1) || defined(__AVR_ATmega2560__)
    if (port_ == UartPort::kUsart1) {
      ConfigureAvrUsart1(baud_rate, /*enable_rx=*/true);
      return;
    }
#endif

#if defined(UDR0)
    ConfigureAvrUsart0(baud_rate, /*enable_rx=*/true);
#endif
  }

 private:
  pw::Status DoWrite(pw::ConstByteSpan data) override {
    for (const std::byte b : data) {
#if defined(UDR1) || defined(__AVR_ATmega2560__)
      if (port_ == UartPort::kUsart1) {
        while (!(UCSR1A & (1 << UDRE1))) {}
        UDR1 = static_cast<uint8_t>(b);
        continue;
      }
#endif
#if defined(UDR0)
      while (!(UCSR0A & (1 << UDRE0))) {}
      UDR0 = static_cast<uint8_t>(b);
#endif
    }
    return pw::OkStatus();
  }

  pw::StatusWithSize DoRead(pw::ByteSpan destination) override {
    if (destination.empty()) {
      return pw::StatusWithSize(0);
    }
#if defined(UDR1) || defined(__AVR_ATmega2560__)
    if (port_ == UartPort::kUsart1) {
      if (!(UCSR1A & (1 << RXC1))) {
        return pw::StatusWithSize::ResourceExhausted();
      }
      destination[0] = static_cast<std::byte>(UDR1);
      return pw::StatusWithSize(1);
    }
#endif
#if defined(UDR0)
    if (!(UCSR0A & (1 << RXC0))) {
      return pw::StatusWithSize::ResourceExhausted();
    }
    destination[0] = static_cast<std::byte>(UDR0);
    return pw::StatusWithSize(1);
#else
    return pw::StatusWithSize::ResourceExhausted();
#endif
  }

  UartPort port_;
};

#endif  // defined(__AVR__)

}  // namespace avr_port
