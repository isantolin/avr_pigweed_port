// Copyright 2026
// Inline implementation of the upstream Pigweed SystemTimer facade.
#pragma once

#include <utility>

#include "pw_chrono/system_timer.h"
#include "pw_chrono_backend/system_timer_native.h"

namespace pw::chrono {

inline SystemTimer::SystemTimer(ExpiryCallback&& callback) : native_type_{} {
  native_type_.user_callback = std::move(callback);
  backend::RegisterSystemTimer(native_type_);
}

inline SystemTimer::~SystemTimer() {
  backend::UnregisterSystemTimer(native_type_);
}

inline void SystemTimer::InvokeAfter(SystemClock::duration delay) {
  InvokeAt(SystemClock::TimePointAfterAtLeast(delay));
}

inline void SystemTimer::InvokeAt(SystemClock::time_point timestamp) {
  backend::ScheduleSystemTimer(native_type_, timestamp);
}

inline void SystemTimer::Cancel() {
  backend::CancelSystemTimer(native_type_);
}

inline SystemTimer::native_handle_type SystemTimer::native_handle() {
  return native_type_;
}

}  // namespace pw::chrono
