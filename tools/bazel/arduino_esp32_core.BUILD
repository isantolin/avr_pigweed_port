load("@rules_cc//cc:defs.bzl", "cc_library")

package(default_visibility = ["//visibility:public"])

# Arduino Nano ESP32 uses the NORA module variant. Keep the variant explicit:
# this prevents accidentally compiling an unrelated ESP32-S3 board definition.
filegroup(
    name = "core_sources",
    srcs = glob([
        "cores/esp32/**/*.c",
        "cores/esp32/**/*.cpp",
        "cores/esp32/**/*.S",
        "variants/arduino_nano_nora/*.c",
        "variants/arduino_nano_nora/*.cpp",
        "variants/arduino_nano_nora/*.S",
    ], allow_empty = True),
)

filegroup(
    name = "core_headers",
    srcs = glob([
        "cores/esp32/**/*.h",
        "cores/esp32/**/*.hpp",
        "variants/arduino_nano_nora/*.h",
    ], allow_empty = True),
)

filegroup(
    name = "nano_esp32_variant",
    srcs = glob(["variants/arduino_nano_nora/**"]),
)

# Complete Arduino-ESP32 framework and Nano ESP32 NORA board variant.
# The matching ESP-IDF SDK headers, compiler flags and prebuilt libraries are
# supplied by the pinned ESP32-S3 SDK archive through Bzlmod.
cc_library(
    name = "esp32s3_arduino_core",
    srcs = glob([
        "cores/esp32/**/*.c",
        "cores/esp32/**/*.cpp",
        "cores/esp32/**/*.S",
        "variants/arduino_nano_nora/**/*.c",
        "variants/arduino_nano_nora/**/*.cpp",
        "variants/arduino_nano_nora/**/*.S",
    ],
        exclude = [
            "cores/esp32/main.cpp",
            "cores/esp32/chip-debug-report.cpp",
        ],
        allow_empty = True,
    ),
    hdrs = glob([
        "cores/esp32/**/*.h",
        "cores/esp32/**/*.hpp",
        "variants/arduino_nano_nora/**/*.h",
        "variants/arduino_nano_nora/**/*.hpp",
    ], allow_empty = True),
    includes = [
        "cores/esp32",
        "variants/arduino_nano_nora",
    ],
    # GCC processes -include files after all command-line -D/-U options.
    # This ensures the board identity wins over ESP-IDF response-file macros.
    copts = [
        "-include",
        "tools/bazel/nano_esp32_build_config.h",
    ],
    local_defines = [
        "F_CPU=240000000L",
        "ARDUINO=10819",
        "ARDUINO_NANO_ESP32",
        "ARDUINO_ARCH_ESP32",
        # TinyUSB selects Espressif's portMUX critical sections and ESP-IDF
        # FreeRTOS compatibility hooks only when this platform define is set.
        "ESP_PLATFORM",
        "ARDUINO_PARTITION_app3M_fat9M_fact512k_16MB",
        "ARDUINO_RUNNING_CORE=1",
        "ARDUINO_EVENT_RUNNING_CORE=1",
        "ARDUINO_USB_MODE=0",
        "ARDUINO_USB_CDC_ON_BOOT=1",
        "ARDUINO_USB_MSC_ON_BOOT=0",
        "ARDUINO_USB_DFU_ON_BOOT=1",
        # Arduino-ESP32 requires this define when compiling the core's
        # Nano ESP32 pin-remapping implementation; without it the upstream
        # io_pin_remap.cpp intentionally rejects the build system.
        "ARDUINO_CORE_BUILD",
        "BOARD_HAS_PIN_REMAP",
        "BOARD_HAS_PSRAM",
        "ESP32=ESP32",
        "CORE_DEBUG_LEVEL=0",
        "USB_MANUFACTURER=\"Arduino\"",
        "USB_PRODUCT=\"Nano ESP32\"",
    ],
    deps = [
        "@arduino_core_api//:arduino_core_api",
        "@@//:esp32s3_sdkconfig",
        "@esp32s3_sdk_libraries//:sdk_headers",
    ],
    # Nano ESP32's dfu_callbacks.cpp textually includes the Update
    # implementation and its HEX/MD5 helpers. Stage those source files as
    # compiler inputs, but never compile them separately (their definitions
    # already belong to the dfu_callbacks.cpp translation unit).
    additional_compiler_inputs = [
        "@esp32s3_sdk_libraries//:compiler_flag_files",
        "@@//tools/bazel:nano_esp32_build_config.h",
    ] + glob([
        "libraries/Update/src/**",
        "cores/esp32/HEXBuilder.cpp",
        "cores/esp32/MD5Builder.cpp",
    ]),
)

# Arduino-ESP32 keeps its SPI implementation in a standalone library,
# outside cores/esp32. Export the upstream library as a normal Bazel dependency
# so downstream Pigweed SPI adapters receive both SPI.h and its implementation.
cc_library(
    name = "esp32s3_spi",
    srcs = glob(["libraries/SPI/src/**/*.cpp"], allow_empty = True),
    hdrs = glob([
        "libraries/SPI/src/**/*.h",
        "libraries/SPI/src/**/*.hpp",
    ], allow_empty = True),
    includes = ["libraries/SPI/src"],
    deps = [":esp32s3_arduino_core"],
)

# Production Arduino entrypoint. Keep board identity and USB boot defines
# attached to the translation units themselves; a filegroup would compile these
# sources in the downstream binary and silently drop the core's local defines.
cc_library(
    name = "arduino_main",
    srcs = [
        "cores/esp32/main.cpp",
        "cores/esp32/chip-debug-report.cpp",
    ],
    hdrs = glob([
        "cores/esp32/**/*.h",
        "cores/esp32/**/*.hpp",
        "variants/arduino_nano_nora/**/*.h",
        "variants/arduino_nano_nora/**/*.hpp",
    ], allow_empty = True),
    includes = [
        "cores/esp32",
        "variants/arduino_nano_nora",
    ],
    copts = [
        "-include",
        "tools/bazel/nano_esp32_build_config.h",
    ],
    local_defines = [
        "F_CPU=240000000L",
        "ARDUINO=10819",
        "ARDUINO_NANO_ESP32",
        "ARDUINO_ARCH_ESP32",
        "ESP_PLATFORM",
        "ARDUINO_PARTITION_app3M_fat9M_fact512k_16MB",
        "ARDUINO_RUNNING_CORE=1",
        "ARDUINO_EVENT_RUNNING_CORE=1",
        "ARDUINO_USB_MODE=0",
        "ARDUINO_USB_CDC_ON_BOOT=1",
        "ARDUINO_USB_MSC_ON_BOOT=0",
        "ARDUINO_USB_DFU_ON_BOOT=1",
        "ARDUINO_CORE_BUILD",
        "BOARD_HAS_PIN_REMAP",
        "BOARD_HAS_PSRAM",
        "ESP32=ESP32",
        "CORE_DEBUG_LEVEL=0",
        "USB_MANUFACTURER=\\\"Arduino\\\"",
        "USB_PRODUCT=\\\"Nano ESP32\\\"",
    ],
    deps = [
        "@arduino_core_api//:arduino_core_api",
        "@@//:esp32s3_sdkconfig",
        "@esp32s3_sdk_libraries//:sdk_headers",
    ],
    additional_compiler_inputs = [
        "@esp32s3_sdk_libraries//:compiler_flag_files",
        "@@//tools/bazel:nano_esp32_build_config.h",
    ],
)

# QEMU exposes UART0 but does not emulate the Nano ESP32's native USB CDC/DFU
# device. Compile the same upstream Arduino entrypoint with USB boot disabled;
# the rest of the Arduino core (including HardwareSerial::Serial0) remains the
# shared production core linked by Bridge. This is a build-configuration variant,
# not a fork or replacement of Arduino's startup implementation.
cc_library(
    name = "arduino_main_qemu",
    srcs = [
        "cores/esp32/main.cpp",
        "cores/esp32/chip-debug-report.cpp",
    ],
    hdrs = glob([
        "cores/esp32/**/*.h",
        "cores/esp32/**/*.hpp",
        "variants/arduino_nano_nora/**/*.h",
        "variants/arduino_nano_nora/**/*.hpp",
    ], allow_empty = True),
    includes = [
        "cores/esp32",
        "variants/arduino_nano_nora",
    ],
    copts = [
        "-include",
        "tools/bazel/nano_esp32_build_config.h",
    ],
    local_defines = [
        "F_CPU=240000000L",
        "ARDUINO=10819",
        "ARDUINO_NANO_ESP32",
        "ARDUINO_ARCH_ESP32",
        "ESP_PLATFORM",
        "ARDUINO_PARTITION_app3M_fat9M_fact512k_16MB",
        "ARDUINO_RUNNING_CORE=1",
        "ARDUINO_EVENT_RUNNING_CORE=1",
        "ARDUINO_USB_MODE=0",
        "ARDUINO_USB_CDC_ON_BOOT=0",
        "ARDUINO_USB_MSC_ON_BOOT=0",
        "ARDUINO_USB_DFU_ON_BOOT=0",
        "ARDUINO_CORE_BUILD",
        "BOARD_HAS_PIN_REMAP",
        "BOARD_HAS_PSRAM",
        "ESP32=ESP32",
        "CORE_DEBUG_LEVEL=0",
        "USB_MANUFACTURER=\"Arduino\"",
        "USB_PRODUCT=\"Nano ESP32\"",
    ],
    deps = [
        "@arduino_core_api//:arduino_core_api",
        "@@//:esp32s3_sdkconfig",
        "@esp32s3_sdk_libraries//:sdk_headers",
    ],
    additional_compiler_inputs = [
        "@esp32s3_sdk_libraries//:compiler_flag_files",
        "@@//tools/bazel:nano_esp32_build_config.h",
    ],
)

filegroup(
    name = "nano_partition_csv",
    srcs = ["tools/partitions/app3M_fat9M_fact512k_16MB.csv"],
)

filegroup(
    name = "boot_app0",
    srcs = ["tools/partitions/boot_app0.bin"],
)

filegroup(
    name = "nano_recovery_firmware",
    srcs = ["variants/arduino_nano_nora/extra/nora_recovery/nora_recovery.ino.bin"],
)

filegroup(
    name = "gen_esp32part",
    srcs = ["tools/gen_esp32part.py"],
)
