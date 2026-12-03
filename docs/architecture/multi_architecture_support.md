# ESP32-S3 platform work

## Scope

This document describes the experimental ESP32-S3 integration carried
alongside the AVR port. It does not expand the supported MCU scope of
`avr_pigweed_port`: ATmega2560 remains its only supported AVR target.

SAMD21 is intentionally not part of this repository's platform matrix. It
should be integrated in the application/Bridge repository against upstream
Pigweed and its own ARM Cortex-M0+ toolchain, Arduino core, startup code,
linker configuration, and hardware backends.

## Build-system contract

The ESP32-S3 experiment uses the repository's Bazel/Bzlmod graph. It must not
introduce arduino-cli, CMake, Ninja, an ESP-IDF CMake project build, Make-based
core builds, shell compiler/archive loops, a second Pigweed checkout,
architecture-specific Pigweed source copies, or generated compatibility
overlays.

Arduino core sources, SDK headers, linker scripts, startup code, compiler,
binutils, and board metadata must be pinned and declared as Bazel repositories
or first-party Bazel targets. Toolchain selection uses a Bazel platform and a
registered C/C++ toolchain.

## Architecture separation

- **AVR:** ATmega2560 remains the only supported target in this port, with its
  existing clock, cooperative transfer, memory, and SimAVR validation.
- **ESP32-S3:** experimental Xtensa LX7 integration using the matching
  Arduino-ESP32 core, ESP-IDF SDK libraries, and Xtensa toolchain.

Hardware-specific code belongs in separately selectable backend packages.
The ESP32-S3 work must not introduce SAMD or ARM toolchain dependencies into
the AVR build graph.

## Acceptance gates

1. Bzlmod resolves one upstream Pigweed revision.
2. The ESP32-S3 platform selects exactly its matching C/C++ toolchain.
3. A clean Bazel cache builds and links the Nano ESP32 image using pinned SDK
   inputs.
4. Clock, UART, logging, interrupt, and other hardware backends compile for
   their intended target.
5. Host tests cover portable code and backend contracts.
6. CI retains all AVR CRC32, firmware, SimAVR, memory, and export checks.
7. Physical Nano ESP32 flashing and runtime validation are reported separately
   from CI compilation.
