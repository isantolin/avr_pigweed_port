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
