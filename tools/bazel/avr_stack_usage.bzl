"""Bazel action for AVR GCC stack-usage and call-graph analysis."""

load("@rules_cc//cc:action_names.bzl", "ACTION_NAMES")

def _avr_stack_usage_report_impl(ctx):
    exports = ctx.files.export
    if len(exports) != 1:
        fail("Expected one Arduino export tree artifact")
    core_entries = []
    for file in ctx.files.core:
        owner = file.owner
        core_entries.append({
            "path": file.path,
            "short_path": file.short_path,
            "workspace": owner.workspace_name if owner else "",
        })
    core_manifest = ctx.actions.declare_file(ctx.label.name + ".core_manifest.json")
    ctx.actions.write(core_manifest, json.encode(core_entries) + "\n")
    output = ctx.actions.declare_directory(ctx.label.name)
    args = ctx.actions.args()
    args.add("--export-root", exports[0].path)
    args.add("--core-manifest", core_manifest.path)
    cc_toolchain = ctx.toolchains["@bazel_tools//tools/cpp:toolchain_type"].cc
    feature_configuration = cc_common.configure_features(
        ctx = ctx,
        cc_toolchain = cc_toolchain,
    )
    avr_gcc = cc_common.get_tool_for_action(
        feature_configuration = feature_configuration,
        action_name = ACTION_NAMES.c_compile,
    )
    avr_gxx = cc_common.get_tool_for_action(
        feature_configuration = feature_configuration,
        action_name = ACTION_NAMES.cpp_compile,
    )
    args.add("--avr-gcc", avr_gcc)
    args.add("--avr-gxx", avr_gxx)
    args.add("--output", output.path)
    for sketch in ctx.files.sketches:
        args.add("--sketch", sketch.path)
    input_files = [
        exports[0],
        core_manifest,
    ] + ctx.files.core + ctx.files.sketches + cc_toolchain.all_files.to_list()
    ctx.actions.run(
        executable = ctx.executable._runner,
        tools = [
            ctx.attr._runner[DefaultInfo].files_to_run,
        ] + cc_toolchain.all_files.to_list(),
        inputs = depset(input_files),
        outputs = [output],
        arguments = [args],
        env = {"PATH": "/usr/bin:/bin", "PYTHONNOUSERSITE": "1"},
        mnemonic = "AvrStaticStackUsage",
        progress_message = "Generating AVR GCC .su files and call graphs",
        use_default_shell_env = False,
    )
    return [DefaultInfo(files = depset([output]))]

avr_stack_usage_report = rule(
    implementation = _avr_stack_usage_report_impl,
    attrs = {
        "export": attr.label(mandatory = True, allow_files = True),
        "core": attr.label(
            default = Label("@arduino_avr_core//:all_files"),
            allow_files = True,
        ),
        "sketches": attr.label_list(allow_files = [".ino"]),
        "_runner": attr.label(
            default = Label("//tools:avr_stack_usage_action"),
            executable = True,
            cfg = "exec",
        ),
    },
    toolchains = ["@bazel_tools//tools/cpp:toolchain_type"],
)
