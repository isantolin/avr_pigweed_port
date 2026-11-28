// File: pw_chrono_avr/public/pw_chrono_avr/system_timer.h
#pragma once

#include <stddef.h>

#include "pw_function/function.h"
#include "pw_chrono/system_timer.h"

namespace pw::chrono::avr {

/// Runs expired upstream pw::chrono::SystemTimer callbacks.
///
/// Call this regularly from the single cooperative owner loop. Callbacks run
/// synchronously in that loop, never in Timer0's interrupt context. This
/// backend is deliberately not a threaded or ISR-dispatching timer backend.
size_t PollSystemTimers();

}  // namespace pw::chrono::avr
