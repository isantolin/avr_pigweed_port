// File: pw_chrono_mcu/src/system_clock_avr.cpp
#include "pw_chrono_mcu/system_clock_avr.h"
#include "pw_chrono_mcu/monotonic_counter.h"

#include <stdint.h>

#if defined(ARDUINO)
#include <Arduino.h>
#elif defined(__AVR__)
#include <avr/interrupt.h>
#include <avr/io.h>
#endif

#if defined(__AVR__)
#include <util/atomic.h>
#define PW_CHRONO_AVR_ATOMIC_BLOCK ATOMIC_BLOCK(ATOMIC_RESTORESTATE)
#else
// Host deterministic tests exercise the same Arduino millis() rollover logic
// without AVR interrupt registers.
#define PW_CHRONO_AVR_ATOMIC_BLOCK for (bool _pw_once = true; _pw_once; _pw_once = false)
#endif

namespace {

#if !defined(ARDUINO)
volatile uint32_t g_system_clock_millis = 0;
volatile uint32_t g_system_clock_epoch_high = 0;
#endif

#if defined(ARDUINO)
pw::chrono::mcu::Counter32Extender g_arduino_millis_counter;
#if defined(PW_CHRONO_AVR_TEST)
volatile uint64_t g_arduino_clock_offset_ms = 0;
#endif
#endif

}  // namespace

#if !defined(ARDUINO)
#if defined(__AVR_ATmega328P__) || defined(__AVR_ATmega2560__)
ISR(TIMER0_COMPA_vect) {
  g_system_clock_millis = g_system_clock_millis + 1U;
  if (g_system_clock_millis == 0U) {
    g_system_clock_epoch_high = g_system_clock_epoch_high + 1U;
  }
}
#endif
#endif

extern "C" {

void pw_chrono_avr_InitTimer0(void) {
#if defined(ARDUINO)
  // Arduino Core initializes Timer0 for millis() and micros().
#else
#if defined(__AVR_ATmega328P__) || defined(__AVR_ATmega2560__)
  // Timer0 CTC mode, prescaler 64: 250 ticks at 16 MHz produce 1 ms.
  TCCR0A = (1 << WGM01);
  OCR0A = 249;
  TIMSK0 |= (1 << OCIE0A);
  TCCR0B = (1 << CS01) | (1 << CS00);
#endif
#endif
}

#if defined(PW_CHRONO_AVR_TEST)
void pw_chrono_avr_StepMillis(uint32_t ms) {
  PW_CHRONO_AVR_ATOMIC_BLOCK {
#if defined(ARDUINO)
    g_arduino_clock_offset_ms = g_arduino_clock_offset_ms + ms;
#else
    const uint64_t current =
        (static_cast<uint64_t>(g_system_clock_epoch_high) << 32) |
        g_system_clock_millis;
    const uint64_t advanced = current + ms;
    g_system_clock_epoch_high = static_cast<uint32_t>(advanced >> 32);
    g_system_clock_millis = static_cast<uint32_t>(advanced);
#endif
  }
}

#endif

uint64_t pw_chrono_avr_GetMillis64(void) {
  uint64_t current_ms = 0;
#if defined(ARDUINO)
  PW_CHRONO_AVR_ATOMIC_BLOCK {
    const uint32_t raw_millis = static_cast<uint32_t>(millis());
    // Extend the sampled 32-bit Arduino millis() counter across rollover.
    current_ms = g_arduino_millis_counter.Update(raw_millis)
#if defined(PW_CHRONO_AVR_TEST)
                  + g_arduino_clock_offset_ms
#endif
        ;
  }
#else
  PW_CHRONO_AVR_ATOMIC_BLOCK {
    current_ms =
        (static_cast<uint64_t>(g_system_clock_epoch_high) << 32) |
        g_system_clock_millis;
  }
#endif
  return current_ms;
}

uint32_t pw_chrono_avr_GetMillis(void) {
  return static_cast<uint32_t>(pw_chrono_avr_GetMillis64());
}

}  // extern "C"

namespace pw::chrono::backend {

int64_t GetSystemClockTickCount() {
  return static_cast<int64_t>(pw_chrono_avr_GetMillis64());
}

}  // namespace pw::chrono::backend

#undef PW_CHRONO_AVR_ATOMIC_BLOCK
