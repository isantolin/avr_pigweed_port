load("@bazel_skylib//rules/directory:directory.bzl", "directory")
load("@bazel_skylib//rules/directory:subdirectory.bzl", "subdirectory")
load("@rules_cc//cc:defs.bzl", "cc_library")

package(default_visibility = ["//visibility:public"])

directory(
    name = "root_dir",
    srcs = glob(["gcc15/include/*", "gcc15/include/**/*"]),
)

subdirectory(
    name = "include_dir",
    parent = ":root_dir",
    path = "gcc15/include",
)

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
