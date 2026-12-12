"""Collect the declared Pigweed C/C++ source closure for an Arduino export."""

load("@rules_cc//cc/common:cc_info.bzl", "CcInfo")

_ArduinoExportSourcesInfo = provider(fields = ["files"])

_ALLOWED_SOURCE_SUFFIXES = [
    ".c",
    ".cc",
    ".cpp",
    ".h",
    ".hh",
    ".hpp",
    ".inc",
    ".tcc",
]

def _is_export_source(file):
    path = file.path
    for suffix in _ALLOWED_SOURCE_SUFFIXES:
        if path.endswith(suffix):
            return True

    # libstdc++ public headers such as <array>, <algorithm>, and <vector>
    # intentionally have no suffix. Include extensionless files only from
    # declared include trees; do not admit arbitrary repository metadata.
    basename = path.rsplit("/", 1)[-1]
    return "." not in basename and "/include/" in path

def _add_target_sources(target, own_files, transitive):
    if type(target) == "File":
        if _is_export_source(target):
            own_files.append(target)
        return

    if _ArduinoExportSourcesInfo in target:
        transitive.append(target[_ArduinoExportSourcesInfo].files)

    # Include all declared output files, including generated protobuf sources
    # and headers exposed only through a target's DefaultInfo provider.
    if DefaultInfo in target:
        for file in target[DefaultInfo].files.to_list():
            if _is_export_source(file):
                own_files.append(file)

    # Generated C++ rules may expose their headers through CcInfo instead of
    # DefaultInfo.files. Include that compilation context in the export graph.
    if CcInfo in target:
        for file in target[CcInfo].compilation_context.headers.to_list():
            if _is_export_source(file):
                own_files.append(file)

def _collect_arduino_export_sources_impl(target, ctx):
    own_files = []
    transitive = []

    # Capture outputs and compilation headers from the rule itself. This is
    # required for generated-proto aliases whose C++ outputs are not declared
    # in a normal srcs/hdrs attribute.
    _add_target_sources(target, own_files, transitive)

    if ctx.rule == None:
        return [_ArduinoExportSourcesInfo(files = depset(own_files, transitive = transitive))]

    # Walk direct source and dependency attributes. The aspect also propagates
    # over these edges, so generated C++ outputs and their CcInfo providers
    # enter the same transitive closure.
    for attr_name in [
        "deps",
        "implementation_deps",
        "exports",
        "actual",
        "srcs",
        "hdrs",
        "textual_hdrs",
        "additional_compiler_inputs",
        "outs",
        "out",
    ]:
        values = getattr(ctx.rule.attr, attr_name, None)
        if values == None:
            continue
        if type(values) == "list":
            for value in values:
                _add_target_sources(value, own_files, transitive)
        else:
            _add_target_sources(values, own_files, transitive)

    return [_ArduinoExportSourcesInfo(
        files = depset(own_files, transitive = transitive),
    )]

_arduino_export_sources_aspect = aspect(
    implementation = _collect_arduino_export_sources_impl,
    attr_aspects = [
        "deps",
        "implementation_deps",
        "exports",
        "actual",
        "srcs",
        "hdrs",
        "textual_hdrs",
        "additional_compiler_inputs",
    ],
)

def _arduino_export_manifest_impl(ctx):
    files = []
    transitive = []

    for dep in ctx.attr.deps:
        if _ArduinoExportSourcesInfo not in dep:
            fail("Target {} did not expose Arduino export source metadata".format(dep.label))
        transitive.append(dep[_ArduinoExportSourcesInfo].files)

    for file in ctx.files.data:
        if _is_export_source(file) or file.basename.endswith(".ino") or file.basename == "library.properties":
            files.append(file)

    export_paths = {file.path: True for file in ctx.files.export_data}
    files.extend(ctx.files.export_data)
    source_files_depset = depset(files, transitive = transitive)
    source_files = sorted(
        source_files_depset.to_list(),
        key = lambda file: (file.owner.workspace_name if file.owner else "", file.path),
    )

    records = []
    for file in source_files:
        owner = file.owner
        records.append({
            "path": file.path,
            "short_path": file.short_path,
            "workspace": owner.workspace_name if owner else "",
            "package": owner.package if owner else "",
            "basename": file.basename,
            "export": file.path in export_paths,
        })

    manifest = ctx.actions.declare_file(ctx.label.name + ".json")
    ctx.actions.write(manifest, json.encode(records) + "\n")
    return [
        DefaultInfo(files = depset([manifest])),
        _ArduinoExportSourcesInfo(files = source_files_depset),
    ]

def _arduino_export_transition_impl(_settings, _attr):
    return {
        "@pigweed//pw_chrono:system_clock_backend": str(
            Label("//pw_chrono_mcu:pw_chrono_mcu_system_clock_arduino"),
        ),
    }


_arduino_export_transition = transition(
    implementation = _arduino_export_transition_impl,
    inputs = [],
    outputs = ["@pigweed//pw_chrono:system_clock_backend"],
)


arduino_export_manifest = rule(
    implementation = _arduino_export_manifest_impl,
    cfg = _arduino_export_transition,
    attrs = {
        "deps": attr.label_list(
            aspects = [_arduino_export_sources_aspect],
            mandatory = True,
        ),
        "data": attr.label_list(
            allow_files = True,
        ),
        "export_data": attr.label_list(
            allow_files = True,
        ),
    },
)


def _arduino_library_export_impl(ctx):
    manifest_target = ctx.attr.manifest
    if _ArduinoExportSourcesInfo not in manifest_target:
        fail("Manifest target {} does not expose its declared source closure".format(manifest_target.label))

    manifest = ctx.file.manifest
    output = ctx.actions.declare_directory(ctx.label.name)
    arguments = ctx.actions.args()
    arguments.add("--manifest", manifest.path)
    arguments.add("--destination", output.path)

    ctx.actions.run(
        executable = ctx.executable._exporter,
        inputs = depset([manifest], transitive = [manifest_target[_ArduinoExportSourcesInfo].files]),
        tools = [ctx.attr._exporter[DefaultInfo].files_to_run],
        outputs = [output],
        arguments = [arguments],
        mnemonic = "ArduinoLibraryExport",
        progress_message = "Packaging declared Pigweed and AVR inputs for Arduino",
        use_default_shell_env = False,
    )
    return [DefaultInfo(files = depset([output]))]

arduino_library_export = rule(
    implementation = _arduino_library_export_impl,
    attrs = {
        "manifest": attr.label(mandatory = True, allow_single_file = True),
        "_exporter": attr.label(
            default = Label("//tools:arduino_export_action"),
            executable = True,
            cfg = "exec",
        ),
    },
)
