# Pure Bazel migration for the AVR Pigweed Port

## Goal

Bazel must own the complete build and validation lifecycle for this repository:
dependency preparation, firmware and host compilation, protocol generation,
simulation, Arduino packaging and consumer compilation, and resource reports.
A clean checkout must not need a separate CMake, Ninja, apt-installed AVR
compiler, direct protoc invocation, or source-mutating bootstrap step.

This is a build-system migration. Preserve upstream Pigweed as the implementation
of RPC, cooperative transfer, containers, chrono, crypto and the other selected
modules. Do not reintroduce compatibility wrappers or port-local duplicate
implementations.

## Verified baseline — 2026-12-02

The latest PR #44 head is
`bfdd23ad93ba6160b01f650e453c8dddb4f4582c`. CI run #1084 passed both
`PW_CHECKSUM_CRC32_1BITS` and `PW_CHECKSUM_CRC32_4BITS`.

| Area | Evidence | Status |
|---|---|---|
| CMake removal | Root `CMakeLists.txt`, `avr-toolchain.cmake`, and the old bootstrap script are deleted | Implemented |
| Bzlmod | `MODULE.bazel`, committed lockfile, pinned Bazel version and AVR toolchain registration | Implemented |
| AVR C++20 STL | GCC 15 `avr-libstdc++` compile/link probe | Implemented, preparation still external |
| Production firmware | `//:firmware_mega2560` | Builds in both CRC configurations |
| Pigweed module runner | `//:test_runner_mega2560` executes under SimAVR | Validated in both CRC configurations |
| RPC and transfer probes | Bazel AVR binaries plus SimAVR UART markers | Validated in both CRC configurations |
| `pw_emu` | Bazel-built SimAVR runner and integration suite | Validated in 4BITS CI job |
| Host backends and cooperative transfer | `//tests/host:all` | Validated in 4BITS CI job |
| Flash and static SRAM | Bazel report targets | Implemented |
| Arduino export staging | `tools/export_arduino_library.py`, direct protoc invocation and filesystem staging | Not Bazel-owned |
| Arduino consumer compilation | CI installs Arduino CLI/core and invokes `arduino-cli compile` directly | Not Bazel-owned |
| AVR libstdc++ materialization | CI invokes `sync_avr_libstdcpp_module.py` before Bazel | Not Bazel-owned |
| Pigweed patch preparation | CI applies patches to the checked-out submodule before Bazel resolves it | Not Bazel-owned |
| Compiler stack usage | No declared `.su` outputs or stack report target | Not implemented |
| Physical Bridge validation | Hardware UART/HDLC and complete Bridge firmware integration | Separate integration gate |

A passing Bazel compile or test is not evidence that the entire lifecycle is
Bazel-owned. The remaining rows above are explicit completion blockers.

## Remaining work

### 1. Make AVR libstdc++ a repository-resolved dependency

Replace `tools/ci/sync_avr_libstdcpp_module.py` and the generated copy under
`tools/bazel/avr_libstdcpp_module` with a reproducible repository rule or
module extension. It must consume the pinned `third_party/avr-libstdcpp`
submodule, expose only the intended GCC-versioned headers and support sources,
and preserve the `@avr_libstdcpp//:avr_libstdcpp` label used by Pigweed and
the firmware.

The result must resolve during Bzlmod without mutating the checkout or copying
files before the first Bazel command.

### 2. Make the patched Pigweed tree immutable and Bazel-resolved

The current `apply_pigweed_patches.py` edits the submodule working tree and
changes its `MODULE.bazel`. The current CI runs it before Bazel snapshots the
local Pigweed source. Replace this flow with a single Bzlmod/repository
resolution path that:

- starts from the exact pinned upstream Pigweed revision;
- applies the reviewed AVR changes as declared patches;
- declares the AVR toolchain and any required repositories without editing
  upstream source files in place;
- exposes one patched Pigweed source tree to every consumer;
- keeps the cooperative transfer implementation upstream-derived and single;
- preserves compatibility with the Bridge consumer's Pigweed pin and mapping.

Do not make the exporter or a test script patch the submodule as a side effect.
Do not keep an independent second implementation of `pw_transfer`.

### 3. Move Arduino export into Bazel actions

Create a Bazel export target that consumes declared upstream source and generated
artifacts. Protocol bindings for RPC, transfer and metrics must come from the
existing Bazel generation targets, not from repeated `protoc` calls inside the
Python exporter.

The export action must declare its source inputs, generators/tools and output
directory (tree artifact). It must be deterministic, read-only with respect to
the source checkout, and must retain the current STL audit, source filters,
backend headers, Nanopb policy and versioned GCC header layout.

### 4. Bring Arduino CLI consumer builds under Bazel

Pin the Arduino CLI executable and Arduino AVR core/tool packages. Declare
their inputs and tools in Bazel, and model the three existing consumer probes
(RPC, Transfer and Metrics) as Bazel tests or actions. They must compile against
the Bazel-produced export tree and the same GCC 15 C++20 freestanding headers
used by the firmware.

A shell script that merely launches an undeclared system `arduino-cli` is not
sufficient. CI must not install a second AVR compiler using apt or fetch
unversioned board packages during the test.

### 5. Add compiler stack-usage reports

Keep the current Flash and static-SRAM reports. Add a Bazel-owned AVR compile
path that emits GCC `.su` files as declared outputs, then process those files
into per-function reports and a conservative call-path/stack-budget report for
the firmware and test runner.

Do not label the maximum individual frame as the maximum runtime stack. Where
whole-program call paths cannot be bounded statically (for example, indirect
callbacks), report the limitation and add a runtime stack-watermark test if
the platform can support it. Document stack, static SRAM, and runtime
watermark as separate measurements.

### 6. Make CI strictly reproducible and non-mutating

- Use `--lockfile_mode=error` from the first Bazel command.
- CI must not commit a newly resolved lockfile back into the PR branch.
- Remove destructive cleanup of the Pigweed submodule; checks must fail safely
  rather than discard developer changes.
- Avoid apt/curl setup for build tools that can be declared as Bazel toolchains
  or repository dependencies.
- Run both CRC32 configurations and retain the host, SimAVR, export and
  resource gates.

### 7. Reconcile the migration documentation

Keep one current status table and remove superseded claims that CMake is still
active or that already-passing probes are pending. Every completion claim must
point to a Bazel label and a passing CI step. Keep the hardware Bridge
integration as a separate gate, not part of the AVR port build-system claim.

## Completion gate

Pure Bazel is complete only when a clean checkout can, through Bazel alone:

1. resolve the pinned upstream and AVR dependencies;
2. build firmware, probes, host tools and test runner;
3. generate all protocol bindings;
4. run host tests and all SimAVR tests;
5. export the Arduino library;
6. compile all Arduino consumer probes using pinned tools;
7. generate Flash, static-SRAM and compiler stack-usage reports;
8. pass both CRC32 configurations with a strict, unchanged lockfile.

No source-mutating preparation script, direct protoc invocation, apt-managed
AVR compiler, undocumented generated-file side effect, or parallel build
system may remain. ATmega2560 remains the sole supported AVR target.

Physical hardware interoperability and whole-Bridge application migration
remain separate product-integration gates.
