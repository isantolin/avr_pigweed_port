#include <Arduino.h>

#include <array>
#include <cstddef>
#include <cstdint>

#include "pw_bytes/span.h"
#include "pw_chrono/system_clock.h"
#include "pw_chrono/system_timer.h"
#include "pw_chrono_cooperative/system_timer.h"
#include "pw_status/status.h"
#include "pw_varint/varint.h"

namespace {

using Clock = pw::chrono::SystemClock;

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

pw::chrono::SystemTimer* g_telemetry_timer = nullptr;
bool g_led_state = false;

void OnTelemetryDeadline(Clock::time_point) {
  g_led_state = !g_led_state;
  digitalWrite(LED_BUILTIN, g_led_state ? HIGH : LOW);

  const uint32_t uptime_ms = static_cast<uint32_t>(
      Clock::now().time_since_epoch().count());
  const pw::Status status = EmitTelemetry(uptime_ms);
  if (!status.ok()) {
    SerialUSB.println("Pigweed telemetry encoding failed");
  }

  // Re-arming inside a callback is deferred until the next cooperative poll.
  g_telemetry_timer->InvokeAfter(Clock::duration(1000));
}

}  // namespace

// The upstream Arduino core owns startup and the main event loop. Pigweed's
// native SystemClock and shared cooperative SystemTimer drive telemetry.
void setup() {
  pinMode(LED_BUILTIN, OUTPUT);
  SerialUSB.begin(115200);
  SerialUSB.println("Pigweed firmware ready");

  static pw::chrono::SystemTimer telemetry_timer(&OnTelemetryDeadline);
  g_telemetry_timer = &telemetry_timer;
  telemetry_timer.InvokeAfter(Clock::duration(1000));
}

void loop() {
  (void)pw::chrono::cooperative::PollSystemTimers();
  delay(1);
}
