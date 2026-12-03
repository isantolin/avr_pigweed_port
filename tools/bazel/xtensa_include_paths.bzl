"""Expose physical Xtensa GCC builtin include paths from a workspace-local toolchain."""

def _xtensa_include_paths_impl(ctx):
    cxx_root = str(ctx.path(ctx.attr.cxx_header).dirname)
    gcc_root = str(ctx.path(ctx.attr.gcc_header).dirname)
    sys_root = str(ctx.path(ctx.attr.sys_header).dirname)
    compiler_path = str(ctx.path(ctx.attr.compiler))
    tool_prefix = compiler_path[:-len("xtensa-esp-elf-g++")]

    include_dirs = [
        cxx_root,
        cxx_root + "/xtensa-esp-elf",
        cxx_root + "/backward",
        gcc_root,
        sys_root,
    ]
    ctx.file(
        "paths.bzl",
        "XTENSA_BUILTIN_INCLUDE_DIRECTORIES = " + repr(include_dirs) + "\n" +
        "XTENSA_TOOL_PREFIX = " + repr(tool_prefix) + "\n",
    )
    ctx.file("BUILD.bazel", 'exports_files(["paths.bzl"])\n')

xtensa_include_paths = repository_rule(
    implementation = _xtensa_include_paths_impl,
    attrs = {
        "cxx_header": attr.label(mandatory = True, allow_single_file = True),
        "gcc_header": attr.label(mandatory = True, allow_single_file = True),
        "sys_header": attr.label(mandatory = True, allow_single_file = True),
        "compiler": attr.label(mandatory = True, allow_single_file = True),
    },
)
