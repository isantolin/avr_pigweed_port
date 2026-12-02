#include <Arduino.h>

// ArduinoCore-ESP32 owns app_main(), initializes ESP-IDF/FreeRTOS and
// launches setup()/loop() on the configured Arduino task.
void setup() {
  pinMode(LED_BUILTIN, OUTPUT);
  Serial.begin(115200);
  Serial.println("Pigweed ESP32-S3 firmware ready");
}

void loop() {
  static bool led_state = false;
  led_state = !led_state;
  digitalWrite(LED_BUILTIN, led_state ? HIGH : LOW);
  Serial.printf("ESP32-S3 heartbeat at %lu ms\\n",
                static_cast<unsigned long>(millis()));
  delay(1000);
}
