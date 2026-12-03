def _arm_gcc_include_paths_impl(ctx):
    # Ask the exact compiler used by the SAMD21 C++ toolchain. Resolving an
    # archive header through a repository label can select a different
    # repository-cache extraction than the executable staged by Bazel.
    compiler = ctx.path(Label("@arm_none_eabi_gcc//:bin/arm-none-eabi-g++")).realpath
    result = ctx.execute(
        [str(compiler), "-E", "-x", "c++", "-", "-v"],
        input = "",
        quiet = True,
    )
    if result.return_code != 0:
        fail("Unable to query ARM GCC builtin include paths: %s" % result.stderr)

    include_dirs = []
    in_search_list = False
    for line in result.stderr.splitlines():
        line = line.strip()
        if line == "#include <...> search starts here:":
            in_search_list = True
            continue
        if line == "End of search list.":
            in_search_list = False
            continue
        if in_search_list and line:
            # GCC may annotate framework paths; keep only the directory.
            marker = " (framework directory)"
            if line.endswith(marker):
                line = line[:-len(marker)]
            include_dir = ctx.path(line).realpath
            if not include_dir.exists:
                fail("ARM GCC reported a missing builtin include directory: %s" % include_dir)
            include_dirs.append(str(include_dir))

    if not include_dirs:
        fail("ARM GCC returned no C++ builtin include directories")

    print("ARM GCC compiler %s builtin include directories: %s" % (compiler, include_dirs))
    ctx.file(
        "include_dirs.bzl",
        "ARM_GCC_BUILTIN_INCLUDE_DIRS = %s\\n" % repr(include_dirs),
    )
    ctx.file("BUILD.bazel", "exports_files([\\"include_dirs.bzl\\"])\\n")

arm_gcc_include_paths = repository_rule(
    implementation = _arm_gcc_include_paths_impl,
    local = True,
)
