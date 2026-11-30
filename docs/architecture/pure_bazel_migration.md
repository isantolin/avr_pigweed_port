# Pure Bazel migration for the AVR Pigweed Port

## Objective

Make Bazel the only supported build and test orchestrator for this repository. The final state must not require CMake, Ninja, or `avr-toolchain.cmake` to configure, compile, link, test, measure, or package the port.

This is a build-system migration, not a change to the runtime architecture. Keep upstream Pigweed as the implementation of `pw_rpc`, `pw_transfer`, `pw::Vector`, `pw::chrono::SystemTimer`, and the existing selected modules.

## Current baseline (2026-11-30)

The repository already has Bzlmod and Bazel 9.3.3, but Bazel is only used for the host peripheral adapter test:

- `MODULE.bazel` and `MODULE.bazel.lock` resolve Pigweed, rules_cc, platforms, protobuf, and nanopb.
- `//tests/host:peripheral_backends_upstream_test` compiles the upstream-Pigweed digital IO, SPI, and analog adapter integration test.
- `pw_analog_avr/BUILD.bazel`, `pw_digital_io_avr/BUILD.bazel`, and `pw_spi_avr/BUILD.bazel` expose partial Bazel targets.
- The actual firmware, module test runner, RPC/transfer probes, and simavr PTY runner are still configured or built through CMake or direct compiler commands. The host AVR-backend regression executable is now declared as `//tests/host:avr_port_backends_test` and invoked through Bazel CI.
- `tools/pw_emu_avr/CMakeLists.txt` remains temporarily for the single ATmega2560 pw_emu test-firmware image; the host `simavr_pty_runner` is a Bazel target.
- CI installs CMake/Ninja, configures the AVR toolchain with `avr-toolchain.cmake`, and uses `cmake --build`.

Therefore the port is **not yet Bazel-native**. Existing Bazel files are partial integration and do not satisfy the pure-Bazel requirement.

## Required final build graph

Bazel targets must own the full build graph, including toolchain selection, compile flags, source dependencies, generated protocol bindings, link options, and output artifacts.

1. **AVR toolchain**
   - Register a hermetic/reproducible AVR GCC toolchain for supported AVR targets.
   - Select MCU, F_CPU, C/C++ language modes, ABI flags, linker script/options, and versioned freestanding C++17 headers through Bazel platforms/config settings and toolchain providers.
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
| 1 | AVR toolchain and configuration | Bazel can compile/link a minimal AVR C and C++17 firmware for ATmega2560 |
| 2 | Pigweed and backend graph | All currently selected upstream modules and local AVR backends build as Bazel targets with the same backend/configuration semantics |
| 3 | Firmware and test binaries | Firmware and test runner match the CMake build's required sources/flags; simavr suite passes in both CRC variants |
| 4 | RPC/transfer probes and generated bindings | Both upstream probes compile/run under simavr; protobuf generation is fully declared |
| 5 | pw_emu and host tests | PTY runner and Python tests are Bazel-owned; no direct compiler invocation remains in CI |
| 6 | Arduino export and resource gates | Bazel produces the export package, Arduino consumer probe and resource reports; Mega compilation passes |
| 7 | Remove CMake | Delete root and pw_emu CMakeLists, `avr-toolchain.cmake`, and all CMake/Ninja CI/developer instructions and dependencies |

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

## Verified status — 2026-11-29

This status is based on the repository files inspected on this date. It records implementation evidence, not an inferred completion percentage.

| Area | Evidence in repository | Status |
|---|---|---|
| Bzlmod and dependency lock | `MODULE.bazel`, committed `MODULE.bazel.lock`, CI check with `--lockfile_mode=error` | Implemented |
| Bazel version | `.bazelversion` pins Bazel 9.3.3; CI uses Bazelisk/setup-bazel | Implemented |
| Host peripheral adapters | `pw_analog_avr/BUILD.bazel`, `pw_digital_io_avr/BUILD.bazel`, `pw_spi_avr/BUILD.bazel` | Partial |
| Host tests | `tests/host/BUILD.bazel` defines upstream peripheral integration, AVR log-level filter, and AVR backend/atomic-shim regression `cc_test` targets | Partial |
| AVR cross-toolchain | CI still installs system `gcc-avr`; root build still uses `avr-toolchain.cmake` | Not migrated |
| Firmware and test runner | Root `CMakeLists.txt` remains the build entry point | Not migrated |
| RPC/transfer probes | Current CI still reaches these through the CMake build/test flow | Not migrated |
| Protobuf/PWPB generation | Root CMake flow still configures Pigweed generation and Python paths | Not migrated |
| simavr PTY runner and test firmware | `//tools/pw_emu_avr:simavr_pty_runner` is a Bazel `cc_binary`; one ATmega2560 firmware covers UART0/UART1, GPIO, EEPROM and crash paths but is still built by CMake; SimAVR is resolved through `/usr` | Partial (non-hermetic system dependency; firmware not Bazel-owned) |
| Python emulation tests | The complete pw_emu suite now targets ATmega2560 only, but CI still invokes Python directly | Not migrated |
| Arduino export and consumer probe | Still part of the existing non-Bazel build flow | Not migrated |
| Flash/SRAM/stack reports | Existing compiler/resource tooling is not yet modeled as Bazel actions | Not migrated |
| CMake removal | Root and `tools/pw_emu_avr` CMake projects, toolchain file and CI commands remain | Not started |

### CI boundary

The current CI invokes Bazel for the host peripheral targets, AVR backend/atomic-shim host regression target, the host simavr PTY runner, and lockfile reproducibility check. The AVR application firmware, test runner, and both upstream RPC/transfer probes are configured for ATmega2560; ATmega1284P is not an alternate integration target. The runner's SimAVR headers and shared library are exposed through a local Bazel external repository rooted at `/usr`; this removes absolute include/library paths from compiler actions but remains tied to the Ubuntu runner image and is not hermetic. CI separately installs `cmake`, `ninja-build`, AVR GCC, SimAVR and protocol tooling; CMake still builds AVR firmware and pw_emu test-firmware images, while the ATmega2560 pw_emu firmware is built by a temporary CMake subproject and the Python suite is still invoked directly. A green Bazel host test therefore does **not** validate the firmware, RPC/transfer probes, emulation suite, Arduino export or resource gates.

### Remaining work, in execution order

1. Implement and register a reproducible AVR GCC toolchain in Bazel for ATmega2560 only. The toolchain must own compiler, assembler, linker, sysroot/headers, MCU flags and linker options.
2. Convert every selected Pigweed module and local AVR backend needed by production firmware and test binaries into Bazel targets. Preserve both CRC32 configurations, no-heap/cooperative constraints and the reviewed upstream patch.
3. Build the complete ATmega2560 firmware and test runner with Bazel, then prove parity against the current CMake build (sources, defines, include paths, link flags and output/resource budgets).
4. Migrate upstream RPC/transfer probes and Nanopb/PWPB/raw-RPC code generation to declared Bazel actions with explicit inputs/outputs.
5. Migrate the simavr PTY runner and `pw_emu` Python package/tests to Bazel-owned targets; remove direct host compiler invocations from CI.
6. Migrate Arduino export staging, standalone Arduino consumer compilation, Flash/SRAM reports and stack-usage artifacts to Bazel.
7. Only after all targets and CI gates pass, remove root and emulator CMake projects, `avr-toolchain.cmake`, CMake/Ninja dependencies and obsolete developer instructions.

### Completion gate

Pure Bazel is complete only when a clean checkout can build, test, simulate, generate protocol code, export the Arduino library and produce resource reports using Bazel alone. No CMake fallback, direct `avr-g++` build path, or undocumented generated-file side effect may remain. Both CRC32 variants must pass. ATmega2560 is the sole supported and validated MCU target; smaller AVR targets are not accepted as alternate probes.


## Incremental migration record — host backend tests

The CI step that previously invoked a hand-written `g++` command for `tests/host/test_avr_port_backends.cpp` now runs `bazel test //tests/host:avr_port_backends_test`. The test target owns its source list, test-only stub headers, compile definitions, and include flags; the timer, SPI, GPIO, and atomic-shim implementation sources are exposed by small Bazel filegroups. This is a host-only test target and does not add test code or dependencies to production firmware.

This is an incremental conversion only. It does not migrate the AVR cross toolchain, firmware/test-runner link, protocol generation, simavr runner, Arduino export, or resource reports. The PR's Bazel CI result is the first validation gate; no successful Bazel execution is claimed until that run completes successfully.


## Incremental migration record — simavr host runner

The host-only `simavr_pty_runner` is now declared as `//tools/pw_emu_avr:simavr_pty_runner` and CI builds it with Bazel. The Python integration suite accepts the Bazel-produced executable through `PW_EMU_AVR_RUNNER`. The old CMake target for the host runner was removed; `tools/pw_emu_avr/CMakeLists.txt` remains only to produce the AVR test-firmware ELF images.

This is a transitional host target, not yet a hermetic simavr toolchain: CI installs `libsimavr-dev`, and the target currently consumes the runner's system headers and libraries. The Python suite is still launched directly, and the AVR test firmware is still built by CMake. Those are explicit remaining migrations, not completed Bazel work.


## Incremental migration record — ATmega2560-only pw_emu coverage

The simulator target matrix and integration suite now use ATmega2560 exclusively. The former ATmega328P test firmware was removed after its UART lifecycle, GPIO, EEPROM and crash-diagnostic behaviors were consolidated into the ATmega2560 firmware; UART1 coverage remains in the same image. CI builds only this firmware target. This removes smaller-MCU simulator configurations, but does not yet make the firmware Bazel-owned: the temporary `tools/pw_emu_avr/CMakeLists.txt` and direct Python test invocation remain until equivalent Bazel actions and runfiles are validated.
