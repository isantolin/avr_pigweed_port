load("@rules_cc//cc:cc_toolchain_config_lib.bzl", "action_config", "env_entry", "env_set", "feature", "flag_group", "flag_set", "tool", "tool_path")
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
    "c++-link-executable",
    "c++-link-dynamic-library",
    "c++-link-nodeps-dynamic-library",
]

def _mcu_toolchain_config_impl(ctx):
    prefix = ctx.attr.tool_prefix
    tools = [
        tool_path(name = "ar", path = prefix + "gcc-ar"),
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

    # The unified Espressif Xtensa compiler is multi-chip. Select the ESP32-S3
    # dynamic configuration for both compiler and linker actions; this sets
    # the chip's little-endian ISA and correct multilibs.
    xtensa_dynconfig_feature = feature(
        name = "xtensa_esp32s3_dynconfig",
        enabled = True,
        env_sets = [env_set(
            actions = _C_COMPILE_ACTIONS + _CXX_COMPILE_ACTIONS + _LINK_ACTIONS,
            env_entries = [env_entry(
                key = "XTENSA_GNU_CONFIG",
                value = ctx.attr.xtensa_gnu_config,
            )],
        )],
    )

    # Link C++ targets with the Xtensa g++ driver, not gcc/ld directly.
    # g++ supplies libstdc++, libsupc++ and the C++ ABI runtime required by
    # ArduinoCore-ESP32 objects; the link feature supplies the ESP-IDF libs.
    link_action_configs = [
        action_config(
            action_name = action_name,
            enabled = True,
            tools = [tool(path = prefix + "g++")],
            implies = ["mcu_link_flags"],
        )
        for action_name in _LINK_ACTIONS
    ]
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
        features = [c_feature, cxx_feature, link_feature, xtensa_dynconfig_feature],
        action_configs = link_action_configs,
    )

mcu_cc_toolchain_config = rule(
    implementation = _mcu_toolchain_config_impl,
    attrs = {
        "identifier": attr.string(mandatory = True),
        "tool_prefix": attr.string(mandatory = True),
        "xtensa_gnu_config": attr.string(mandatory = True),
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
