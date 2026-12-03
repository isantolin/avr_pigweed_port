package(default_visibility = ["//visibility:public"])

# Include nested executables and runtime files so Bazel stages them in the
# C++ action sandbox, not merely in the external repository cache.
filegroup(
    name = "all_files",
    srcs = glob(["**/*"], exclude = ["BUILD", "BUILD.bazel"]),
)

exports_files(glob(["bin/**/*"]))
exports_files(["arm-none-eabi/include/c++/13.2.1/array"])
