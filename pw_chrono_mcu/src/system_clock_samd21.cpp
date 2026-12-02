#include <stdint.h>

#include <Arduino.h>

#include "pw_chrono/system_clock.h"

namespace {

uint32_t g_last_millis = 0;
uint32_t g_epoch_high = 0;
bool g_initialized = false;

uint64_t ReadMonotonicMillis() {
  // millis() is a 32-bit SysTick-derived counter. Extend it while preserving
  // the caller's interrupt state so the read/update is atomic on Cortex-M0+.
  const uint32_t previous_primask = __get_PRIMASK();
  __disable_irq();

  const uint32_t current_millis = static_cast<uint32_t>(millis());
  if (!g_initialized) {
    g_last_millis = current_millis;
    g_initialized = true;
  } else if (current_millis < g_last_millis) {
    ++g_epoch_high;
  }
  g_last_millis = current_millis;

  const uint64_t extended =
      (static_cast<uint64_t>(g_epoch_high) << 32) | current_millis;

  __set_PRIMASK(previous_primask);
  return extended;
}

}  // namespace

namespace pw::chrono::backend {

int64_t GetSystemClockTickCount() {
  return static_cast<int64_t>(ReadMonotonicMillis());
}

}  // namespace pw::chrono::backend
