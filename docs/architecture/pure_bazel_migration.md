# Pure Bazel migration for the AVR Pigweed Port

## Goal

Bazel owns the complete build and validation lifecycle: dependency preparation,
firmware and host compilation, protocol generation, simulation, Arduino
packaging and consumer compilation, and resource reports. A clean checkout
must not need CMake, Ninja, an apt-installed AVR compiler, direct protoc
invocation, or source-mutating bootstrap steps.

This is a build-system migration. Preserve upstream Pigweed as the
implementation of RPC, cooperative transfer, containers, chrono, crypto and
the other selected modules. Do not reintroduce compatibility wrappers or
port-local duplicate implementations.

## Verified baseline — 2026-12-02

The current integration candidate is PR #44. The fully resolved
`MODULE.bazel.lock` is committed on the PR branch and strict
`bazel mod deps --lockfile_mode=error` completed successfully in both CRC
matrix jobs in CI run `46867840951`. That run exposed a host-test source typo,
which has since been corrected. The following run also verified the patched
Pigweed Transfer targets before being superseded by the latest commit. The
current CI run is validating the combined changes. No merge has been
performed. The table below separates verified implementation from remaining
validation blockers.

| Area | Evidence | Status |
|---|---|---|
| CMake removal | Root CMake files and old bootstrap script deleted | Implemented |
| Bzlmod | Single `git_override` to Pigweed commit `247492d…`, four reviewed patches, no local Pigweed checkout; Bzlmod resolution and target queries pass | Validated in CI run 46806746776 |
| AVR C++20 STL | GCC 15 standard-library probe | Implemented |
| libstdc++ source layout | Local Bzlmod module points through a relative link to the pinned submodule's `gcc15` tree; no generated copy step; isolated AVR probe passes | Validated |
| Firmware, RPC, transfer and module runner | Bazel AVR binaries, host cooperative tests, `pw_emu`, SimAVR PASS markers | Validated in both CRC configurations (CI 46806746776; 4BITS export stage interrupted) |
| `pw_emu` and host integration | Bazel Python/C++ targets and direct `@pigweed//pw_transfer:pw_transfer_avr_test` | Validated in 4BITS job (CI 46806746776) |
| Flash and static SRAM | `//:firmware_memory_report`, `//:test_runner_memory_report` | Validated in both CRC configurations (CI #1089) |
| Arduino export staging | Python exporter still invokes `protoc` and stages files itself | Not Bazel-owned |
| Arduino consumer compilation | CI installs Arduino CLI/core and invokes it outside Bazel | Not Bazel-owned |
| Pigweed resolution and Transfer consumption | Bzlmod `git_override` pins commit `247492d…`; reviewed AVR patches are applied during repository resolution, with separate production and test targets directly in `@pigweed//pw_transfer` | Production API probe added; final CI validation pending |
| Runtime stack watermark | `simavr-stack-watermarks` artifact generated from RPC, Transfer and module-runner probes | Validated in both CRC jobs in CI 46806746776; observed paths only |
| Compiler stack usage | `//:avr_stack_usage_report` compiles the Arduino export, Arduino core/libraries and declared consumer sketches with GCC `.su` and `.ci` outputs | Implemented for export/consumer inputs; not yet the actual firmware and test-runner source sets |
| Physical hardware validation | UART/HDLC interoperability on the supported target | Separate hardware release gate |

A passing Bazel compile or test is not evidence that the entire lifecycle is
Bazel-owned. The remaining rows are explicit completion blockers.

## Remaining work

### 1. Make the patched Pigweed tree immutable and Bazel-resolved

The root module now uses `git_override` for the exact upstream commit and applies all reviewed AVR patches as part of Bzlmod resolution. The cooperative production and test targets now live inside the patched `@pigweed//pw_transfer` package. There is no second generated Transfer repository or source-copy rule. The exporter and source audit receive the resolved external repository path.

Strict Bzlmod resolution is now validated with the committed immutable lockfile. Remaining verification is to pass all consumer builds and CRC matrix tests, then remove every residual dependency on a local Pigweed checkout. Do not add a second module override or a compatibility path for any legacy consumer architecture.

### 2. Move Arduino export into Bazel actions

Create a Bazel export target that consumes declared source files and generated
artifacts. RPC, transfer and metrics bindings must come from the existing
Bazel protocol-generation targets, not repeated `protoc` calls inside the
Python exporter.

The action must declare inputs, generators/tools and its output directory
(tree artifact). It must be deterministic and read-only with respect to source
checkout. Retain the STL audit, source filters, backend headers, Nanopb policy
and GCC-versioned standard-library layout.

### 3. Bring Arduino CLI consumer builds under Bazel

Pin Arduino CLI and the Arduino AVR core/tool packages. Declare their inputs
and tools in Bazel, and model the RPC, Transfer and Metrics consumer probes as
Bazel tests or actions. They must compile against the Bazel-produced export
tree and the same GCC 15 C++20 freestanding headers as the firmware.

A shell script that launches an undeclared system `arduino-cli` is not
sufficient. CI must not install a second AVR compiler using apt or fetch
unversioned board packages during the test.

### 4. Complete compiler stack-usage coverage

`//:avr_stack_usage_report` now compiles the Bazel-produced Arduino export,
Arduino core/libraries and declared consumer sketches with the pinned AVR GCC
and emits `.su` frame records plus `.ci` call graphs. Its call-path analysis
must remain conservative: unresolved external/indirect calls and dynamic
frames prevent a whole-program upper bound. Recursive/cyclic measured graphs
now produce no numeric maximum path rather than a truncated, understated path.

The remaining work is to feed the same analysis from the actual Bazel firmware
and test-runner source sets, using the exact source/configuration manifests of
the final targets. The present analysis is a separate `-Os`, non-LTO,
no-inlining build and is not the final linked ELF. The SimAVR driver exports
observed per-run stack high-water reports; CI #1089 measured 1,278 B for RPC,
1,023 B for Transfer and 671 B for the module runner. Those values cover only
executed simulation paths, not static bounds. Keep Flash, static SRAM,
compiler frame/call-path data and runtime watermark as separate measurements.

### 5. Make CI reproducible and non-mutating

- Enforce `--lockfile_mode=error` from the first Bazel command.
- Do not commit a newly resolved lockfile from CI back into the PR branch.
- Never destructively clean the Pigweed submodule as part of patch checks.
- Replace apt/curl setup for build tools with pinned Bazel toolchains or
  repository dependencies where available.
- Run both CRC32 configurations and retain host, SimAVR, export and resource
  gates.

### 6. Consolidate documentation and final validation

Keep one current status table; remove superseded incremental notes. Every
completion claim must name a Bazel label and a passing CI step. The hardware
Downstream ATmega2560 UART/HDLC application integration remains a separate product-integration gate.

## Completion gate

Pure Bazel is complete only when a clean checkout can, through Bazel alone:

1. resolve pinned upstream and AVR dependencies;
2. build firmware, probes, host tools and test runner;
3. generate all protocol bindings;
4. run host and all SimAVR tests;
5. export the Arduino library;
6. compile Arduino consumer probes with pinned tools;
7. generate Flash, static-SRAM and compiler stack-usage reports;
8. pass both CRC32 configurations with a strict, unchanged lockfile.

No source-mutating preparation script, direct protoc invocation, apt-managed
AVR compiler, undocumented generated-file side effect, or parallel build
system may remain. The Pigweed source itself must be resolved exactly once through
Bzlmod, and every consumer target must read that same resolved tree. ATmega2560 remains the only supported AVR target.

Physical UART/HDLC interoperability by a downstream ATmega2560 application remains a separate hardware release gate.
