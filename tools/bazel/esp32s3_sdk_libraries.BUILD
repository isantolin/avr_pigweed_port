load("@rules_cc//cc:defs.bzl", "cc_library")

package(default_visibility = ["//visibility:public"])

# Chip-specific ESP32-S3 libraries from the exact Arduino-ESP32 4.0.0 release.
filegroup(
    name = "all_files",
    srcs = glob(["**/*"], exclude = ["BUILD", "BUILD.bazel"]),
)

filegroup(
    name = "include_files",
    srcs = glob(["**/*.h", "**/*.hpp"]),
)

cc_library(
    name = "sdk_headers",
    hdrs = glob([
        "esp32s3/include/**/*.h",
        "esp32s3/include/**/*.hpp",
        "esp32s3/qio_opi/include/**/*.h",
        "esp32s3/qio_opi/include/**/*.hpp",
    ], allow_empty = True),
    includes = [
        "esp32s3/include",
        "esp32s3/qio_opi/include",
    ],
)

filegroup(
    name = "static_libraries",
    srcs = glob([
        "esp32s3/lib/**/*.a",
        "esp32s3/qio_opi/**/*.a",
    ], allow_empty = True),
)

filegroup(
    name = "linker_inputs",
    srcs = glob([
        "esp32s3/flags/ld_flags",
        "esp32s3/flags/ld_scripts",
        "esp32s3/flags/ld_libs",
        "esp32s3/ld/**",
        "esp32s3/qio_opi/**",
    ], allow_empty = True),
)

# Exact Nano ESP32 bootloader ELF selected by Arduino-ESP32 4.0.0.
filegroup(
    name = "bootloader_qio_80m_elf",
    srcs = ["esp32s3/bin/bootloader_qio_80m.elf"],
)
