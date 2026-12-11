#include <array>
#include <cstddef>
#include <cstdint>

#if defined(__AVR__)
#include <avr/interrupt.h>
#include "avr_uart_stream.h"
#include "pw_chrono_mcu/system_clock_avr.h"
#else
#include <iostream>
#endif

#include "pw_bytes/span.h"
#include "pw_stream/memory_stream.h"
#include "pw_transfer/cooperative_handler_registration.h"
#include "pw_transfer/handler.h"
#include "pw_transfer/transfer.h"

namespace {

std::array<std::byte, 32> transfer_chunk{};
std::array<std::byte, 96> transfer_encode{};
std::array<std::byte, 8> source_data{};

pw::transfer::Thread<1, 1> transfer_thread{
    pw::ByteSpan(transfer_chunk.data(), transfer_chunk.size()),
    pw::ByteSpan(transfer_encode.data(), transfer_encode.size())};

pw::transfer::TransferService transfer_service(transfer_thread, 64U);
pw::stream::MemoryReader source_reader{
    pw::ConstByteSpan(source_data.data(), source_data.size())};
pw::transfer::ReadOnlyHandler read_handler(0x1234U, source_reader);
pw::transfer::CooperativeHandlerRegistration registration;

void EmitPassMarker() {
#if defined(__AVR__)
  avr_port::ConfigureAvrUsart0(115200UL, /*enable_rx=*/false);
  constexpr char kMarker[] = "PW_TRANSFER_PRODUCTION_API_PASS\r\n";
  for (char c : kMarker) {
    if (c == '\0') break;
    while (!(UCSR0A & (1 << UDRE0))) {}
    UDR0 = static_cast<uint8_t>(c);
  }
  while (!(UCSR0A & (1 << TXC0))) {}
#else
  std::cout << "PW_TRANSFER_PRODUCTION_API_PASS\n";
#endif
}

}  // namespace

int main() {
#if defined(__AVR__)
  pw_chrono_avr_InitTimer0();
  sei();
#endif

  // Exercise the production target's public API only. This translation unit
  // deliberately does not define PW_TRANSFER_COOPERATIVE_TEST or use any
  // test-only queue inspection/injection method.
  if (!registration.Attach(read_handler, transfer_service, transfer_thread)) {
    return 1;
  }
  if (!registration.IsAttachedTo(transfer_service)) {
    return 2;
  }
  registration.Detach(read_handler);
  if (registration.IsAttached()) {
    return 3;
  }

  EmitPassMarker();
  return 0;
}
