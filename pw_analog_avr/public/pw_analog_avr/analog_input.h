// File: pw_analog_avr/public/pw_analog_avr/analog_input.h
#pragma once

#include <stdint.h>

#if __has_include(<Arduino.h>)
#include <Arduino.h>
#endif

// Arduino.h exports function-like min/max macros. Keep them out of
// Pigweed and libstdc++ headers (numeric_limits::min/max, etc.) while
// preserving the Arduino API macros for downstream sketch code.
#pragma push_macro("min")
#pragma push_macro("max")
#undef min
#undef max

#include "pw_analog/analog_input.h"
#include "pw_chrono/system_clock.h"
#include "pw_result/result.h"

#pragma pop_macro("max")
#pragma pop_macro("min")

namespace pw::analog {

/// Arduino AnalogInput implementation over ::analogRead().
class ArduinoAnalogInput final : public AnalogInput {
 public:
  explicit constexpr ArduinoAnalogInput(uint8_t pin,
                                        int32_t max_sample = 1023)
      : pin_(pin), max_sample_(max_sample) {}

  Limits GetLimits() const override {
    return Limits{
        .min = 0,
        .max = max_sample_,
    };
  }

  Result<int32_t> TryReadUntil(
      pw::chrono::SystemClock::time_point /*deadline*/) override {
#if __has_include(<Arduino.h>)
    return static_cast<int32_t>(::analogRead(pin_));
#else
    return Status::Unimplemented();
#endif
  }

 private:
  uint8_t pin_;
  int32_t max_sample_;
};

}  // namespace pw::analog
