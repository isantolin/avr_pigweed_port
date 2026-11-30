load("@rules_cc//cc:defs.bzl", "cc_library")

package(default_visibility = ["//visibility:public"])

cc_library(
    name = "pw_ring_buffer",
    srcs = ["prefixed_entry_ring_buffer.cc"],
    hdrs = glob(["public/**/*.h"]),
    includes = ["public"],
    deps = [
        "@pigweed//pw_assert:assert",
        "@pigweed//pw_assert:check",
        "@pigweed//pw_result",
        "@pigweed//pw_span",
        "@pigweed//pw_status",
        "@pigweed//pw_varint",
        "@pigweed//pw_function",
        "@pigweed//pw_containers:intrusive_list",
    ],
)
