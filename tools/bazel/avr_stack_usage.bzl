"""Bazel action for AVR GCC stack-usage and call-graph analysis."""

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
    avr_gcc = ctx.file._avr_gcc
    avr_gxx = ctx.file._avr_gxx
    args.add("--avr-gcc", avr_gcc.path)
    args.add("--avr-gxx", avr_gxx.path)
    args.add("--output", output.path)
    for sketch in ctx.files.sketches:
        args.add("--sketch", sketch.path)
    input_files = [
        exports[0],
        core_manifest,
        avr_gcc,
        avr_gxx,
    ] + ctx.files.core + ctx.files.sketches + cc_toolchain.all_files.to_list()
    ctx.actions.run(
        executable = ctx.executable._runner,
        tools = [
            ctx.attr._runner[DefaultInfo].files_to_run,
            avr_gcc,
            avr_gxx,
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
        "_avr_gcc": attr.label(
            default = Label("@avr_gcc_host_tools//:bin/avr-gcc"),
            allow_single_file = True,
            cfg = "exec",
        ),
        "_avr_gxx": attr.label(
            default = Label("@avr_gcc_host_tools//:bin/avr-g++"),
            allow_single_file = True,
            cfg = "exec",
        ),
    },
    toolchains = ["@bazel_tools//tools/cpp:toolchain_type"],
)
