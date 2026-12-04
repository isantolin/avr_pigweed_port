load("@rules_cc//cc:defs.bzl", "cc_library")

package(default_visibility = ["//visibility:public"])

# Official Arduino hardware-independent API. Keep the upstream include layout
# intact: core headers include both "api/ArduinoAPI.h" and sibling headers.
cc_library(
    name = "arduino_core_api",
    srcs = glob(["api/**/*.cpp"], allow_empty = True),
    hdrs = glob(["api/**/*.h", "api/**/*.hpp"], allow_empty = True),
    includes = [".", "api", "api/deprecated", "api/deprecated-avr-comp"],
    copts = ["-std=gnu++20", "-fno-exceptions", "-fno-rtti"],
)
