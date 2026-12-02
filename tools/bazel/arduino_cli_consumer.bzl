load("@rules_cc//cc:action_names.bzl", "ACTION_NAMES")

"""Bazel rules for pinned Arduino CLI consumer compilation."""

def _arduino_cli_binary_impl(ctx):
    executable = ctx.actions.declare_file(ctx.label.name)
    ctx.actions.symlink(
        output = executable,
        target_file = ctx.file.src,
        is_executable = True,
    )
    return [
        DefaultInfo(
            executable = executable,
            files = depset([executable]),
            runfiles = ctx.runfiles(files = [ctx.file.src]),
        ),
    ]

arduino_cli_binary = rule(
    implementation = _arduino_cli_binary_impl,
    attrs = {"src": attr.label(allow_single_file = True, mandatory = True)},
    executable = True,
)

def _arduino_cli_consumer_checks_impl(ctx):
    export_files = ctx.files.export
    if len(export_files) != 1:
        fail("Expected one Arduino export tree artifact, got %d" % len(export_files))
    export_tree = export_files[0]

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
    args.add("--cli", ctx.executable._cli.path)
    args.add("--export-root", export_tree.path)
    args.add("--core-manifest", core_manifest.path)
    cc_toolchain = ctx.toolchains["@bazel_tools//tools/cpp:toolchain_type"].cc
    feature_configuration = cc_common.configure_features(
        ctx = ctx,
        cc_toolchain = cc_toolchain,
    )
    avr_gxx = cc_common.get_tool_for_action(
        feature_configuration = feature_configuration,
        action_name = ACTION_NAMES.cpp_compile,
    )
    args.add("--avr-gxx", avr_gxx)
    args.add("--avr-size", ctx.file._avr_size.path)
    args.add("--output", output.path)
    for file in ctx.files.sketches:
        args.add("--sketch", file.path)
    for file in ctx.files.probes:
        args.add("--probe", file.path)

    inputs = [
        export_tree,
        core_manifest,
        ctx.file._avr_size,
    ] + ctx.files.core + ctx.files.sketches + ctx.files.probes + cc_toolchain.all_files.to_list()
    ctx.actions.run(
        executable = ctx.executable._runner,
        tools = [
            ctx.attr._runner[DefaultInfo].files_to_run,
            ctx.attr._cli[DefaultInfo].files_to_run,
            ctx.file._avr_size,
        ] + cc_toolchain.all_files.to_list(),
        inputs = depset(inputs),
        outputs = [output],
        arguments = [args],
        env = {
            "PATH": "/usr/bin:/bin",
            "PYTHONNOUSERSITE": "1",
        },
        mnemonic = "ArduinoCliConsumerCompile",
        progress_message = "Compiling Arduino Mega consumers with pinned Bazel tools",
        use_default_shell_env = False,
    )
    return [DefaultInfo(files = depset([output]))]

arduino_cli_consumer_checks = rule(
    implementation = _arduino_cli_consumer_checks_impl,
    attrs = {
        "export": attr.label(mandatory = True, allow_files = True),
        "core": attr.label(
            default = Label("@arduino_avr_core//:all_files"),
            allow_files = True,
        ),
        "sketches": attr.label_list(allow_files = [".ino"], mandatory = True),
        "probes": attr.label_list(allow_files = [".cpp"], mandatory = True),
        "_cli": attr.label(
            default = Label("//tools:arduino_cli"),
            executable = True,
            cfg = "exec",
        ),
        "_runner": attr.label(
            default = Label("//tools:arduino_cli_consumer_action"),
            executable = True,
            cfg = "exec",
        ),
        "_avr_size": attr.label(
            default = Label("@avr_gcc_host_tools//:bin/avr-size"),
            allow_single_file = True,
            cfg = "exec",
        ),
    },
    toolchains = ["@bazel_tools//tools/cpp:toolchain_type"],
)
