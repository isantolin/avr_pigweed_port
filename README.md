# Pigweed port for 8-bit AVR

A port of selected upstream Pigweed modules for bare-metal ATmega2560. ATmega2560 is the sole supported and validated MCU target. Firmware, RPC/transfer probes, the module test runner, Flash/static-SRAM reports, and Arduino library export are Bazel targets. See [Pure Bazel migration](docs/architecture/pure_bazel_migration.md).

The port uses upstream **`pw_rpc`** and **`pw_transfer`**. The former custom `pw_rpc_avr` dispatcher has been removed; there is no parallel or fallback RPC implementation.

## Architecture

- **Transport:** upstream `pw_hdlc` over a bounded UART `pw::stream` adapter.
- **RPC:** upstream `pw::rpc::Server`, `pw::rpc::Client`, and raw streaming APIs.
- **Transfer:** upstream `pw_transfer::TransferService` and `pw_transfer::Client`, adapted for cooperative bare-metal execution.
- **AVR backends:** local implementations only where hardware-specific behavior is required, including clock, logging, assertions, and UART. The standalone SHA-256 backend uses a 16-word rolling schedule. CI reports Flash and static SRAM; SimAVR runtime stack watermarks are diagnostic measurements.
- **Simulation:** a `pw_emu` launcher/connector backed by `simavr` and a PTY UART.
- **Build:** Bazel 9.3.3 + Bzlmod `toolchains_avr`; Pigweed and `avr-libstdcpp` are pinned and fetched through Bzlmod. The repository has no Git submodules. ATmega2560 is the only supported target.

The Pigweed revision used by the current RPC/transfer work is:

`247492d08e49dc912bc60e855b57c542a84257df`

## AVR standard library integration

The port consumes `avr-libstdcpp` at commit
`e4355030ec32212570ae1a3d21a267a2265fdd5e`, fetched by the local Bzlmod module
and exposed through the stable `@avr_libstdcpp//:avr_libstdcpp` target
(`gcc15/include`). It compiles
its freestanding support sources (`functexcept.cc`, `hash_bytes.cc`, `math.cc`).
The AVR compile/link probe (`//:avr_stdlib_probe_mega2560`) exercises `<bit>`
(`std::endian`), `std::array`, `std::optional`, `std::string_view`,
`std::exchange`, algorithms, initializer lists, type traits, numeric limits,
move utilities, `<cstdint>`, and AVR libc's global `::vsnprintf` formatting
function used by the pinned Pigweed AVR compatibility patch.

Fixed-capacity production buffers use `std::array` in the firmware,
SHA-256 context/schedule, cooperative `pw_transfer` queue, and assert
formatting path. These changes retain static storage; no heap-backed
containers are introduced. The SHA-256 constant table remains in AVR
`PROGMEM`, and CI reports ATmega2560 Flash/SRAM consumption. SimAVR runtime watermarks are collected from the firmware tests.

The exported `pw::Vector` remains Pigweed's bounded container; it is not
confused with or substituted for `std::vector`. The export audit permits
freestanding/fixed-capacity standard-library facilities and rejects
heap-backed standard containers and hosted runtime dependencies from
production exports.

The pinned avr-libstdcpp build configuration deliberately keeps the
complete C99 stdio namespace group disabled: enabling it also imports
`vsscanf`, which the selected avr-libc does not provide. The port therefore
does not define `_GLIBCXX_USE_C99_STDIO` and does not fabricate missing
symbols in `namespace std`. The idempotent AVR Pigweed patch changes the
single `pw_string/format.cc` call from `std::vsnprintf` to avr-libc's
available global `::vsnprintf`; the AVR probe exercises that C library
function directly.

The heap-backed `runtime/new.cpp` and `runtime/atomic.cpp` are deliberately
not included. Production remains statically allocated; `pw_metric_avr`
retains ownership of the AVR atomic ABI shims.

## Bazel AVR toolchain integration

Production firmware, the module test runner, and the pw_emu ATmega2560 firmware use the upstream [toolchains_avr](https://registry.bazel.build/modules/toolchains_avr) Bzlmod module (version 0.1.2). Bazel selects the supported MCU through the root `//:atmega2560` platform; the module provides the AVR C/C++ compiler toolchain and emits ELF and HEX outputs. The former hand-written AVR compiler archive and compiler action have been removed.

Build the simulator firmware with:

```sh
bazel build --config=avr //tools/pw_emu_avr:test_firmware_mega2560
```

The software build and validation lifecycle is Bazel-owned: pinned dependency resolution, firmware, host tests, SimAVR, and Arduino export. Physical UART/HDLC interoperability on downstream hardware remains a separate release-validation gate.

## Bazel host integration
Host unit tests use Pigweed `pw_unit_test`; the ATmega2560 firmware test runner also uses the `light` backend with a fixed UART event handler. The firmware runner keeps a custom hardware `main()`, not a parallel test framework.


The AVR port exposes its upstream-Pigweed peripheral adapters as Bzlmod targets.
Dependency versions and source revisions are pinned in `MODULE.bazel` (including
immutable Git commits and archive checksums). The repository does not commit
`MODULE.bazel.lock`: CI generates a lockfile for that run with Bazel 9.3.3, then
resolves again with `--lockfile_mode=error` to verify stability within the same
CI environment. A fresh checkout therefore performs initial lockfile generation.

Run the host integration test with:

```sh
bazel test --lockfile_mode=error --platforms=//:host_cooperative //tests/host:all --test_output=errors
```

This host test validates the adapter interfaces and is separate from the
ATmega2560 firmware build and the simavr runtime probes below.

## Build for the minimum supported application target (ATmega2560)

Bzlmod resolves the pinned Pigweed and AVR C++ standard-library sources directly; no submodule initialization or source preparation is required.

Build and run all firmware, host tests, memory reports, and hermetic SimAVR probes with Bazel:

```sh
bazel mod deps --lockfile_mode=error
bazel test --lockfile_mode=error --platforms=//:host_cooperative //tests/host:all //:pw_rpc_upstream_probe_simavr_test //:pw_transfer_upstream_probe_simavr_test //:pw_transfer_production_api_probe_simavr_test //:test_runner_simavr_test --test_output=errors
bazel build --config=avr //:firmware_mega2560 //:firmware_memory_report //:test_runner_memory_report //:arduino_library_export
```

CI validates both `PW_CHECKSUM_CRC32_4BITS` and `PW_CHECKSUM_CRC32_1BITS` configurations.

## Upstream RPC validation

`pw_rpc_upstream_probe.elf` is an isolated diagnostic target; CI builds and runs it on ATmega2560 because it contains both RPC endpoints. It exercises unary request/response and bidirectional raw streaming through upstream `pw_rpc` and an HDLC encode/decode loopback.

Run it with:

```sh
bazel build --config=avr //:pw_rpc_upstream_probe_mega2560\nsimavr -m atmega2560 bazel-bin/pw_rpc_upstream_probe_mega2560.elf
```

The firmware emits `PW_RPC_PROBE_PASS` only after the runtime assertions succeed.

## Arduino export consumer probe

The Arduino export CI includes a standalone consumer translation unit at
`tests/arduino_vector_export_probe.cpp`. It includes the exported
`pw_containers/vector.h` directly and instantiates `pw::Vector` with the
same versioned AVR C++20 standard-library headers used by the Arduino build.
This is test-only integration coverage; it is not compiled into the library or
firmware production targets.

## Cooperative `pw_chrono::SystemTimer`

AVR, SAMD21 and ESP32-S3 share one fixed-allocation cooperative implementation
of the upstream `pw::chrono::SystemTimer` facade. Their architecture-specific
clock backends expose a common 1 ms `SystemClock`: AVR extends its millisecond
counter across rollover, SAMD21 atomically extends the Arduino SysTick-derived
`millis()` counter, and ESP32-S3 uses ESP-IDF's 64-bit monotonic
`esp_timer_get_time()`. The application owner loop dispatches callbacks
through `pw::chrono::cooperative::PollSystemTimers()`. Platform critical
sections protect the timer registry; callbacks never run in interrupt context.
Timer lifetime and callback dispatch remain owned by the cooperative loop,
rather than forming a general-purpose ISR timer service.

## Cooperative `pw_transfer`

AVR cannot run Pigweed's blocking transfer-thread loop. Bzlmod applies the reviewed cooperative patch to the exact Git-pinned Pigweed revision during dependency resolution and exposes a bounded cooperative poll API:

```cpp
#include <cstddef>

std::byte chunk_storage[64]{};
std::byte encode_storage[128]{};

pw::transfer::Thread<1, 1> transfer_thread{
    pw::ByteSpan(chunk_storage), pw::ByteSpan(encode_storage)};

pw::transfer::TransferService transfer_service(transfer_thread, 256);
pw::transfer::Client transfer_client(
    rpc_client, channel_id, transfer_thread, 256);

// Call regularly from the cooperative MCU loop.
(void)transfer_thread.Poll(2);
```

A single `Thread<1, 1>` owns one client context and one server context and rejects overlapping staged start events while a transfer start is still pending in the single producer slot. The event queue and chunk storage are statically bounded; overflow and staging conflicts are returned as errors rather than silently dropping data.

Detailed design, constraints, and validation status: [Cooperative upstream pw_transfer on AVR](docs/pw_transfer_avr_cooperative.md).

### End-to-end transfer probe

The full read/write transfer probe is built and run on the supported ATmega2560 target:

```sh
bazel build --config=avr //:pw_transfer_upstream_probe_mega2560
simavr -m atmega2560 bazel-bin/pw_transfer_upstream_probe_mega2560.elf
```

The probe exercises read/write transfers, cancellation, recovery after a dropped response, retry exhaustion/deadline handling, and sequential client/server role reversal on the same two transfer-thread objects.

## Arduino library export

The Arduino library is exported by the Bazel tree-artifact target from the declared transitive C/C++ source closure and Bazel-generated protobuf bindings. The action consumes the single Bzlmod-resolved Pigweed repository and the pinned AVR C++ standard-library repository; it does not invoke `protoc`, mutate a checkout, or rely on an environment-provided source path.

Build the export with:

```sh
bazel build --config=avr //:arduino_library_export
```

The result contains two libraries: `PigweedAVR` and the separate `Nanopb` runtime. `PigweedAVR.h` exposes the cooperative transfer API only for the supported ATmega2560 target.

The exported umbrella header is `PigweedAVR.h`. It exposes upstream RPC on supported Arduino targets and adds cooperative transfer headers/configuration only for ATmega2560. Freestanding, fixed-capacity STL facilities such as `std::array`, algorithms, type traits, and move utilities are supported and may be used in production; heap-backed containers such as `std::vector` and `std::string` remain excluded from production paths unless a separately reviewed allocator/heap policy is introduced. Pigweed's `pw::Vector` remains available as an independent bounded container and is not a substitute for `std::vector`. The package exports the pinned GCC 15 C++20 AVR standard-library headers (`<bit>`, `<new>`, `<array>`) under `PigweedAVR/gcc15/include`; downstream build integrations must select this toolchain and include path rather than silently using the Arduino AVR core's legacy C++11 headers. The export packages the pinned Nanopb C runtime as its own `Nanopb` Arduino library, separate from `PigweedAVR` to avoid duplicate runtime symbols.

## `pw_emu` + simavr

The `tools/pw_emu_avr` directory contains the host-side simavr PTY runner and Pigweed `pw_emu` launcher/connector. It exposes UART as a PTY and supports pause, resume, reset, and process lifecycle handling. The RPC, Transfer and module-runner SimAVR tests also publish per-test runtime stack high-water reports from instruction-sampled SP diagnostics; these are observed watermarks, not static worst-case bounds.

See [tools/pw_emu_avr/README.md](tools/pw_emu_avr/README.md) for setup and usage. CI builds the host runner and ATmega2560 firmware with Bazel, then runs the complete UART0/UART1, GPIO, EEPROM, crash-diagnostics, GDB, and lifecycle suite through `//tools/pw_emu_avr:simavr_integration_test` (`pw_py_test`). SimAVR and its ELF parser are built from pinned upstream sources through Bazel; `elfutils` 0.195 is resolved through Bzlmod, so the pw_emu runner no longer depends on Ubuntu `libelf-dev`.

## Repository layout

- `pw_assert_avr/`, `pw_chrono_avr/`, `pw_crypto_avr/`, `pw_log_avr/`: hardware-specific Pigweed backends.
- `src/`: AVR UART stream, firmware entry point, and C++ ABI support.
- `tests/`: module tests and isolated upstream RPC/transfer probes.
- `tools/ci/`: audits of the Bzlmod-resolved upstream sources.
- `tools/export_arduino_library.py`: Arduino library packaging.
- `tools/pw_emu_avr/`: simavr runner and `pw_emu` integration.

## Current validation boundary

The port's CI validates both CRC32 configurations and runs the full module test suite on the ATmega2560 minimum application target. Upstream RPC and transfer runtime probes run on ATmega2560; CI also checks the Arduino Mega 2560 export syntax and export contents.

Full application-level UART/HDLC interoperability and final-device memory/stack measurements remain separate hardware-validation gates. The isolated probes do not claim to validate a complete downstream application.

## SAMD21 and ESP32-S3 migration (in progress)

The multi-architecture branch defines explicit Bazel hardware platforms for
`//:samd21` (ATSAMD21G18A / Cortex-M0+) and `//:esp32s3` (Xtensa LX7), while
retaining `//:atmega2560` as the supported AVR target.

Pinned Bazel inputs include:

- SAMD21 Arduino core: `arduino/ArduinoCore-samd` commit `6cecaad43b1ecab694b9f53048e7fa0f7a8ce84e`, including the MKR WiFi 1010 variant, CMSIS startup sources and linker scripts.
- Arduino hardware-independent API: `arduino/ArduinoCore-API` commit `0f4e57ea193a00163ae59f0f0ff478feae7eb5db`.
- ESP32-S3 Arduino core: `espressif/arduino-esp32` 4.0.0 commit `bc8ab15634eb0402d39e1e259a5a4a29be3e6e1c`.
- ESP32-S3 prebuilt ESP-IDF 6.1.1 SDK libraries: `esp32s3-libs-4.0.0.zip`, pinned by SHA-256.
- SAMD21: Arm GNU Toolchain 13.2.Rel1, pinned by SHA-256.
- ESP32-S3: Espressif `xtensa-esp-elf` 15.2.0_20251204, pinned by vendor SHA-256.

The branch now declares board-level C++ firmware targets and image-generation
targets: `//:samd21_firmware_mkrwifi1010_artifacts` and
`//:esp32s3_nano_esp32_flash_image`. These targets are not considered
validated until the corresponding Bazel CI actions pass on the branch head.
They currently exercise the Arduino framework and a small set of Pigweed
facilities; they do not yet constitute complete Pigweed RPC/HDLC/Transfer
hardware backends for either MCU.

The SAMD21 and ESP32-S3 targets must not be advertised as production-supported
until the full board runtime, architecture-specific Pigweed backends,
cross-platform RPC/HDLC integration, test coverage, and clean-cache Bazel
builds are validated. No Arduino CLI or CMake build is accepted as a
substitute for those Bazel targets.
