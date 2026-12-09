// File: pw_stream_avr/public/pw_stream_avr/arduino_stream.h
#pragma once

#include <stddef.h>
#include <stdint.h>

#if __has_include(<Arduino.h>) && __has_include(<Stream.h>)
#include <Arduino.h>
#include <Stream.h>

// Arduino.h exports function-like min/max macros. Keep them out of
// Pigweed and libstdc++ headers (numeric_limits::min/max, etc.) while
// preserving the Arduino API macros for downstream sketch code.
#pragma push_macro("min")
#pragma push_macro("max")
#undef min
#undef max

#include "pw_bytes/span.h"
#include "pw_status/status.h"
#include "pw_status/status_with_size.h"
#include "pw_stream/stream.h"

#pragma pop_macro("max")
#pragma pop_macro("min")

namespace avr_port {

/// Adapts an Arduino Stream (including HardwareSerial) to Pigweed's
/// non-seekable reader/writer interface without allocating or buffering.
class ArduinoStream final : public pw::stream::NonSeekableReaderWriter {
 public:
  constexpr ArduinoStream() = default;
  explicit constexpr ArduinoStream(::Stream& stream) : stream_(&stream) {}
  explicit constexpr ArduinoStream(::Stream* stream) : stream_(stream) {}

  void setStream(::Stream* stream) { stream_ = stream; }
  void setStream(::Stream& stream) { stream_ = &stream; }

 private:
  pw::Status DoWrite(pw::ConstByteSpan data) override {
    if (stream_ == nullptr || data.empty()) {
      return pw::OkStatus();
    }
    const size_t written = stream_->write(
        reinterpret_cast<const uint8_t*>(data.data()), data.size());
    return written == data.size() ? pw::OkStatus()
                                  : pw::Status::ResourceExhausted();
  }

  pw::StatusWithSize DoRead(pw::ByteSpan destination) override {
    if (stream_ == nullptr || destination.empty()) {
      return pw::StatusWithSize(0);
    }
    size_t bytes_read = 0;
    while (bytes_read < destination.size() && stream_->available() > 0) {
      const int value = stream_->read();
      if (value < 0) {
        break;
      }
      destination[bytes_read++] =
          static_cast<pw::ByteSpan::element_type>(value);
    }
    return bytes_read == 0
               ? pw::StatusWithSize::ResourceExhausted()
               : pw::StatusWithSize(bytes_read);
  }

  ::Stream* stream_ = nullptr;
};

}  // namespace avr_port
#endif  // Arduino Stream headers are available
