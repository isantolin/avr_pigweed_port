#include <Arduino.h>

// Real MKR WiFi 1010 application entry points. ArduinoCore-SAMD supplies
// Reset_Handler, CMSIS system initialization, USB CDC, init(), and main().
void setup() {
  pinMode(LED_BUILTIN, OUTPUT);
  SerialUSB.begin(115200);
  SerialUSB.println("Pigweed SAMD21 firmware ready");
}

void loop() {
  static uint32_t next_report_ms = 0;
  static bool led_state = false;
  const uint32_t now = millis();

  if (static_cast<int32_t>(now - next_report_ms) >= 0) {
    next_report_ms = now + 1000;
    led_state = !led_state;
    digitalWrite(LED_BUILTIN, led_state ? HIGH : LOW);
    SerialUSB.println("SAMD21 heartbeat");
  }
}
