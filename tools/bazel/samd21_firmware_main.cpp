#include <Arduino.h>

#include <array>
#include <cstddef>
#include <cstdint>

#include "pw_bytes/span.h"
#include "pw_status/status.h"
#include "pw_varint/varint.h"

namespace {

pw::Status EmitTelemetry(uint32_t uptime_ms) {
  std::array<std::byte, pw::varint::kMaxVarint32SizeBytes> payload{};
  const size_t encoded_size =
      pw::varint::Encode(uptime_ms, pw::ByteSpan(payload.data(), payload.size()));
  if (encoded_size == 0U) {
    return pw::Status::ResourceExhausted();
  }
  SerialUSB.write(reinterpret_cast<const uint8_t*>(payload.data()), encoded_size);
  return pw::OkStatus();
}

}  // namespace

// The upstream Arduino core owns startup, clock initialization and the main
// event loop. This sketch exercises Pigweed varint/status on the real MCU.
void setup() {
  pinMode(LED_BUILTIN, OUTPUT);
  SerialUSB.begin(115200);
  SerialUSB.println("Pigweed firmware ready");
}

void loop() {
  static bool led_state = false;
  led_state = !led_state;
  digitalWrite(LED_BUILTIN, led_state ? HIGH : LOW);
  const pw::Status status = EmitTelemetry(millis());
  if (!status.ok()) {
    SerialUSB.println("Pigweed telemetry encoding failed");
  }
  delay(1000);
}
