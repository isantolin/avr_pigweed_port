"""Bazel repository rule exporting the AVR cooperative upstream pw_transfer.

The rule exports the cooperative-patched upstream pw_transfer sources from the
single pinned Pigweed checkout as a public cc_library. The compatibility patch
is applied once to the submodule before Bazel resolves this repository rule.
"""

_PW_TRANSFER_SOURCES = [
    "chunk.cc",
    "client.cc",
    "client_context.cc",
    "context.cc",
    "rate_estimate.cc",
    "server_context.cc",
    "transfer.cc",
    "transfer_thread.cc",
]

_REGISTRATION_HDR = (
    "pw_transfer_avr/public/pw_transfer/cooperative_handler_registration.h"
)

_BUILD = """\
load("@rules_cc//cc:defs.bzl", "cc_library")

package(default_visibility = ["//visibility:public"])

cc_library(
    name = "pw_transfer",
    srcs = {transfer_srcs},
    hdrs = glob(
        ["pw_transfer/public/pw_transfer/**/*.h"],
        exclude = ["pw_transfer/public/pw_transfer/internal/config.h"],
    ),
    strip_include_prefix = "pw_transfer/public",
    defines = [
        "PW_TRANSFER_COOPERATIVE=1",
        "PW_TRANSFER_COOPERATIVE_QUEUE_CAPACITY=2",
        "PW_TRANSFER_COOPERATIVE_CHUNK_BUFFER_SIZE=32",
    ],
    deps = [
        "@pigweed//pw_assert:assert",
        "@pigweed//pw_assert:check",
        "@pigweed//pw_bytes",
        "@pigweed//pw_chrono:system_clock",
        "@pigweed//pw_containers:intrusive_forward_list",
        "@pigweed//pw_function",
        "@pigweed//pw_log",
        "@pigweed//pw_log:rate_limited",
        "@pigweed//pw_preprocessor",
        "@pigweed//pw_protobuf",
        "@pigweed//pw_result",
        "@pigweed//pw_rpc:client_server",
        "@pigweed//pw_rpc:internal_packet_pwpb",
        "@pigweed//pw_rpc/raw:client_api",
        "@pigweed//pw_rpc/raw:server_api",
        "@pigweed//pw_span",
        "@pigweed//pw_status",
        "@pigweed//pw_stream",
        "@pigweed//pw_sync:no_lock",
        "@pigweed//pw_transfer:config",
        "@pigweed//pw_transfer:transfer_pwpb",
        "@pigweed//pw_transfer:transfer_raw_rpc",
        "@pigweed//pw_varint",
        "@avr_libstdcpp//:avr_libstdcpp",
    ],
)

# Test-only variant exposes deterministic queue injection APIs. Production
# consumers must depend on :pw_transfer, which has no test/fault hooks.
cc_library(
    name = "pw_transfer_test",
    srcs = {transfer_srcs},
    hdrs = glob(
        ["pw_transfer/public/pw_transfer/**/*.h"],
        exclude = ["pw_transfer/public/pw_transfer/internal/config.h"],
    ),
    strip_include_prefix = "pw_transfer/public",
    defines = [
        "PW_TRANSFER_COOPERATIVE=1",
        "PW_TRANSFER_COOPERATIVE_QUEUE_CAPACITY=2",
        "PW_TRANSFER_COOPERATIVE_CHUNK_BUFFER_SIZE=32",
        "PW_TRANSFER_COOPERATIVE_TEST=1",
        "PW_TRANSFER_COOPERATIVE_PROBE_DIAGNOSTICS=1",
    ],
    deps = [
        "@pigweed//pw_assert:assert",
        "@pigweed//pw_assert:check",
        "@pigweed//pw_bytes",
        "@pigweed//pw_chrono:system_clock",
        "@pigweed//pw_containers:intrusive_forward_list",
        "@pigweed//pw_function",
        "@pigweed//pw_log",
        "@pigweed//pw_log:rate_limited",
        "@pigweed//pw_preprocessor",
        "@pigweed//pw_protobuf",
        "@pigweed//pw_result",
        "@pigweed//pw_rpc:client_server",
        "@pigweed//pw_rpc:internal_packet_pwpb",
        "@pigweed//pw_rpc/raw:client_api",
        "@pigweed//pw_rpc/raw:server_api",
        "@pigweed//pw_span",
        "@pigweed//pw_status",
        "@pigweed//pw_stream",
        "@pigweed//pw_sync:no_lock",
        "@pigweed//pw_transfer:config",
        "@pigweed//pw_transfer:transfer_pwpb",
        "@pigweed//pw_transfer:transfer_raw_rpc",
        "@pigweed//pw_varint",
        "@avr_libstdcpp//:avr_libstdcpp",
    ],
)
"""

def _copy_tree(rctx, src, dest):
    stack = [(src, dest)]
    for _ in range(10000):
        if not stack:
            break
        cur_src, cur_dest = stack.pop()
        for entry in cur_src.readdir():
            target = cur_dest + "/" + entry.basename
            if entry.is_dir:
                stack.append((entry, target))
            else:
                rctx.file(target, rctx.read(entry), executable = False)

def _avr_pigweed_transfer_impl(rctx):
    workspace_root = rctx.path(Label("@@//:MODULE.bazel")).dirname
    pigweed_root = workspace_root.get_child("third_party/pigweed")
    port_root = workspace_root.get_child("third_party/avr_pigweed_port")
    if not port_root.exists:
        port_root = workspace_root
    upstream_transfer = pigweed_root.get_child("pw_transfer")
    if not upstream_transfer.exists:
        fail("third_party/pigweed is not checked out; initialize the Pigweed submodule.")

    # apply_pigweed_patches.py modifies this single pinned checkout before
    # Bzlmod resolves the repository rule. Never apply the same patch twice.
    context_source = rctx.read(upstream_transfer.get_child("context.cc"))
    if "last_chunk_sent_ == Chunk::Type::kStartAck" not in context_source:
        fail("Run tools/ci/apply_pigweed_patches.py before building AVR pw_transfer.")

    for name in _PW_TRANSFER_SOURCES:
        rctx.file("pw_transfer/" + name, rctx.read(upstream_transfer.get_child(name)))
    _copy_tree(rctx, upstream_transfer.get_child("public"), "pw_transfer/public")

    registration = port_root.get_child(_REGISTRATION_HDR)
    rctx.file(
        "pw_transfer/public/pw_transfer/cooperative_handler_registration.h",
        rctx.read(registration),
    )
    rctx.file(
        "BUILD.bazel",
        _BUILD.format(
            transfer_srcs = repr(["pw_transfer/" + name for name in _PW_TRANSFER_SOURCES]),
        ),
    )

avr_pigweed_transfer = repository_rule(
    implementation = _avr_pigweed_transfer_impl,
    doc = "Exports patched upstream pw_transfer with the AVR cooperative execution backend.",
)
