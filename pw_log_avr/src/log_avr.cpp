// File: pw_log_avr/src/log_avr.cpp
#include "pw_log_avr/log_avr.h"

#if defined(__AVR__)
#include <util/atomic.h>
#define PW_LOG_AVR_ATOMIC_BLOCK ATOMIC_BLOCK(ATOMIC_RESTORESTATE)
#else
// Host unit tests use the same state transitions in a single-threaded process.
#define PW_LOG_AVR_ATOMIC_BLOCK \
  for (bool _pw_once = true; _pw_once; _pw_once = false)
#endif

namespace {
pw_log_avr_LogSink g_log_sink = nullptr;
uint8_t g_min_log_level = 0U;
}

extern "C" {

void pw_log_avr_SetLogSink(pw_log_avr_LogSink sink) {
  PW_LOG_AVR_ATOMIC_BLOCK { g_log_sink = sink; }
}

void pw_log_avr_SetMinLevel(uint8_t min_level) {
  PW_LOG_AVR_ATOMIC_BLOCK { g_min_log_level = min_level; }
}

uint8_t pw_log_avr_GetMinLevel(void) {
  uint8_t min_level = 0U;
  PW_LOG_AVR_ATOMIC_BLOCK { min_level = g_min_log_level; }
  return min_level;
}

void pw_log_avr_HandleLog(uint8_t level, const uint8_t* log_data, size_t size) {
  pw_log_avr_LogSink sink = nullptr;
  uint8_t min_level = 0U;
  // Function pointers are wider than the AVR's atomic byte access. Snapshot
  // both values with interrupts masked, then invoke user code after restoring
  // the prior interrupt state so sinks never run inside the critical section.
  PW_LOG_AVR_ATOMIC_BLOCK {
    sink = g_log_sink;
    min_level = g_min_log_level;
  }
  if (sink != nullptr && level >= min_level) {
    sink(level, log_data, size);
  }
}

}  // extern "C"

#undef PW_LOG_AVR_ATOMIC_BLOCK
