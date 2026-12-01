#!/usr/bin/env bash
# Initialize the submodules declared by this repository.
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "${REPO_ROOT}"

if ! git rev-parse --is-inside-work-tree >/dev/null 2>&1; then
  echo "Run this script from a cloned avr_pigweed_port repository." >&2
  exit 1
fi

git submodule update --init --recursive --depth 1

python3 "${REPO_ROOT}/tools/ci/apply_pigweed_patches.py"

echo "Pigweed and AVR standard-library submodules are initialized in ${REPO_ROOT}."
echo "Build the ATmega2560 firmware and module tests with Bazel:"
echo "  bazel build --lockfile_mode=error --config=avr //:firmware_mega2560 //:test_runner_mega2560"
echo "Run the module suite under SimAVR:"
echo "  simavr -m atmega2560 bazel-bin/test_runner_mega2560.elf"
echo "Build the RPC and cooperative transfer probes with Bazel:"
echo "  bazel build --lockfile_mode=error --config=avr //:pw_rpc_upstream_probe_mega2560 //:pw_transfer_upstream_probe_mega2560"
