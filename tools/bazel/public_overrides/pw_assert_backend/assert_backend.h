#pragma once

#ifdef __cplusplus
extern "C" {
#endif

void pw_assert_HandleFailure(void) __attribute__((noreturn));

#ifdef __cplusplus
}  // extern "C"
#endif

// The Bridge backend intentionally keeps PW_ASSERT failure handling minimal:
// enter the registered safe-state hook and then terminate via abort().
#define PW_ASSERT_HANDLE_FAILURE(expression) pw_assert_HandleFailure()
