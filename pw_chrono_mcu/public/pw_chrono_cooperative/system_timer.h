#pragma once

#include <stddef.h>

namespace pw::chrono::cooperative {

/// Dispatches expired Pigweed SystemTimer callbacks from the cooperative
/// owner loop. Call regularly; callbacks never run in interrupt context.
size_t PollSystemTimers();

}  // namespace pw::chrono::cooperative
