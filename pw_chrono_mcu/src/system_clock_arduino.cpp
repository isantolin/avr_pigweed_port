// Monotonic 64-bit millisecond SystemClock backend backed by Arduino millis()
// for bare-metal Arduino cores (AVR and ARM Cortex-M).
//
// Arduino millis() returns a 32-bit unsigned millisecond counter that wraps
// every ~49.7 days. Tracking wrap-arounds via Counter32Extender under an
// interrupt-masked critical section preserves the pw_chrono SystemClock
// monotonicity and IRQ-safety contracts across rollovers.
#include "pw_chrono/system_clock.h"
#include "pw_chrono_mcu/monotonic_counter.h"

#include <cstdint>

#if defined(__AVR__)
#include <util/atomic.h>
#endif

extern "C" unsigned long millis(void);

namespace pw::chrono::backend {
namespace {

#if defined(__arm__) || defined(__thumb__)
class InterruptGuard {
 public:
  InterruptGuard() {
    __asm__ volatile("mrs %0, primask\n\tcpsid i"
                     : "=r"(primask_)
                     :
                     : "memory");
  }
  ~InterruptGuard() {
    __asm__ volatile("msr primask, %0" : : "r"(primask_) : "memory");
  }

  InterruptGuard(const InterruptGuard&) = delete;
  InterruptGuard& operator=(const InterruptGuard&) = delete;

 private:
  uint32_t primask_ = 0;
};
#endif

pw::chrono::mcu::Counter32Extender g_arduino_millis_counter;

}  // namespace

int64_t GetSystemClockTickCount() {
  uint64_t extended_ms = 0;
#if defined(__AVR__)
  ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
    extended_ms = g_arduino_millis_counter.Update(static_cast<uint32_t>(millis()));
  }
#else
#if defined(__arm__) || defined(__thumb__)
  InterruptGuard guard;
#endif
  extended_ms = g_arduino_millis_counter.Update(static_cast<uint32_t>(millis()));
#endif
  return static_cast<int64_t>(extended_ms);
}

}  // namespace pw::chrono::backend
