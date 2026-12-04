// Copyright 2026 The Pigweed Authors
// SPDX-License-Identifier: Apache-2.0

#include <stdlib.h>

#include "pw_assert_backend/assert_backend.h"

// ArduinoCore-ESP32 uses Pigweed's low-level assert facade. The Nano ESP32
// backend terminates through newlib's abort(), which hands control to the
// ESP-IDF panic handler without introducing a pw_sys_io backend dependency.
extern "C" void pw_assert_HandleFailure(void) {
  abort();
}
