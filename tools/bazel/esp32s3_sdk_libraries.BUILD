load("@rules_cc//cc:defs.bzl", "cc_library")

package(default_visibility = ["//visibility:public"])

# Chip-specific ESP32-S3 libraries from the exact Arduino-ESP32 4.0.0 release.
filegroup(
    name = "all_files",
    srcs = glob(["**/*"], exclude = ["BUILD", "BUILD.bazel"]),
)

# The release archive's directory layout is not identical across IDF
# component families. Discover headers from the archive root so shared
# components (for example esp_timer) are not silently excluded.
_SDK_HEADERS = glob([
    "**/*.h",
    "**/*.hpp",
], exclude = ["BUILD", "BUILD.bazel"], allow_empty = True)

# ESP-IDF splits public headers into component-specific include directories
# (for example esp_timer/include/esp_timer.h). Export every directory that
# actually contains a declared SDK header instead of only the SDK root.
# BUILD files allow list comprehensions, but not top-level for statements.
# Duplicate include roots are harmless to cc_library and preserve the exact
# directory for every declared SDK header.
_SDK_INCLUDE_DIRS = ["/".join(header.split("/")[:-1]) for header in _SDK_HEADERS]


cc_library(
    name = "sdk_headers",
    hdrs = _SDK_HEADERS,
    includes = _SDK_INCLUDE_DIRS,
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
