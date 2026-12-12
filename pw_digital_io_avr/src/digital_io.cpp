// File: pw_digital_io_avr/src/digital_io.cpp
#include "pw_digital_io_avr/digital_io.h"

#if __has_include(<Arduino.h>)

namespace pw::digital_io {
namespace {

void ConfigureInputPin(uint8_t pin, bool pullup) {
  ::pinMode(pin, pullup ? INPUT_PULLUP : INPUT);
}

void WritePinState(uint8_t pin, State state) {
  ::digitalWrite(pin, (state == State::kActive) ? HIGH : LOW);
}

void ConfigureOutputPin(uint8_t pin, State initial_state) {
  ::pinMode(pin, OUTPUT);
  WritePinState(pin, initial_state);
}

Result<State> ReadPinState(uint8_t pin, bool enabled) {
  if (!enabled) {
    return Status::FailedPrecondition();
  }
  return (::digitalRead(pin) == HIGH) ? State::kActive : State::kInactive;
}

}  // namespace

Status ArduinoDigitalIn::DoEnable(bool enable) {
  if (configure_pin_) {
    ConfigureInputPin(pin_, enable && pullup_);
  }
  enabled_ = enable;
  return OkStatus();
}

Result<State> ArduinoDigitalIn::DoGetState() {
  return ReadPinState(pin_, enabled_);
}

Status ArduinoDigitalOut::DoEnable(bool enable) {
  if (enable) {
    if (!enabled_) {
      ConfigureOutputPin(pin_, initial_state_);
      enabled_ = true;
    }
  } else {
    ConfigureInputPin(pin_, false);
    enabled_ = false;
  }
  return OkStatus();
}

Status ArduinoDigitalOut::DoSetState(State state) {
  if (!enabled_) {
    return Status::FailedPrecondition();
  }
  WritePinState(pin_, state);
  return OkStatus();
}

Status ArduinoDigitalInOut::DoEnable(bool enable) {
  if (configure_pin_) {
    if (enable) {
      if (!enabled_) {
        ConfigureOutputPin(pin_, initial_state_);
      }
    } else {
      ConfigureInputPin(pin_, pullup_);
    }
  }
  enabled_ = enable;
  return OkStatus();
}

Result<State> ArduinoDigitalInOut::DoGetState() {
  return ReadPinState(pin_, enabled_);
}

Status ArduinoDigitalInOut::DoSetState(State state) {
  if (!enabled_) {
    return Status::FailedPrecondition();
  }
  if (configure_pin_) {
    ::pinMode(pin_, OUTPUT);
  }
  WritePinState(pin_, state);
  return OkStatus();
}

}  // namespace pw::digital_io

#endif
