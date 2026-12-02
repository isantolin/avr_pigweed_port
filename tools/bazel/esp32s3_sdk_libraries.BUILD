package(default_visibility = ["//visibility:public"])

# Chip-specific ESP32-S3 libraries from the exact Arduino-ESP32 4.0.0 release.
filegroup(
    name = "all_files",
    srcs = glob(["**"], exclude = ["BUILD.bazel"]),
)

filegroup(
    name = "include_files",
    srcs = glob(["**/*.h", "**/*.hpp"]),
)

filegroup(
    name = "static_libraries",
    srcs = glob(["**/*.a"]),
)
