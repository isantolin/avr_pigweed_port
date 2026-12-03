// File: src/main.cpp
#include <avr/io.h>
#include <avr/interrupt.h>
#include <util/delay.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>

#include "avr_uart_stream.h"
#include "pw_bytes/span.h"
#include "pw_chrono/system_clock.h"
#include "pw_chrono/system_timer.h"
#include "pw_chrono_avr/system_clock_avr.h"
#include "pw_chrono_cooperative/system_timer.h"
#include "pw_hdlc/encoder.h"
#include "pw_result/result.h"
#include "pw_span/span.h"
#include "pw_status/status.h"
#include "pw_status/try.h"
#include "pw_varint/varint.h"

namespace {

constexpr std::uint8_t kTelemetryHdlcAddress = 1;
constexpr std::size_t kMaxTelemetryPayloadBytes = 16;

pw::chrono::SystemTimer* g_heartbeat_timer = nullptr;

void OnHeartbeatExpiry(pw::chrono::SystemClock::time_point) {
  PORTB ^= (1 << PORTB7);
  g_heartbeat_timer->InvokeAfter(pw::chrono::SystemClock::duration(500));
}

void InitAdc() {
  // AVcc reference (5V) and default ADC0 channel selected
  ADMUX = (1 << REFS0);
  // Enable ADC with prescaler of 128 (16 MHz / 128 = 125 kHz)
  ADCSRA = (1 << ADEN) | (1 << ADPS2) | (1 << ADPS1) | (1 << ADPS0);
}

// Reads channel ADC0 and returns a pw::Result<std::uint16_t> without using
// exceptions.
pw::Result<std::uint16_t> ReadAdcChannel0() {
  ADCSRA |= (1 << ADSC);
  while (ADCSRA & (1 << ADSC)) {
    // Wait for conversion completion
  }
  const std::uint16_t value = ADC;
  if (value > 1023U) {
    return pw::Status::OutOfRange();
  }
  return value;
}

// Packs sequence number and ADC reading using pw::varint into a fixed buffer
pw::Result<std::size_t> BuildTelemetryPayload(
    std::uint16_t sequence, pw::ByteSpan payload) {
  std::uint16_t adc_sample{};
  PW_TRY_ASSIGN(adc_sample, ReadAdcChannel0());

  std::array<std::byte, pw::varint::kMaxVarint32SizeBytes> varint_buf{};
  std::size_t offset = 0;

  // Encode sequence number
  const std::size_t seq_len = pw::varint::Encode(
      sequence, pw::ByteSpan(varint_buf.data(), varint_buf.size()));
  if (offset + seq_len > payload.size()) {
    return pw::Status::ResourceExhausted();
  }
  std::copy_n(varint_buf.data(), seq_len, payload.data() + offset);
  offset += seq_len;

  // Encode ADC value
  const std::size_t adc_len = pw::varint::Encode(
      adc_sample, pw::ByteSpan(varint_buf.data(), varint_buf.size()));
  if (offset + adc_len > payload.size()) {
    return pw::Status::ResourceExhausted();
  }
  std::copy_n(varint_buf.data(), adc_len, payload.data() + offset);
  offset += adc_len;

  return offset;
}

}  // namespace

int main() {
  // Configure pin PB7 (built-in LED on Arduino Mega 2560 / ATmega2560) as output
  DDRB |= (1 << DDB7);
  InitAdc();
  pw_chrono_avr_InitTimer0();
  sei();

  static pw::chrono::SystemTimer heartbeat_timer(&OnHeartbeatExpiry);
  g_heartbeat_timer = &heartbeat_timer;
  heartbeat_timer.InvokeAfter(pw::chrono::SystemClock::duration(500));

  avr_port::AvrUartStream serial_stream(115200);
  std::array<std::byte, kMaxTelemetryPayloadBytes> packet_payload{};
  std::uint16_t sequence_counter = 0;

  for (;;) {
    const pw::Result<std::size_t> payload_len = BuildTelemetryPayload(
        sequence_counter++,
        pw::ByteSpan(packet_payload.data(), packet_payload.size()));
    if (payload_len.ok()) {
      const pw::ConstByteSpan payload_span(packet_payload.data(),
                                           payload_len.value());

      // Send HDLC frame with address 1 and CRC-32 checksum
      if (pw::hdlc::WriteUIFrame(
              kTelemetryHdlcAddress, payload_span, serial_stream)
              .ok()) {
      }
    }
    // Keep cooperative SystemTimer deadlines serviced while preserving the
    // existing 500 ms telemetry cadence.
    for (uint16_t elapsed_ms = 0U; elapsed_ms < 500U; ++elapsed_ms) {
      (void)pw::chrono::cooperative::PollSystemTimers();
      _delay_ms(1);
    }
  }

  return 0;
}
