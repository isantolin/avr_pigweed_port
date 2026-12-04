#pragma once

#include "pw_assert_backend/assert_backend.h"

// Route every rich PW_CHECK/PW_CRASH failure through the same low-level
// handler as PW_ASSERT so the Bridge safe-state hook always runs before abort.
#define PW_HANDLE_CRASH(...) pw_assert_HandleFailure()
#define PW_HANDLE_ASSERT_FAILURE(condition_string, ...) \
  pw_assert_HandleFailure()
#define PW_HANDLE_ASSERT_BINARY_COMPARE_FAILURE( \
    arg_a_str, arg_a_val, comparison_op_str, arg_b_str, arg_b_val, type_fmt, ...) \
  pw_assert_HandleFailure()
