# Pure Bazel migration for the AVR Pigweed Port

## Objective

Bazel and Bzlmod own the complete software build and validation lifecycle:
dependency resolution, AVR and host compilation, protocol generation, tests,
SimAVR, Arduino packaging and consumer compilation, and resource reports.
The supported MCU remains **ATmega2560 only**.

The port uses upstream Pigweed as the implementation of RPC, Transfer,
containers, chrono, logging, metrics, and the other selected modules. AVR
hardware backends are local only where hardware-specific behavior is required.
There is no legacy RPC dispatcher, compatibility RPC path, local Pigweed
checkout, CMake/Ninja build, or source-mutating bootstrap.

## Pinned dependency graph

- Pigweed: `247492d08e49dc912bc60e855b57c542a84257df`, resolved once by
  `git_override` in `MODULE.bazel`.
- AVR standard library: `avr-libstdcpp` commit
  `e4355030ec32212570ae1a3d21a267a2265fdd5e`, exposed as
  `@avr_libstdcpp//:avr_libstdcpp`.
- AVR compiler, binutils and avr-libc: Bzlmod `toolchains_avr` 0.1.2,
  GCC 15.2.0; selected through the ATmega2560 platform.
- Arduino CLI: 1.6.0 archive with SHA-256 verification.
- ArduinoCore-avr: pinned Git commit, version 1.8.8.
- SimAVR: pinned Git commit, built with Bazel.
- Nanopb and protobuf: pinned through Bzlmod.

The repository intentionally does not commit Bazel's generated `MODULE.bazel.lock`.
CI resolves the exact pinned Bzlmod graph with `--lockfile_mode=update`, then
runs resolution again with `--lockfile_mode=error` to verify that the generated
lockfile is stable. The resolved lockfile is archived as a CI artifact; it is
not pushed back to the branch.

Pigweed AVR adaptations are four reviewed patches applied to that one upstream
source tree during Bzlmod resolution. The Transfer BUILD patch adds
`pw_transfer_avr` and the separate test-only `pw_transfer_avr_test` target
inside Pigweed's canonical repository. Production consumers do not receive
the test queue hooks.

## Bazel targets and validation

| Capability | Bazel target or mechanism |
|---|---|
| Production ATmega2560 firmware | `//:firmware_mega2560` |
| Upstream RPC and HDLC probe | `//:pw_rpc_upstream_probe_mega2560` |
| Cooperative Transfer probe | `//:pw_transfer_upstream_probe_mega2560` |
| Production Transfer API probe | `//:pw_transfer_production_api_probe_mega2560` |
| On-device module test runner | `//:test_runner_mega2560` |
| Host backend and cooperative Transfer tests | `//tests/host:all`, using Pigweed `pw_unit_test` |
| SimAVR runtime integration | `//:pw_rpc_upstream_probe_simavr_test`, `//:pw_transfer_upstream_probe_simavr_test`, `//:pw_transfer_production_api_probe_simavr_test`, `//:test_runner_simavr_test` |
| Arduino export | `//:arduino_library_export` |
| Arduino CLI consumer compilation | `//:arduino_cli_consumer_checks` |
| Flash and static SRAM reports | `//:firmware_memory_report`, `//:test_runner_memory_report` |
| Compiler-measured stack usage | `//:avr_stack_usage_report` |

CI runs both `PW_CHECKSUM_CRC32_1BITS` and `PW_CHECKSUM_CRC32_4BITS`.
Both host unit tests and the AVR on-device suite use Pigweed `pw_unit_test`.
The AVR runner selects the `light` backend, limits the fixture memory pool to
128 bytes, and routes `SimplePrintingEventHandler` output through a fixed UART
callback. Its custom `main()` only performs hardware startup, registers the
handler, and emits the SimAVR completion marker; test registration and
execution are owned by Pigweed. The deterministic
`pw_chrono_avr_StepMillis` hook is exposed only when `PW_CHRONO_AVR_TEST` is
defined and is not part of production clock builds.

The static stack report compiles the declared AVR source and consumer sets
with a separate `-Os`, non-LTO, no-inlining configuration. It reports measured
compiler frames and known call paths; recursion, indirect calls and dynamic
frames limit the bound. SimAVR stack watermarks are runtime observations, not
static worst-case guarantees. Flash, static SRAM, compiler stack analysis and
runtime watermarks must remain separate measurements.

## STL integration

The port uses the pinned upstream `avr-libstdcpp` C++20 headers and required
support sources. The isolated AVR probe exercises `std::array`,
`std::optional`, `std::string_view`, `std::exchange`, algorithms, type
traits, numeric limits and the AVR libc formatting path.

Production buffers remain fixed-capacity and statically allocated. The port
does not substitute `pw::Vector` for `std::vector`, modify `namespace std`,
or introduce heap-backed containers into firmware. The AVR atomic ABI backend
is kept only where required by the compiler/runtime and Pigweed's metric
implementation; it is not an alternate STL implementation.

## Arduino packaging

`arduino_export_manifest` collects the declared C/C++ source and header
closure, including generated Pigweed protobuf bindings. The Bazel
`export_data` attribute declares the library metadata, public umbrella
headers, Nanopb metadata and example sketch. The Python action only stages,
renames `.cc` sources for Arduino CLI, validates the package and performs the
freestanding STL audit; it does not generate source examples or metadata and
does not invoke `protoc`.

The export contains two separate Arduino libraries: `PigweedAVR` and
`Nanopb`. Consumer sketches and compile probes use the same pinned AVR
toolchain and Bzlmod-resolved dependencies as the firmware build.

The exporter still contains explicit packaging filters for selected Pigweed
modules and unsupported/host-only translation units. These are package
selection rules, not alternative implementations or build-system fallbacks;
they should be reduced only when the Bazel dependency closure and consumer
compilation prove the replacement safe.

## Remaining validation boundary

The software build graph is Bazel-owned. The remaining release validation is
physical hardware testing: UART/HDLC interoperability with the downstream
application, and device-level Flash, SRAM and stack measurements under the
actual application workload.

The AVR port does not claim to implement the MCU-to-daemon metrics transport
or Gateway integration; those are cross-repository integration tasks. Host
utilities such as ELF analysis remain host-side and are not firmware
dependencies.

## Completion criteria

The Pure Bazel software migration is complete when a clean checkout passes,
with a freshly generated lockfile revalidated in strict mode and both CRC variants:

1. Bzlmod dependency resolution and pinned-source audit.
2. AVR C++20 STL probe, production firmware and all AVR probes.
3. Host `pw_unit_test` and SimAVR integration suites.
4. Arduino export and Arduino CLI consumer compilation.
5. Flash, static SRAM and compiler stack-usage reports.
6. Export-content and no-legacy-build-system audits.

No merge is implied by a green CI run. ATmega2560 remains the only supported
AVR target, and physical hardware interoperability remains a separate gate.
