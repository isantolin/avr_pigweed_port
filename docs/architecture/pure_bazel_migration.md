# Pure Bazel migration for the AVR Pigweed Port

## Objective

Make Bazel the only supported build and test orchestrator for this repository. The final state must not require CMake, Ninja, or `avr-toolchain.cmake` to configure, compile, link, test, measure, or package the port.

This is a build-system migration, not a change to the runtime architecture. Keep upstream Pigweed as the implementation of `pw_rpc`, `pw_transfer`, `pw::Vector`, `pw::chrono::SystemTimer`, and the existing selected modules.

## Current baseline (2026-11-30)

The repository already has Bzlmod and Bazel 9.3.3, but Bazel is only used for the host peripheral adapter test:

- `MODULE.bazel` and `MODULE.bazel.lock` resolve Pigweed, rules_cc, platforms, protobuf, nanopb, the pinned `toolchains_avr` 0.1.2 module, and `elfutils` 0.195.
- `//tests/host:peripheral_backends_upstream_test` compiles the upstream-Pigweed digital IO, SPI, and analog adapter integration test.
- `pw_analog_avr/BUILD.bazel`, `pw_digital_io_avr/BUILD.bazel`, and `pw_spi_avr/BUILD.bazel` expose partial Bazel targets.
- Production firmware, RPC/transfer probes, protocol generation, and the complete module test runner now have Bazel targets. The Arduino export and resource reports are not yet Bazel-owned. The test-runner target and its SimAVR execution have been moved into CI, but the latest CI run is still queued, so validation is pending.
- The `pw_emu` host runner, single ATmega2560 test firmware, Python adapter, and full integration suite are Bazel targets. Firmware is compiled with the registered `toolchains_avr` 0.1.2 C/C++ toolchain (GCC 15.2.0, AVR-LibC 2.3.1, binutils 2.46) and an explicit ATmega2560 platform; CI executes the suite through Pigweed's `pw_py_test`.
- CI no longer installs CMake or Ninja and builds the production firmware, module runner, and RPC/transfer probes with Bazel. The system AVR compiler and SimAVR CLI remain installed for size reporting and runtime simulation; the Bazel toolchain owns AVR compilation.

Therefore the port is **not yet Bazel-native**. Existing Bazel files are partial integration and do not satisfy the pure-Bazel requirement.

## Required final build graph

Bazel targets must own the full build graph, including toolchain selection, compile flags, source dependencies, generated protocol bindings, link options, and output artifacts.

1. **AVR toolchain**
   - Reuse the registered `toolchains_avr` Bzlmod C/C++ toolchain for ATmega2560 firmware; do not maintain a parallel compiler archive or hand-written AVR compiler action.
   - Select MCU through the `//:atmega2560` platform; migrate F_CPU, C/C++ language modes, ABI flags, linker options, and the port's versioned freestanding C++17 header overlay into Bazel configuration/targets.
   - Do not shell out to CMake or use a generated CMake toolchain file.
   - Preserve the GCC >= 8 compatibility gate and the actual AVR C++17 header overlay.

2. **Pigweed modules and local backends**
   - Express every currently selected Pigweed module and local AVR backend as Bazel targets.
   - Preserve upstream backend selection and compile definitions, including `PW_CHECKSUM_CRC32_DEFAULT_IMPL`, lockless RPC, and cooperative transfer configuration.
   - Keep the reviewed pinned-Pigweed compatibility patch idempotent and apply it in a Bazel repository/build action without mutating unrelated source.

3. **Firmware and probes**
   - Build `firmware.elf`, `test_runner.elf`, `pw_rpc_upstream_probe.elf`, and `pw_transfer_upstream_probe.elf` with Bazel.
   - Use ATmega2560 for application firmware, test runner, and all RPC/transfer integration probes. Do not use ATmega1284P as an alternate validation target.
   - Keep probes and all tests out of production firmware dependencies.

4. **Simulation and tests**
   - Build the host-side simavr PTY runner with Bazel.
   - Keep the existing `pw_emu` Python launcher/connector and its unit tests; use Bazel Python rules to package/run them and declare the simavr runtime dependency.
   - Run the full ATmega2560 Pigweed module test suite and the RPC/transfer integration probes under simavr.
   - Replace ad-hoc host `g++` test compilation with `cc_test` targets using upstream Pigweed dependencies.

5. **Generated code and Arduino export**
   - Model protobuf/PWPB/raw-RPC generation as declared Bazel actions with explicit inputs, tools, and outputs.
   - Build the Arduino export staging tree from Bazel targets; preserve the standalone consumer probe and Arduino CLI compilation.
   - No generated file may be produced as an undocumented side effect of configuring or building another target.

6. **Resource reporting**
   - Make `avr-size`, `avr-objdump`, `avr-objcopy`, and GCC stack-usage reports Bazel actions or runfiles-driven Bazel tests.
   - Preserve Flash/static SRAM gates and distinguish individual stack frames from a measured runtime stack watermark.

## Migration sequence

| Stage | Deliverable | Exit criteria |
|---|---|---|
| 0 | Inventory and Bazel toolchain design | Every current CMake target, source, compile definition, include path, generated file, and CI command is mapped to a Bazel target/action |
| 1 | AVR toolchain and configuration | `toolchains_avr` is registered; Bazel compiles/links ATmega2560 C firmware and the port's C++17 header overlay is validated |
| 2 | Pigweed and backend graph | All currently selected upstream modules and local AVR backends build as Bazel targets with the same backend/configuration semantics |
| 3 | Firmware and test binaries | Firmware and test runner match the CMake build's required sources/flags; simavr suite passes in both CRC variants |
| 4 | RPC/transfer probes and generated bindings | Both upstream probes compile/run under simavr; protobuf generation is fully declared |
| 5 | pw_emu and host tests | Host runner, ATmega2560 test firmware, Python adapter and integration suite are Bazel-owned; SimAVR runtime is a declared hermetic dependency |
| 6 | Arduino export and resource gates | Bazel produces the export package, Arduino consumer probe and resource reports; Mega compilation passes |
| 7 | Remove CMake | Delete root `CMakeLists.txt`, `avr-toolchain.cmake`, and all CMake/Ninja CI/developer instructions and dependencies |

Stages may be split across multiple PRs, but stage 7 is the completion condition. Do not delete CMake before every required Bazel target and CI gate is passing.

## Non-negotiable constraints

- Use ATmega2560 as the sole supported and validated MCU target in this migration. Do not add ATmega1284P or smaller AVR targets as alternate validation platforms.
- Preserve both CRC32 configurations: `PW_CHECKSUM_CRC32_1BITS` and `PW_CHECKSUM_CRC32_4BITS`.
- Do not replace upstream Pigweed APIs with port-local duplicates.
- Do not add test code or test dependencies to production targets.
- Preserve static allocation and the current cooperative no-RTOS execution model.
- Do not claim a build is validated until the actual Bazel target and simavr runtime test pass.
- Keep the Bzlmod lockfile committed and enforce `--lockfile_mode=error` in CI.
- No CMake fallback is permitted in the final state.

## Verified status — 2026-11-30

This status is based on the repository files inspected on this date. It records implementation evidence, not an inferred completion percentage.

| Area | Evidence in repository | Status |
|---|---|---|
| Bzlmod and dependency lock | `MODULE.bazel`, committed `MODULE.bazel.lock`, CI check with `--lockfile_mode=error` | Implemented |
| Bazel version | `.bazelversion` pins Bazel 9.3.3; CI uses Bazelisk/setup-bazel | Implemented |
| Host peripheral adapters | `pw_analog_avr/BUILD.bazel`, `pw_digital_io_avr/BUILD.bazel`, `pw_spi_avr/BUILD.bazel` | Partial |
| Host tests | `tests/host/BUILD.bazel` defines upstream peripheral integration, AVR log-level filter, and AVR backend/atomic-shim regression `cc_test` targets | Partial |
| AVR cross-toolchain | Bzlmod `toolchains_avr` 0.1.2 registers its C/C++ toolchain; `//:atmega2560` selects GCC 15.2.0 / AVR-LibC 2.3.1 / binutils 2.46 for the pw_emu C image. Root production C/C++ build still uses system `avr-gcc` and `avr-toolchain.cmake` | Partial (production graph and C++17 overlay not migrated) |
| Firmware and test runner | `//:firmware_mega2560` and `//:test_runner_mega2560` use `avr_cc_binary`; CI now builds and runs the module runner through SimAVR | Implemented in graph; CI validation pending |
| RPC/transfer probes | `//:pw_rpc_upstream_probe_mega2560` and `//:pw_transfer_upstream_probe_mega2560` are declared Bazel targets; their ELF builds and SimAVR UART PASS checks are not yet validated. CMake remains the currently exercised path | Partial |
| Protobuf/PWPB generation | Bazel targets now declare the RPC probe raw-RPC bindings and upstream metric/transfer PWPB, Nanopb, and raw-RPC generation. CI compiled the five protocol targets; CMake generation remains in the active build flow | Partial |
| simavr PTY runner and test firmware | Runner builds with host Bazel C/C++; ATmega2560 firmware uses `toolchains_avr` `avr_cc_binary`; SimAVR source is pinned to `13d4ed3`; ELF parsing uses BCR `elfutils` 0.195 through `@elfutils//:libelf` | Implemented for pw_emu build graph; runtime CI pending |
| Python emulation tests | `//tools/pw_emu_avr:pw_emu_avr_py` and `//tools/pw_emu_avr:simavr_integration_test` use Pigweed's `pw_py_library`/`pw_py_test`; runner, firmware, config and target files are declared runfiles; ELF parser is Bazel-managed | Implemented in Bazel graph; runtime CI pending |
| Arduino export and consumer probe | Still part of the existing non-Bazel build flow | Not migrated |
| Flash/SRAM/stack reports | Existing compiler/resource tooling is not yet modeled as Bazel actions | Not migrated |
| CMake removal | Root `CMakeLists.txt`, `avr-toolchain.cmake`, and CMake developer instructions remain; CI no longer installs CMake/Ninja | Partial |

### CI boundary

The current CI invokes Bazel for host peripheral tests, AVR backend/atomic-shim tests, the SimAVR PTY runner, the ATmega2560 pw_emu firmware, RPC/transfer probes, production firmware, protocol generation, and the complete module test runner. The runner is executed with the system SimAVR CLI. The latest runner-target commits are awaiting a complete CI run; no successful Bazel runner execution is claimed yet. Arduino export and resource reports are still outside the Bazel graph, and root CMake files remain. A green Bazel host test therefore does **not** mean the port is pure Bazel.

### Remaining work, in execution order

1. Migrate production firmware, test runner, RPC/transfer probes and the rest of the C/C++ graph to the registered `toolchains_avr` toolchain. The pw_emu firmware already uses `avr_cc_binary`; the production graph still needs Bazel targets, C++17 freestanding header overlay, MCU flags and linker options.
2. Convert every selected Pigweed module and local AVR backend needed by production firmware and test binaries into Bazel targets. Preserve both CRC32 configurations, no-heap/cooperative constraints and the reviewed upstream patch.
3. Build the complete ATmega2560 firmware and test runner with Bazel, then prove parity against the current CMake build (sources, defines, include paths, link flags and output/resource budgets).
4. Validate the Bazel RPC and cooperative Transfer probe ELF targets and their SimAVR UART PASS checks; then remove the corresponding CMake probe/protocol-generation actions. The protocol-generation targets are declared and their first CI build succeeded, but the generated-header path assertion and probe validation remain in progress.
5. Validate the Bazel-managed elfutils/libelf dependency in both CRC variants and remove any remaining undeclared host dependencies from the simulator runner.
6. Migrate Arduino export staging, standalone Arduino consumer compilation, Flash/SRAM reports and stack-usage artifacts to Bazel.
7. Only after all targets and CI gates pass, remove root and emulator CMake projects, `avr-toolchain.cmake`, CMake/Ninja dependencies and obsolete developer instructions.

### Completion gate

Pure Bazel is complete only when a clean checkout can build, test, simulate, generate protocol code, export the Arduino library and produce resource reports using Bazel alone. No CMake fallback, direct `avr-g++` build path, or undocumented generated-file side effect may remain. Both CRC32 variants must pass. ATmega2560 is the sole supported and validated MCU target; smaller AVR targets are not accepted as alternate probes.


## Incremental migration record — host backend tests

The CI step that previously invoked a hand-written `g++` command for `tests/host/test_avr_port_backends.cpp` now runs `bazel test //tests/host:avr_port_backends_test`. The test target owns its source list, test-only stub headers, compile definitions, and include flags; the timer, SPI, GPIO, and atomic-shim implementation sources are exposed by small Bazel filegroups. This is a host-only test target and does not add test code or dependencies to production firmware.

This is an incremental conversion only. It does not migrate the AVR cross toolchain, firmware/test-runner link, protocol generation, simavr runner, Arduino export, or resource reports. The PR's Bazel CI result is the first validation gate; no successful Bazel execution is claimed until that run completes successfully.


## Incremental migration record — simavr host runner

The host-only `simavr_pty_runner` is declared as `//tools/pw_emu_avr:simavr_pty_runner`, and the ATmega2560 firmware is `//tools/pw_emu_avr:test_firmware_mega2560`. CI builds both with Bazel. The firmware target uses the BCR `toolchains_avr` 0.1.2 module, registers the upstream C/C++ toolchain and selects the ATmega2560 platform; the previous hand-written GCC archive and compiler action have been removed. The registered distribution provides GCC 15.2.0, not the previously hand-pinned GCC 16.1.0; production compiler version alignment remains open. The `tools/pw_emu_avr/CMakeLists.txt` subproject has been deleted after both the firmware build and the full SimAVR integration suite passed.

SimAVR is now a Bazel-built library from a pinned upstream commit, configured for the ATmega2560 core only. The host runner now consumes elfutils 0.195 through Bzlmod (`@elfutils//:libelf`); CI validation of the newly pinned dependency is pending.


## Incremental migration record — ATmega2560-only pw_emu coverage

The simulator target matrix and integration suite now use ATmega2560 exclusively. The former ATmega328P test firmware was removed after its UART lifecycle, GPIO, EEPROM and crash-diagnostic behaviors were consolidated into the ATmega2560 firmware; UART1 coverage remains in the same image. CI builds only this firmware target. This removes smaller-MCU simulator configurations and the emulator CMake subproject. The firmware and Python test suite are Bazel-owned; elfutils/libelf is now a Bzlmod dependency and awaits CI validation.


## Superseded migration record — hand-pinned AVR compiler action

An earlier intermediate revision introduced a custom Bazel action around a SHA-256-pinned AVR GCC 16.1.0 archive. That implementation was subsequently removed in favor of the registered BCR `toolchains_avr` 0.1.2 C/C++ toolchain. The current pw_emu firmware target uses the upstream `avr_cc_binary` rule and the registered GCC 15.2.0 / AVR-LibC 2.3.1 / binutils 2.46 distribution. Do not restore the hand-written compiler action or archive. Compiler-version alignment with the production CMake toolchain remains a separate migration task.

## Incremental migration record — Bazel-owned pw_emu Python suite

The AVR adapter is now a Pigweed `pw_py_library` target and its complete unittest integration suite is a `pw_py_test` target. The test declares the Bazel-built runner, ATmega2560 firmware, root `pigweed.json`, and MCU target configuration as runfiles. The test resolves runner/firmware paths from Bazel's runfiles environment, and its CLI subprocess inherits the test's Python import paths. CI no longer invokes `python -m unittest` or `py_compile` directly; the `pw_py_test` suite passed with the rest of the ATmega2560 CRC32 matrix. The Bazel graph now resolves elfutils/libelf through Bzlmod; CI must still validate this dependency in both CRC variants.


## Incremental migration record — source-built SimAVR

The host runner no longer links Ubuntu's packaged `libsimavr`. Bzlmod pins upstream SimAVR commit `13d4ed32433ad7a37bb757b7e0f7dbb5373396c0`, applies a small core-registry patch containing only `mega2560`, and builds the upstream simulator C sources as `@simavr_source//:simavr`. CI no longer installs `libsimavr-dev`. SimAVR's ELF parser now links to the BCR `elfutils` 0.195 module through `@elfutils//:libelf`; no host `libelf-dev` package is required for the pw_emu runner. The remaining external host runtime libraries and the system `simavr` CLI used by legacy production probes must be addressed as the CMake production graph migrates.


## Incremental migration record — production telemetry firmware

The production telemetry application now has a Bazel target, `//:firmware_mega2560`, using the registered `toolchains_avr` `avr_cc_binary` rule and the explicit ATmega2560 platform selected by `--config=avr`. Its sources, freestanding C++17 flags, AVR C++ header overlay, linker garbage collection, and upstream Pigweed dependencies are declared in the root `BUILD.bazel`. The CRC32 implementation is selected with the `AVR_CRC32_IMPL` build define, and CI builds this target for both existing matrix variants.

This is the first production firmware target migrated from the root CMake graph. It does not yet replace the CMake firmware build, prove output/resource parity, or migrate the test runner, RPC/transfer probes, generated protocol code, Arduino export, or resource reports. The target's first CI result is pending; do not treat the existence of the Bazel rule as validation.


## Incremental migration record — raw RPC protocol generation

The canonical `tests/rpc_probe.proto` schema now has a Bazel `proto_library` target and Pigweed's pinned upstream `raw_rpc_proto_library` generator at `//tests:rpc_probe_raw_rpc`. The same CI gate builds Pigweed's upstream `@pigweed//pw_metric:metric_service_pwpb` and `@pigweed//pw_metric:metric_service_nanopb` targets, which own the metric-service PWPB, raw-RPC and Nanopb generated bindings. No hand-written protoc command or checked-in generated source is introduced. CI verifies the custom raw-RPC header output in both CRC32 matrix variants.

This migrates RPC-probe raw service generation and validates the upstream metric-service PWPB/Nanopb generation graph under Bazel. It does not yet migrate the AVR RPC/transfer probe executable/link targets or Arduino export staging to Bazel. Those remain separate tasks; CMake is retained until those consumers use declared Bazel outputs and pass the ATmega2560 integration tests.


## Incremental migration record — upstream RPC probe Bazel target

The ATmega2560 upstream RPC integration probe now has a declared `avr_cc_binary` target, `//:pw_rpc_upstream_probe_mega2560`. It consumes `//tests:rpc_probe_raw_rpc`, upstream Pigweed RPC/raw APIs, HDLC RPC channel output, and the upstream metric service. The ATmega2560 platform selects Pigweed's `use_global_mutex_false` constraint to preserve the single-owner-loop, no-global-mutex configuration. CI builds the probe in both CRC32 variants and checks the ELF output.

The protocol-generation CI gate also explicitly builds Pigweed's transfer PWPB and raw-RPC generated targets (`@pigweed//pw_transfer:transfer_pwpb` and `@pigweed//pw_transfer:transfer_raw_rpc`). The transfer AVR executable is not migrated yet: the pinned upstream `pw_transfer:core` Bazel target currently has hard dependencies on binary semaphore, timed thread notification and thread-core targets, while the AVR CMake graph removes those dependencies and substitutes the cooperative/no-lock configuration. A correct Bazel migration must express that configuration in the Bazel dependency graph; it must not link host/threaded backends or hide the mismatch with a wrapper. Root CMake remains until this is resolved and the probe passes on ATmega2560.


## Incremental migration record — cooperative upstream pw_transfer Bazel target

The cooperative transfer implementation is now exposed through a Bzlmod local repository rule in `tools/bazel/pw_transfer.bzl`. It copies the pinned upstream Pigweed `pw_transfer` sources and public headers, applies only the reviewed `pw_transfer/` hunks from the existing compatibility patch, and declares a Bazel `cc_library`. It does not maintain a second transfer implementation. The rule works both when this repository is the workspace root and when it is nested at `third_party/avr_pigweed_port`.

The ATmega2560 target `//:pw_transfer_upstream_probe_mega2560` links that cooperative upstream library, the local AVR system-clock and system-timer backends, upstream RPC/HDLC, and memory streams. The AVR Bazel configuration selects the local Pigweed chrono backends; the transfer library receives the same cooperative queue sizing and probe-only diagnostics definitions used by the CMake integration target. CI now requests the transfer probe ELF in both CRC32 variants.

This is a build-graph migration attempt, not a validation claim. The probe remains built by CMake as well until Bazel compilation and the SimAVR UART PASS marker are both verified. The root CMake target graph, Arduino export and resource reporting remain outstanding.


## Incremental migration record — full AVR module test runner

The former CMake `test_runner.elf` now has a Bazel `avr_cc_binary` target, `//:test_runner_mega2560`, using the registered ATmega2560 toolchain. The target declares the Pigweed module test source, C++ ABI stubs, local AVR chrono/log/metric/crypto backends, upstream Pigweed dependencies, and the upstream ring-buffer implementation. The crypto and ring-buffer modules are exposed through local Bazel package overlays referencing the pinned Pigweed submodule; no duplicate implementation is introduced. CI now builds this target and executes the resulting ELF under SimAVR instead of configuring/building the CMake runner.

The Bazel target is not yet validated: its CI run has not completed. The package overlays and dependency labels must be corrected against actual compiler output before the CMake runner can be removed. The export package and resource-report actions remain outstanding.
