// File: pw_chrono_mcu/public/pw_chrono_mcu/system_clock_avr.h
#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/// Initializes AVR Timer0 for 1 ms periodic interrupts (CTC mode, prescaler 64 at 16 MHz).
/// If compiling under the Arduino framework, this is a no-op as Arduino already configures Timer0.
void pw_chrono_avr_InitTimer0(void);

#if defined(PW_CHRONO_AVR_TEST)
/// Advances the AVR clock by a deterministic number of milliseconds.
void pw_chrono_avr_StepMillis(uint32_t ms);
#endif

/// Returns the low 32 bits of the millisecond clock.
uint32_t pw_chrono_avr_GetMillis(void);

/// Returns the extended monotonic millisecond clock.
uint64_t pw_chrono_avr_GetMillis64(void);

#ifdef __cplusplus
}
#endif
