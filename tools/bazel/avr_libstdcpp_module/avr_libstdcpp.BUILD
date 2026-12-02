load("@rules_cc//cc:defs.bzl", "cc_library")

package(default_visibility = ["//visibility:public"])

cc_library(
    name = "avr_libstdcpp",
    hdrs = glob(["gcc15/include/*", "gcc15/include/**/*"]),
    srcs = [
        "gcc15/src/functexcept.cc",
        "gcc15/src/hash_bytes.cc",
        "gcc15/src/math.cc",
    ],
    copts = [
        "-std=gnu++20",
        "-Os",
        "-ffunction-sections",
        "-fdata-sections",
        "-fno-exceptions",
        "-fno-rtti",
        "-fno-threadsafe-statics",
        "-fno-use-cxa-atexit",
    ],
    includes = ["gcc15/include"],
    target_compatible_with = ["@avr//avr/platform:cpu_avr"],
)
