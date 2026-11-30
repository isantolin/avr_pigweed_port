// Deterministic host clock override for AVR backend regression tests.
#pragma once

#include <stdint.h>

extern "C" uint64_t pw_chrono_avr_GetMillis64(void);

namespace pw::chrono::backend {
inline int64_t GetSystemClockTickCount() {
  return static_cast<int64_t>(pw_chrono_avr_GetMillis64());
}
}  // namespace pw::chrono::backend
