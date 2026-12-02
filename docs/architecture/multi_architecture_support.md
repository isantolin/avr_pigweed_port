# Multi-architecture Pigweed support

## Scope

Extend this repository from its current ATmega2560-only implementation to support the additional MCU families already used by Arduino Yun Bridge:

- **AVR:** ATmega2560 remains supported and must not regress.
- **SAMD:** SAMD21, Cortex-M0+, using the Arduino SAMD core's board/runtime sources.
- **ESP32:** ESP32-S3, Xtensa LX7, using the Arduino-ESP32 core/runtime sources.

This is a multi-architecture extension of the Pigweed port. The repository name may remain unchanged for compatibility, but its supported target matrix and public Bazel APIs must describe all supported architectures.

## Build-system contract

All three targets must be built from the repository's single Bazel/Bzlmod graph. The implementation must not reintroduce arduino-cli, CMake, Ninja, ESP-IDF's CMake project build, Make-based core builds, hand-written shell compilation/archive loops, a second Pigweed checkout, architecture-specific Pigweed source copies, post-checkout source mutation, or generated compatibility overlays.

Arduino core sources, SDK headers, linker scripts, startup code, compiler, binutils, and board metadata must be pinned and declared as Bazel repositories or first-party Bazel targets. Toolchain selection must use Bazel platforms and registered C/C++ toolchains. The SAMD21 and ESP32-S3 C++ toolchains are registered in `tools/bazel/BUILD.bazel`. The SAMD21 MKR WiFi 1010 and Nano ESP32 firmware/image targets are now declared in Bazel, with pinned Arduino cores, the shared ArduinoCore-API, compiler toolchains, startup/linker inputs and ESP32-S3 SDK libraries. Their successful clean-cache compilation and linking remain acceptance gates; declared targets are not evidence of completed runtime integration.

## Architecture separation

The three targets must share upstream Pigweed APIs and common portable libraries, while selecting hardware backends through target platforms:

- SAMD21: Cortex-M0+ toolchain, SAMD21 startup/linker/runtime, interrupt-safe clock and UART backends. The existing Bridge uses an Arduino-millis-backed monotonic clock because the SAMD newlib gettimeofday stub is not a usable clock source.
- ESP32-S3: Xtensa toolchain, ESP32-S3 startup/linker/runtime and UART backend. The existing Bridge uses the ESP-IDF monotonic clock through the C++ standard library clock implementation; validate this against the pinned ESP32-S3 runtime.
- AVR: retain the existing ATmega2560-specific clock, cooperative transfer, memory, and SimAVR validation.

Hardware-specific code must live in separately selectable backend packages; do not use preprocessor compatibility layers that emulate one MCU's peripheral model on another MCU.

## Required public Bazel surface

Provide explicit platform targets and firmware/test targets for each supported MCU. Initial acceptance targets:

- `//platforms:samd21` and a SAMD21 firmware target;
- `//platforms:esp32s3` and an ESP32-S3 firmware target;
- existing `//:atmega2560` and all existing AVR firmware/test targets.

Target names are provisional until the toolchain and board identity are confirmed by checked-in board definitions. Do not publish a target as supported until it builds from a clean Bazel cache.

## Acceptance gates

1. Bazel 9 + Bzlmod resolves one upstream Pigweed revision for all architectures.
2. SAMD21 produces a board-linked ELF using the pinned SAMD21G18A startup and MKR WiFi 1010 linker script.
3. Each platform selects exactly one matching C/C++ toolchain.
4. Each platform builds a minimal freestanding firmware image with its real startup and linker configuration.
5. Common Pigweed RPC/HDLC sources compile for each architecture without copying or patching a second Pigweed tree.
6. Hardware backends compile only for their compatible target platform.
7. Host tests cover portable code and backend contracts.
8. CI checks the three target builds independently and retains the existing AVR SimAVR, CRC32, memory, and stack checks.
9. The Bridge consumes the port's Bazel targets directly; it does not rebuild Pigweed by manually compiling source files or invoking arduino-cli.

## Known baseline from the Bridge

The Bridge's current 32-bit toolchain logic identifies the relevant targets as SAMD21 and ESP32-S3. It previously used a modern `arm-none-eabi` toolchain for SAMD21 and an `xtensa-esp32s3-elf` toolchain for ESP32-S3. Its clock selection differs between those MCUs. Those observations define the initial migration scope, not proof that the new port already supports either target.
