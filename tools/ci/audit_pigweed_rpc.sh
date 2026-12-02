#!/usr/bin/env bash
# Emit a reproducible source audit from the single Bzlmod-resolved Pigweed tree.
set -euo pipefail

# Derive the repository path from Bazel itself so the audit cannot silently
# fall back to a developer checkout or a second Pigweed source tree.
if [[ -z "${PIGWEED_ROOT:-}" ]]; then
  OUTPUT_BASE="$(bazel info output_base)"
  PIGWEED_ROOT="${OUTPUT_BASE%/}/external/pigweed+"
fi
if [[ ! -d "${PIGWEED_ROOT}" || ! -f "${PIGWEED_ROOT}/pw_transfer/context.cc" ]]; then
  echo "Could not locate the Bzlmod-resolved @pigweed repository at: ${PIGWEED_ROOT}" >&2
  exit 1
fi
PW_ROOT="${PIGWEED_ROOT}"
OUT="${GITHUB_WORKSPACE:-$(pwd)}/build/pw-upstream-audit.txt"
mkdir -p "$(dirname "$OUT")"
{
  echo "=== Bzlmod-pinned Pigweed revision ==="
  grep -F 'commit = "247492d08e49dc912bc60e855b57c542a84257df"' \
    "${GITHUB_WORKSPACE:-$(pwd)}/MODULE.bazel"
  echo "247492d08e49dc912bc60e855b57c542a84257df"
  echo
  echo "=== Protobuf compiler version references ==="
  grep -R -n -E "protoc.*version|PROTOC_VERSION|protobuf.*version|experimental_editions" "$PW_ROOT/pw_protobuf_compiler" "$PW_ROOT/pw_env_setup" 2>/dev/null | head -n 120 || true
  echo
  echo "=== Proto Editions declarations in required modules ==="
  grep -R -n -E '^[[:space:]]*edition[[:space:]]*=' "$PW_ROOT/pw_protobuf" "$PW_ROOT/pw_rpc" "$PW_ROOT/pw_transfer" --include='*.proto' 2>/dev/null || true
  echo
  echo "=== Protobuf AVR configuration references ==="
  grep -R -n -E 'double|DOUBLE|FLOAT|PW_PROTOBUF_' "$PW_ROOT/pw_protobuf/public/pw_protobuf" 2>/dev/null | head -n 160 || true
  echo
  echo "=== AVR protobuf static assertions and integer-width assumptions ==="
  grep -R -n -E 'four words|1 << (16|29)|sizeof\(double\)|sizeof\(uintptr_t\)|sizeof\(void\*)' "$PW_ROOT/pw_protobuf/public/pw_protobuf" 2>/dev/null | head -n 200 || true
  echo
  echo "=== RPC Python plugin package layout ==="
  find "$PW_ROOT/pw_rpc/py" "$PW_ROOT/pw_rpc2/py" -maxdepth 4 -type f -print 2>/dev/null | sort || true
  echo
  echo "=== Transfer thread/synchronization dependencies ==="
  grep -R -n -E 'sync::Mutex|BinarySemaphore|TimedThreadNotification|ThreadCore|event_notification_' "$PW_ROOT/pw_transfer" 2>/dev/null | head -n 200 || true
  echo
  echo "=== Double fields in RPC and transfer protocol schemas ==="
  grep -R -n -E '(^|[[:space:]])double[[:space:]]' "$PW_ROOT/pw_rpc" "$PW_ROOT/pw_transfer" --include='*.proto' 2>/dev/null || true
  echo
  echo "=== Relevant Bazel package files ==="
  find "$PW_ROOT/pw_rpc" "$PW_ROOT/pw_transfer" "$PW_ROOT/pw_sync" "$PW_ROOT/pw_crypto" "$PW_ROOT/pw_ring_buffer" -name BUILD.bazel -type f -print 2>/dev/null | sort
  for file in \
    pw_rpc/BUILD.bazel \
    pw_rpc/raw/BUILD.bazel \
    pw_rpc/public/pw_rpc/channel.h \
    pw_rpc/public/pw_rpc/server.h \
    pw_rpc/public/pw_rpc/raw/server_reader_writer.h \
    pw_rpc/public/pw_rpc/internal/config.h \
    pw_rpc/public/pw_rpc/internal/lock.h \
    pw_hdlc/BUILD.bazel \
    pw_hdlc/public/pw_hdlc/rpc_channel.h \
    pw_hdlc/public/pw_hdlc/encoder.h \
    pw_hdlc/public/pw_hdlc/decoder.h \
    pw_protobuf_compiler/pw_proto_library.bzl \
    pw_protobuf/BUILD.bazel \
    pw_protobuf/public/pw_protobuf/internal/config.h \
    pw_protobuf/public/pw_protobuf/decoder.h \
    pw_protobuf/public/pw_protobuf/encoder.h \
    pw_protobuf/public/pw_protobuf/wire_format.h \
    pw_protobuf/public/pw_protobuf/internal/codegen.h \
    pw_protobuf/public/pw_protobuf/stream_decoder.h \
    pw_protobuf/public/pw_protobuf/buffer_encoder.h \
    pw_protobuf/public/pw_protobuf/serialized_size.h \
    pw_transfer/BUILD.bazel \
    pw_transfer/public/pw_transfer/internal/context.h \
    pw_transfer/public/pw_transfer/transfer.h \
    pw_transfer/public/pw_transfer/client.h \
    pw_transfer/public/pw_transfer/handler.h \
    pw_transfer/public/pw_transfer/transfer_thread.h \
    pw_transfer/context.cc \
    pw_transfer/transfer_thread.cc \
    pw_sync/BUILD.bazel \
    pw_crypto/BUILD.bazel \
    pw_ring_buffer/BUILD.bazel
  do
    path="$PW_ROOT/$file"
    echo
    echo "===== $file ====="
    if [[ -f "$path" ]]; then sed -n '1,1200p' "$path"; else echo "NOT PRESENT AT PINNED REVISION"; fi
  done
} > "$OUT"
echo "Pigweed source audit written to: $OUT"
echo "Audit lines: $(wc -l < "$OUT")"
sha256sum "$OUT"
