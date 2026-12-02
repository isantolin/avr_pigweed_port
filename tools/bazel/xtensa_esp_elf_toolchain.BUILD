package(default_visibility = ["//visibility:public"])

# The compiler, linker and binutils live below bin/. Include every nested
# file in CcToolchain inputs so sandboxed actions can execute them.
filegroup(
    name = "all_files",
    srcs = glob(["**/*"], exclude = ["BUILD", "BUILD.bazel"]),
)

exports_files(glob(["**/*"]))
