load("@rules_cc//cc:defs.bzl", "cc_library")

package(default_visibility = ["//visibility:public"])

# Public headers keep the installed upstream include spelling:
# #include <simavr/sim_avr.h>, <simavr/avr_uart.h>, etc.
cc_library(
    name = "simavr_public_headers",
    hdrs = glob([
        "simavr/sim/*.h",
        "simavr/sim/avr/*.h",
    ]),
    strip_include_prefix = "simavr/sim",
    include_prefix = "simavr",
)

# Common simulator implementation. The generated core registry contains only
# the ATmega2560 core, but peripheral and CPU implementation sources remain
# upstream SimAVR sources.
cc_library(
    name = "simavr_common",
    srcs = glob([
        "simavr/sim/sim_*.c",
        "simavr/sim/avr_*.c",
    ]),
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
        "-DHAVE_LIBELF=1",
        "-pthread",
        # SimAVR is pinned third-party C code. Keep the repository's global
        # warnings-as-errors policy, but do not promote known upstream
        # diagnostics (undefined optional feature macros, signed loop indices,
        # shadowed locals, and intentionally unused callback parameters) to
        # build failures.
        "-Wno-undef",
        "-Wno-sign-compare",
        "-Wno-unused-parameter",
        "-Wno-cast-qual",
        "-Wno-shadow",
    ],
    deps = ["@elfutils//:libelf"],
)

# The upstream Makefile applies AVR_CORE only to MCU core implementation
# files, not to the common simulator sources.
cc_library(
    name = "simavr_core_mega2560",
    srcs = ["simavr/cores/sim_mega2560.c"],
    alwayslink = True,
    copts = [
        "-std=gnu99",
        "-DAVR_CORE=1",
        # Keep the pinned upstream MCU core buildable under the strict host
        # toolchain without weakening warnings for the PTY runner or our code.
        "-Wno-undef",
        "-Wno-strict-prototypes",
        "-Wno-unused-parameter",
    ],
    deps = [":simavr_common"],
)

cc_library(
    name = "simavr",
    deps = [
        ":simavr_core_mega2560",
        ":simavr_public_headers",
    ],
    linkopts = [
        "-lm",
        "-pthread",
    ],
)
