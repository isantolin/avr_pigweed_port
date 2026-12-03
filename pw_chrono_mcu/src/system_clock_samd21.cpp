#include <stdint.h>

#include <Arduino.h>

#include "pw_chrono/system_clock.h"
#include "pw_chrono_mcu/monotonic_counter.h"

namespace {

pw::chrono::mcu::Counter32Extender g_millis_counter;

uint64_t ReadMonotonicMillis() {
  // millis() is a 32-bit SysTick-derived counter. Extend it while preserving
  // the caller's interrupt state so the read/update is atomic on Cortex-M0+.
  const uint32_t previous_primask = __get_PRIMASK();
  __disable_irq();

  const uint32_t current_millis = static_cast<uint32_t>(millis());
  const uint64_t extended = g_millis_counter.Update(current_millis);

  __set_PRIMASK(previous_primask);
  return extended;
}

}  // namespace

namespace pw::chrono::backend {

int64_t GetSystemClockTickCount() {
  return static_cast<int64_t>(ReadMonotonicMillis());
}

}  // namespace pw::chrono::backend
