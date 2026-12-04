// Copyright 2026 The Pigweed Authors
// SPDX-License-Identifier: Apache-2.0

#include <stdlib.h>

#include "pw_assert_backend/assert_backend.h"

// ArduinoCore-ESP32 uses Pigweed's low-level assert facade. The Nano ESP32
// backend terminates through newlib's abort(), which hands control to the
// ESP-IDF panic handler without introducing a pw_sys_io backend dependency.
// The Bridge installs its safe-state hook before enabling application services.
namespace {
using PanicHook = void (*)(void);
PanicHook g_panic_hook = nullptr;
}  // namespace

extern "C" void pw_assert_nano_esp32_SetPanicHook(PanicHook hook) {
  g_panic_hook = hook;
}

extern "C" void pw_assert_HandleFailure(void) {
  if (g_panic_hook != nullptr) {
    g_panic_hook();
  }
  abort();
}
