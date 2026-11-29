// File: pw_log_avr/src/log_avr.cpp
#include "pw_log_avr/log_avr.h"

namespace {
pw_log_avr_LogSink g_log_sink = nullptr;
uint8_t g_min_log_level = 0U;
}

extern "C" {

void pw_log_avr_SetLogSink(pw_log_avr_LogSink sink) {
  g_log_sink = sink;
}

void pw_log_avr_SetMinLevel(uint8_t min_level) {
  g_min_log_level = min_level;
}

uint8_t pw_log_avr_GetMinLevel(void) {
  return g_min_log_level;
}

void pw_log_avr_HandleLog(uint8_t level, const uint8_t* log_data, size_t size) {
  if (g_log_sink != nullptr && level >= g_min_log_level) {
    g_log_sink(level, log_data, size);
  }
}

}  // extern "C"
