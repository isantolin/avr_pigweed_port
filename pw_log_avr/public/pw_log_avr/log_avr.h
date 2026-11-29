// File: pw_log_avr/public/pw_log_avr/log_avr.h
#pragma once

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef void (*pw_log_avr_LogSink)(uint8_t level, const uint8_t* log_data, size_t size);

/// Sets a custom log sink to route tokenized log packets (e.g. over HDLC channel 1 to OpenWrt daemon).
void pw_log_avr_SetLogSink(pw_log_avr_LogSink sink);

/// Sets the minimum upstream log level forwarded to the sink.
/// The level uses the numeric ordering supplied by pw_log (higher is more severe).
/// The default is zero, which preserves the previous behavior and forwards all levels.
void pw_log_avr_SetMinLevel(uint8_t min_level);

/// Returns the currently configured minimum forwarded log level.
uint8_t pw_log_avr_GetMinLevel(void);

/// Default handler invoked by PW_LOG. Delivers tokenized bytes to the active sink.
void pw_log_avr_HandleLog(uint8_t level, const uint8_t* log_data, size_t size);

#ifdef __cplusplus
}
#endif
