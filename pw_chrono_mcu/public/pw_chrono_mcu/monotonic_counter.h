#pragma once

#include <stdint.h>

namespace pw::chrono::mcu {

/// Extends a sampled 32-bit millisecond counter to a monotonic 64-bit value.
///
/// The caller must serialize Update() and sample the source at least once per
/// 32-bit wrap. The MCU clock backends provide that serialization.
class Counter32Extender {
 public:
  uint64_t Update(uint32_t current) {
    if (!initialized_) {
      last_ = current;
      initialized_ = true;
    } else if (current < last_) {
      ++epoch_high_;
    }
    last_ = current;
    return (static_cast<uint64_t>(epoch_high_) << 32) | current;
  }

 private:
  uint32_t last_ = 0;
  uint32_t epoch_high_ = 0;
  bool initialized_ = false;
};

}  // namespace pw::chrono::mcu
