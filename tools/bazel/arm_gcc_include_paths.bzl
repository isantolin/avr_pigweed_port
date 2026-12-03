def _arm_gcc_include_paths_impl(ctx):
    # Keep the repository's execroot path instead of resolving the compiler
    # symlink into the repository cache. The C++ action invokes the compiler
    # through external/+http_archive+arm_none_eabi_gcc; GCC derives its
    # libstdc++ search paths from that invocation path. Resolving this probe
    # with realpath can select a different cache extraction and register
    # headers that the actual compile action never uses.
    compiler = ctx.path(Label("@arm_none_eabi_gcc//:bin/arm-none-eabi-g++")).path
    result = ctx.execute(
        [compiler, "-E", "-x", "c++", "-v", "/dev/null"],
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
            marker = " (framework directory)"
            if line.endswith(marker):
                line = line[:-len(marker)]
            include_dir = ctx.path(line)
            if not include_dir.exists:
                fail("ARM GCC reported a missing builtin include directory: %s" % include_dir)
            include_dirs.append(include_dir.path)

    if not include_dirs:
        fail("ARM GCC returned no C++ builtin include directories")

    print("ARM GCC compiler %s builtin include directories: %s" % (compiler, include_dirs))
    ctx.file(
        "include_dirs.bzl",
        "ARM_GCC_BUILTIN_INCLUDE_DIRS = %s\\n" % repr(include_dirs),
    )
    ctx.file("BUILD.bazel", 'exports_files(["include_dirs.bzl"])\\n')

arm_gcc_include_paths = repository_rule(
    implementation = _arm_gcc_include_paths_impl,
    local = True,
)
