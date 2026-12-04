#include <stdint.h>

#include "esp_timer.h"
#include "pw_chrono/system_clock.h"

namespace pw::chrono::backend {

int64_t GetSystemClockTickCount() {
  // ESP-IDF's esp_timer is a 64-bit monotonic microsecond clock. Pigweed's
  // configured SystemClock period is one millisecond.
  return static_cast<int64_t>(esp_timer_get_time() / 1000);
}

}  // namespace pw::chrono::backend
