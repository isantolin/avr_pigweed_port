"""Expose physical Xtensa GCC builtin include paths from a workspace-local toolchain."""

def _xtensa_include_paths_impl(ctx):
    # GCC resolves symlinked include roots to their physical workspace paths.
    # Bazel must register those same canonical paths as builtin directories.
    cxx_root = str(ctx.path(ctx.attr.cxx_header).realpath.dirname)
    gcc_root = str(ctx.path(ctx.attr.gcc_header).realpath.dirname)
    sys_root = str(ctx.path(ctx.attr.sys_header).realpath.dirname)
    compiler_path = str(ctx.path(ctx.attr.compiler).realpath)
    tool_prefix = compiler_path[:-len("g++")]
    sdk_repo_dir = ctx.path(ctx.attr.sdk_defines).dirname.dirname.dirname.basename
    sdk_libs_dir = "external/" + sdk_repo_dir + "/esp32s3-libs"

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
        "XTENSA_TOOL_PREFIX = " + repr(tool_prefix) + "\n" +
        "ESP32S3_SDK_LIBS_DIR = " + repr(sdk_libs_dir) + "\n",
    )
    ctx.file("BUILD.bazel", 'exports_files(["paths.bzl"])\n')

xtensa_include_paths = repository_rule(
    implementation = _xtensa_include_paths_impl,
    attrs = {
        "cxx_header": attr.label(mandatory = True, allow_single_file = True),
        "gcc_header": attr.label(mandatory = True, allow_single_file = True),
        "sys_header": attr.label(mandatory = True, allow_single_file = True),
        "compiler": attr.label(mandatory = True, allow_single_file = True),
        "sdk_defines": attr.label(
            default = Label("@esp32s3_sdk_libraries//:esp32s3-libs/flags/defines"),
            allow_single_file = True,
        ),
    },
)
