"""Bazel repository rule exporting the AVR cooperative upstream pw_transfer.

The rule assembles the pinned upstream Pigweed pw_transfer sources, applies the
AVR port's cooperative execution patch, and exposes the resulting upstream
implementation as a public cc_library. No transfer implementation is copied
into the Bridge repository and no wrapper API is introduced.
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

_PATCH = "patches/0001-avr-pw-transfer-and-protobuf.patch"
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
        "PW_TRANSFER_COOPERATIVE_CHUNK_BUFFER_SIZE=64",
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

def _pw_transfer_hunks(patch_text):
    blocks = patch_text.split("\ndiff --git ")
    kept = []
    for index, block in enumerate(blocks):
        body = block if index == 0 else "diff --git " + block
        if body.startswith("diff --git a/pw_transfer/"):
            kept.append(body)
    if not kept:
        fail("No pw_transfer hunks found in " + _PATCH)
    return "\n".join(kept) + "\n"

def _avr_pigweed_transfer_impl(rctx):
    workspace_root = rctx.path(Label("@@//:MODULE.bazel")).dirname
    pigweed_root = workspace_root.get_child("third_party/pigweed")
    port_root = workspace_root.get_child("third_party/avr_pigweed_port")
    if not port_root.exists:
        port_root = workspace_root
    upstream_transfer = pigweed_root.get_child("pw_transfer")
    if not upstream_transfer.exists:
        fail("third_party/pigweed is not checked out; initialize the Pigweed submodule.")

    for name in _PW_TRANSFER_SOURCES:
        rctx.file("pw_transfer/" + name, rctx.read(upstream_transfer.get_child(name)))
    _copy_tree(rctx, upstream_transfer.get_child("public"), "pw_transfer/public")

    patch_path = port_root.get_child(_PATCH)
    rctx.file("pw_transfer.patch", _pw_transfer_hunks(rctx.read(patch_path)))
    rctx.patch("pw_transfer.patch", strip = 1)
    rctx.delete("pw_transfer.patch")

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
