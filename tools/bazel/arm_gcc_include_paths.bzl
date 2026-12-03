def _arm_gcc_include_paths_impl(ctx):
    # Resolve the extracted archive path, following Bazel repository-cache
    # symlinks. GCC dependency scanning reports these canonical paths.
    cxx_root = ctx.path(Label("@arm_none_eabi_gcc//:arm-none-eabi/include/c++/13.2.1/array")).realpath.dirname
    archive_root = cxx_root.dirname.dirname.dirname.dirname
    target_cxx_root = cxx_root.get_child("arm-none-eabi")
    gcc_version_root = archive_root.get_child("lib/gcc/arm-none-eabi/13.2.1")

    include_dirs = [
        cxx_root,
        target_cxx_root,
        cxx_root.get_child("backward"),
        archive_root.get_child("arm-none-eabi/include"),
        gcc_version_root.get_child("include"),
        gcc_version_root.get_child("include-fixed"),
    ]

    for include_dir in include_dirs:
        if not include_dir.exists:
            fail("ARM GCC builtin include directory does not exist: %s" % include_dir)

    print("ARM GCC canonical builtin include directories: %s" % [str(path) for path in include_dirs])

    ctx.file(
        "include_dirs.bzl",
        "ARM_GCC_BUILTIN_INCLUDE_DIRS = %s\n" % repr([str(path) for path in include_dirs]),
    )
    ctx.file("BUILD.bazel", "exports_files([\"include_dirs.bzl\"])\n")

arm_gcc_include_paths = repository_rule(
    implementation = _arm_gcc_include_paths_impl,
    local = True,
)
