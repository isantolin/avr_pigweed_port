#pragma once

#ifdef __cplusplus
extern "C" {
#endif

// Installs a no-argument callback invoked immediately before abort() on a
// Pigweed assertion failure. The callback must not return into normal code.
void pw_assert_nano_esp32_SetPanicHook(void (*hook)(void));

#ifdef __cplusplus
}  // extern "C"
#endif
