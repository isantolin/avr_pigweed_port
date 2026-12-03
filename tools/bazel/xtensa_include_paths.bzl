"""Generate canonical Xtensa GCC builtin include directories for Bazel."""

def _realpath(ctx, path):
    result = ctx.execute(["realpath", "-e", str(path)])
    if result.return_code != 0:
        fail("Unable to resolve Xtensa include directory %s: %s" % (path, result.stderr))
    return result.stdout.strip()

def _xtensa_include_paths_impl(ctx):
    # GCC canonicalizes external-repository symlinks before reporting resolved
    # headers. Bazel's include validator compares literal prefixes, so record
    # the physical paths rather than the apparent external/ symlink paths.
    cxx_root = _realpath(ctx, ctx.path(ctx.attr.cxx_header).dirname)
    gcc_root = _realpath(ctx, ctx.path(ctx.attr.gcc_header).dirname)
    sys_root = _realpath(ctx, ctx.path(ctx.attr.sys_header).dirname)

    include_dirs = [
        cxx_root,
        cxx_root + "/xtensa-esp-elf",
        cxx_root + "/backward",
        gcc_root,
        sys_root,
    ]
    ctx.file(
        "paths.bzl",
        "XTENSA_BUILTIN_INCLUDE_DIRECTORIES = " + repr(include_dirs) + "\\n",
    )
    ctx.file("BUILD.bazel", 'exports_files(["paths.bzl"])\\n')

xtensa_include_paths = repository_rule(
    implementation = _xtensa_include_paths_impl,
    attrs = {
        "cxx_header": attr.label(mandatory = True, allow_single_file = True),
        "gcc_header": attr.label(mandatory = True, allow_single_file = True),
        "sys_header": attr.label(mandatory = True, allow_single_file = True),
    },
)
