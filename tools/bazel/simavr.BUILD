load("@rules_cc//cc:defs.bzl", "cc_library")

package(default_visibility = ["//visibility:public"])

# Build the pinned upstream SimAVR sources for the only MCU supported by this
# port. The core registry headers are patched to contain ATmega2560 only.
cc_library(
    name = "simavr",
    srcs = glob([
        "simavr/sim/sim_*.c",
        "simavr/sim/avr_*.c",
    ]) + ["simavr/cores/sim_mega2560.c"],
    hdrs = glob([
        "simavr/sim/**/*.h",
        "simavr/cores/**/*.h",
    ]),
    includes = [
        "simavr/sim",
        "simavr/cores",
    ],
    copts = [
        "-std=gnu99",
        "-DAVR_CORE=1",
        "-DHAVE_LIBELF=1",
        "-pthread",
    ],
    linkopts = [
        "-lm",
        "-pthread",
    ],
    deps = ["@libelf_system//:libelf"],
)
