#!/usr/bin/env bash
# Verify that the reviewed Pigweed AVR patches apply cleanly
# and that apply_pigweed_patches.py is strictly idempotent.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
PW_ROOT="${ROOT}/third_party/pigweed"
APPLY="${ROOT}/tools/ci/apply_pigweed_patches.py"

# Never discard files or edits from the developer's Pigweed checkout. The
# patch script checks the pinned commit and detects already-applied hunks.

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
