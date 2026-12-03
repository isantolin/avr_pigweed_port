load("@rules_cc//cc:cc_toolchain_config_lib.bzl", "feature", "flag_group", "flag_set", "tool_path")
load("@rules_cc//cc/common:cc_common.bzl", "cc_common")
load("@rules_cc//cc/toolchains:cc_toolchain_config_info.bzl", "CcToolchainConfigInfo")

_CXX_COMPILE_ACTIONS = [
    "c++-compile",
    "c++-linkstamp-compile",
    "c++-header-parsing",
    "c++-module-compile",
    "c++-module-codegen",
    "lto-backend",
]

_C_COMPILE_ACTIONS = ["c-compile"]

_LINK_ACTIONS = [
    "cpp-link-executable",
    "cpp-link-dynamic-library",
    "cpp-link-nodeps-dynamic-library",
]

def _mcu_toolchain_config_impl(ctx):
    prefix = ctx.attr.tool_prefix
    tools = [
        tool_path(name = "ar", path = prefix + "ar"),
        tool_path(name = "cpp", path = prefix + "g++"),
        tool_path(name = "gcc", path = prefix + "gcc"),
        tool_path(name = "gcov", path = prefix + "gcov"),
        tool_path(name = "ld", path = prefix + "g++"),
        tool_path(name = "nm", path = prefix + "nm"),
        tool_path(name = "objdump", path = prefix + "objdump"),
        tool_path(name = "strip", path = prefix + "strip"),
    ]
    c_feature = feature(
        name = "mcu_c_flags",
        enabled = True,
        flag_sets = [flag_set(
            actions = _C_COMPILE_ACTIONS,
            flag_groups = [flag_group(flags = ctx.attr.c_flags)],
        )],
    )
    cxx_feature = feature(
        name = "mcu_cxx_flags",
        enabled = True,
        flag_sets = [flag_set(
            actions = _CXX_COMPILE_ACTIONS,
            flag_groups = [flag_group(flags = ctx.attr.compile_flags)],
        )],
    )
    link_feature = feature(
        name = "mcu_link_flags",
        enabled = True,
        flag_sets = [flag_set(
            actions = _LINK_ACTIONS,
            flag_groups = [flag_group(flags = ctx.attr.link_flags)],
        )],
    )
    return cc_common.create_cc_toolchain_config_info(
        ctx = ctx,
        toolchain_identifier = ctx.attr.identifier,
        host_system_name = "local",
        target_system_name = ctx.attr.target_system,
        target_cpu = ctx.attr.target_cpu,
        target_libc = "newlib",
        compiler = ctx.attr.compiler,
        abi_version = "unknown",
        abi_libc_version = "unknown",
        tool_paths = tools,
        cxx_builtin_include_directories = ctx.attr.builtin_include_directories,
        features = [c_feature, cxx_feature, link_feature],
    )

mcu_cc_toolchain_config = rule(
    implementation = _mcu_toolchain_config_impl,
    attrs = {
        "identifier": attr.string(mandatory = True),
        "tool_prefix": attr.string(mandatory = True),
        "target_system": attr.string(mandatory = True),
        "target_cpu": attr.string(mandatory = True),
        "compiler": attr.string(default = "gcc"),
        "compile_flags": attr.string_list(),
        "c_flags": attr.string_list(),
        "link_flags": attr.string_list(),
        "builtin_include_directories": attr.string_list(),
    },
    provides = [CcToolchainConfigInfo],
)
