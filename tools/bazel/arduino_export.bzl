"""Collect the declared Pigweed C/C++ source closure for an Arduino export."""

_ArduinoExportSourcesInfo = provider(fields = ["files"])

_ALLOWED_SOURCE_SUFFIXES = [
    ".c",
    ".cc",
    ".cpp",
    ".h",
    ".hh",
    ".hpp",
    ".inc",
]

def _is_export_source(file):
    path = file.path
    for suffix in _ALLOWED_SOURCE_SUFFIXES:
        if path.endswith(suffix):
            return True
    return False

def _add_target_sources(target, own_files, transitive):
    if type(target) == "File":
        if _is_export_source(target):
            own_files.append(target)
        return

    if _ArduinoExportSourcesInfo in target:
        transitive.append(target[_ArduinoExportSourcesInfo].files)
        return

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

    if ctx.rule == None:
        return [_ArduinoExportSourcesInfo(files = depset())]

    # Collect compilation inputs owned by the rule. The aspect propagates
    # through both dependency and source-generation attributes, so generated
    # protobuf C++ outputs are part of the same declared file closure.
    for attr_name in [
        "srcs",
        "hdrs",
        "textual_hdrs",
        "additional_compiler_inputs",
    ]:
        values = getattr(ctx.rule.attr, attr_name, [])
        if type(values) == "list":
            for value in values:
                _add_target_sources(value, own_files, transitive)

    for attr_name in [
        "deps",
        "implementation_deps",
        "exports",
        "srcs",
        "hdrs",
        "textual_hdrs",
        "additional_compiler_inputs",
    ]:
        values = getattr(ctx.rule.attr, attr_name, [])
        if type(values) == "list":
            for value in values:
                if type(value) != "File" and _ArduinoExportSourcesInfo in value:
                    transitive.append(value[_ArduinoExportSourcesInfo].files)

    return [_ArduinoExportSourcesInfo(
        files = depset(own_files, transitive = transitive),
    )]

_arduino_export_sources_aspect = aspect(
    implementation = _collect_arduino_export_sources_impl,
    attr_aspects = [
        "deps",
        "implementation_deps",
        "exports",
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

    source_files = depset(files, transitive = transitive).to_list()
    source_files = sorted(source_files, key = lambda file: (file.owner.workspace_name if file.owner else "", file.path))

    records = []
    for file in source_files:
        owner = file.owner
        records.append({
            "path": file.path,
            "short_path": file.short_path,
            "workspace": owner.workspace_name if owner else "",
            "package": owner.package if owner else "",
            "basename": file.basename,
        })

    manifest = ctx.actions.declare_file(ctx.label.name + ".json")
    ctx.actions.write(manifest, json.encode(records) + "\n")
        manifest = ctx.actions.declare_file(ctx.label.name + ".json")
    ctx.actions.write(manifest, json.encode(records) + "\\n")
    return [
        DefaultInfo(files = depset([manifest])),
        _ArduinoExportSourcesInfo(files = source_files_depset),
    ]

arduino_export_manifest = rule(
    implementation = _arduino_export_manifest_impl,
    attrs = {
        "deps": attr.label_list(
            aspects = [_arduino_export_sources_aspect],
            mandatory = True,
        ),
        "data": attr.label_list(
            allow_files = True,
        ),
    },
)
