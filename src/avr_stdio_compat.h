// AVR's freestanding avr-libstdcpp profile disables _GLIBCXX_USE_C99_STDIO,
// so <cstdio> does not re-export the C99 formatting functions into std.
// AVR libc provides the global symbols; this narrow compatibility shim exposes
// only the two functions required by upstream Pigweed pw_string formatting.
#pragma once

#include <cstdio>
#include <stdio.h>

namespace std {
using ::snprintf;
using ::vsnprintf;
}  // namespace std
