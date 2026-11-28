# Pure Bazel migration for the AVR Pigweed Port

## Objective

Make Bazel the only supported build and test orchestrator for this repository. The final state must not require CMake, Ninja, or `avr-toolchain.cmake` to configure, compile, link, test, measure, or package the port.

This is a build-system migration, not a change to the runtime architecture. Keep upstream Pigweed as the implementation of `pw_rpc`, `pw_transfer`, `pw::Vector`, `pw::chrono::SystemTimer`, and the existing selected modules.

## Current baseline (2026-11-28)

The repository already has Bzlmod and Bazel 9.3.3, but Bazel is only used for the host peripheral adapter test:

- `MODULE.bazel` and `MODULE.bazel.lock` resolve Pigweed, rules_cc, platforms, protobuf, and nanopb.
- `//tests/host:peripheral_backends_upstream_test` compiles the upstream-Pigweed digital IO, SPI, and analog adapter integration test.
- `pw_analog_avr/BUILD.bazel`, `pw_digital_io_avr/BUILD.bazel`, and `pw_spi_avr/BUILD.bazel` expose partial Bazel targets.
- The actual firmware, module test runner, RPC/transfer probes, and simavr PTY runner are still configured or built through CMake or direct compiler commands.
- `tools/pw_emu_avr/CMakeLists.txt` is a second independent CMake project.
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
   - Use explicit target configurations for ATmega2560 application firmware and ATmega1284P isolated RPC/transfer probes.
   - Keep probes and all tests out of production firmware dependencies.

4. **Simulation and tests**
   - Build the host-side simavr PTY runner with Bazel.
   - Keep the existing `pw_emu` Python launcher/connector and its unit tests; use Bazel Python rules to package/run them and declare the simavr runtime dependency.
   - Run the full ATmega2560 Pigweed module test suite and the isolated ATmega1284P RPC/transfer probes under simavr.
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
| 1 | AVR toolchain and configuration | Bazel can compile/link a minimal AVR C and C++17 firmware for ATmega2560 and ATmega1284P |
| 2 | Pigweed and backend graph | All currently selected upstream modules and local AVR backends build as Bazel targets with the same backend/configuration semantics |
| 3 | Firmware and test binaries | Firmware and test runner match the CMake build's required sources/flags; simavr suite passes in both CRC variants |
| 4 | RPC/transfer probes and generated bindings | Both upstream probes compile/run under simavr; protobuf generation is fully declared |
| 5 | pw_emu and host tests | PTY runner and Python tests are Bazel-owned; no direct compiler invocation remains in CI |
| 6 | Arduino export and resource gates | Bazel produces the export package, Arduino consumer probe and resource reports; Mega compilation passes |
| 7 | Remove CMake | Delete root and pw_emu CMakeLists, `avr-toolchain.cmake`, and all CMake/Ninja CI/developer instructions and dependencies |

Stages may be split across multiple PRs, but stage 7 is the completion condition. Do not delete CMake before every required Bazel target and CI gate is passing.

## Non-negotiable constraints

- Keep ATmega2560 as the minimum supported application target. Smaller AVRs remain allowed only for isolated probes where explicitly documented.
- Preserve both CRC32 configurations: `PW_CHECKSUM_CRC32_1BITS` and `PW_CHECKSUM_CRC32_4BITS`.
- Do not replace upstream Pigweed APIs with port-local duplicates.
- Do not add test code or test dependencies to production targets.
- Preserve static allocation and the current cooperative no-RTOS execution model.
- Do not claim a build is validated until the actual Bazel target and simavr runtime test pass.
- Keep the Bzlmod lockfile committed and enforce `--lockfile_mode=error` in CI.
- No CMake fallback is permitted in the final state.

## Current status

Inventory/design baseline recorded. The migration is not complete: current Bazel coverage is limited to host peripheral integration. Work must proceed through the stages above, with CI green at each incremental PR and CMake removal only in the final stage.
