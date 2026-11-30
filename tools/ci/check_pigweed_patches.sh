#!/usr/bin/env bash
# Verify that the reviewed Pigweed AVR patches apply cleanly
# and that apply_pigweed_patches.py is strictly idempotent.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
PW_ROOT="${ROOT}/third_party/pigweed"
PATCH_FILE="${ROOT}/patches/0001-avr-pw-transfer-and-protobuf.patch"
APPLY="${ROOT}/tools/ci/apply_pigweed_patches.py"

# Reset pigweed to clean upstream state
git -C "${PW_ROOT}" checkout -- .
git -C "${PW_ROOT}" clean -fdx

# Diagnostic context for the first failing upstream HDLC compatibility hunk.
echo "=== Pinned upstream pw_hdlc/decoder.cc lines 15-32 ==="
sed -n '15,32p' "${PW_ROOT}/pw_hdlc/decoder.cc"
echo "=== Pinned upstream pw_hdlc/encoder.h lines 10-25 ==="
sed -n '10,25p' "${PW_ROOT}/pw_hdlc/public/pw_hdlc/encoder.h"
echo "=== Pinned upstream pw_hdlc/encoder.h include line numbers ==="
grep -n -E '^#pragma once|^#include <(cstddef|cstdint)>' "${PW_ROOT}/pw_hdlc/public/pw_hdlc/encoder.h"
sed -n '14,20l' "${PW_ROOT}/pw_hdlc/public/pw_hdlc/encoder.h"
git -C "${PW_ROOT}" status --short -- pw_hdlc/public/pw_hdlc/encoder.h
echo "=== Pinned upstream pw_hdlc/encoder.cc lines 1-30 ==="
sed -n '1,30p' "${PW_ROOT}/pw_hdlc/encoder.cc"
echo "=== Pinned upstream pw_stream/stream.h lines 55-75 ==="
sed -n '55,75p' "${PW_ROOT}/pw_stream/public/pw_stream/stream.h"
echo "=== Pinned upstream pw_stream/stream.h include line numbers ==="
grep -n -E '^#pragma once|^#include <(array|cstddef|cstdint|limits)>' "${PW_ROOT}/pw_stream/public/pw_stream/stream.h"
sed -n '14,22l' "${PW_ROOT}/pw_stream/public/pw_stream/stream.h"
git -C "${PW_ROOT}" status --short -- pw_stream/public/pw_stream/stream.h
echo "=== Pinned upstream pw_stream/stream.h target declarations ==="
grep -n -C 3 -E 'kUnlimited|kUnknownPosition|Status Write\(const std::byte' "${PW_ROOT}/pw_stream/public/pw_stream/stream.h"

# First application
python3 "${APPLY}"
first="$(git -C "${PW_ROOT}" diff --full-index)"

# Second application (must be a no-op)
python3 "${APPLY}"
second="$(git -C "${PW_ROOT}" diff --full-index)"

if [[ "${first}" != "${second}" ]]; then
    echo "ERROR: apply_pigweed_patches.py is not idempotent" >&2
    exit 1
fi

echo "[OK] apply_pigweed_patches.py applies all reviewed patches idempotently"
