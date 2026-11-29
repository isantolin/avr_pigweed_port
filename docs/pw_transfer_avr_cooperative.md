# Cooperative upstream `pw_transfer` on AVR

## Decision

The AVR port uses **upstream Pigweed `pw_rpc` and `pw_transfer` only**. The repository-specific `pw_rpc_avr` dispatcher has been removed: it is not built, tested, exported, or retained as a fallback.

The MCU transport remains UART + upstream `pw_hdlc`. RPC packets are carried by `pw_hdlc::RpcChannelOutput` and dispatched by `pw::rpc::Server` / `pw::rpc::Client`. File/data transfer uses upstream `pw_transfer::TransferService` and `pw_transfer::Client` over those same RPC channels.

Pinned Pigweed revision for this implementation:

`247492d08e49dc912bc60e855b57c542a84257df`

## AVR constraints

The implementation must remain suitable for bare-metal AVR:

- No operating-system threads and no blocking transfer-thread run loop.
- No heap allocation in the transfer event path.
- Fixed-size event and chunk storage.
- Explicit processing budget in the MCU main loop.
- One active transfer role per `TransferThread`: client **or** server, never both at once.
- The same `Thread<1, 1>` object can be reused for client and server work sequentially after the previous transfer releases its role.

`Thread<1, 1>` describes one client context and one server context in the upstream API; it does **not** mean that both roles may execute concurrently. The AVR cooperative role arbiter enforces the stricter single-active-role rule.

## Cooperative event processing

The AVR patch is applied to the exact pinned Pigweed source by `tools/ci/apply_pigweed_patches.py`, the single source of truth for every Pigweed source modification (including the 16-bit `pw_tokenizer` argument-type fix). The patch is idempotent and is guarded by the upstream source signatures. `patches/0001-avr-pw-transfer-and-protobuf.patch` is the reviewable rendering of that scripted delta; `tools/ci/check_pigweed_patches.sh` (run in CI) fails if a second script run changes the tree or if the `.patch` file is stale. Regenerate it with `tools/ci/check_pigweed_patches.sh --update`.

The cooperative implementation provides:

- `Status Poll(size_t budget = 1)`: process no more than the supplied number of queued events, then check transfer timeouts.
- A fixed ring queue, default capacity **2**.
- Per-slot fixed chunk storage, default **128 bytes**, so event payload pointers do not outlive the upstream staging buffer.
- `Status::Unavailable()` when accepted events remain after the processing budget.
- `Status::ResourceExhausted()` when the bounded queue overflows or an event payload exceeds its slot storage.
- Explicit rejection of a second pending stream mutation and a second pending resource-status callback rather than overwriting staged upstream state.
- A client/server role arbiter keyed by role and session ID. Retransmissions for the active session remain valid; a conflicting role/session is rejected.
- Timeout processing through upstream `HandleTimeouts()` from `Poll()`.

On overflow, accepted events are processed in bounded order, pending callbacks are completed with an error where possible, active transfers are aborted with `ResourceExhausted`, and cooperative role/staging state is reset. The implementation must fail the transfer rather than silently lose a chunk or corrupt an upstream stream.

The MCU main loop is responsible for calling `Poll(budget)` regularly. It must not call the blocking upstream `Run()` path.

## RPC and transfer validation

The port contains two different probes because the RPC endpoint and transfer endpoint have different resource requirements.

### Upstream RPC probe

`tests/pw_rpc_upstream_probe.cpp` exercises:

- Upstream `pw::rpc::Server` and `pw::rpc::Client`.
- Unary request/response.
- Bidirectional raw streaming.
- Real HDLC encode/decode loopback between the client and server channel outputs.
- Generated service registration and response completion.

The two-endpoint HDLC/RPC runtime probe is built and executed on ATmega1284P because the combined upstream client/server call state exceeds the 2 KiB SRAM limit of ATmega328P. The ATmega328P build still compiles the port's normal firmware and test runner; Its UART result marker is emitted only after all runtime assertions pass.

### Upstream transfer probe

`tests/pw_transfer_upstream_probe.cpp` exercises:

- A real upstream `pw_transfer::TransferService` and `pw_transfer::Client`.
- Complete read and write transfers, cancellation of an in-flight read, successful recovery after a dropped response, and retry exhaustion with a deadline error.
- HDLC framing and upstream RPC packet dispatch in both directions.
- Cooperative event polling with a bounded processing budget.
- Resource-status callback staging and duplicate rejection.
- Sequential reuse of the same two transfer-thread objects with their roles reversed: the first endpoint starts as client and then becomes server, while the second starts as server and then becomes client.

The loopback probe uses separate `Thread<1, 1>` instances for the two simulated endpoints. That is intentional: one endpoint is a client and the other is a server during a transfer. A single AVR `Thread<1, 1>` is not permitted to run both roles concurrently.

The end-to-end transfer probe is built for ATmega1284P (16 KiB SRAM) to provide enough memory for both simulated endpoints and the complete upstream RPC/transfer state. The runtime probe also deliberately fills the bounded event queue, verifies an explicit RESOURCE_EXHAUSTED result, and confirms that polling resets the queue for later transfers. The complete Bridge firmware footprint, worst-case stack, and hardware UART/HDLC validation remain release gates.

CI runs both `PW_CHECKSUM_CRC32_1BITS` and `PW_CHECKSUM_CRC32_4BITS`. The firmware UART pass marker, rather than simavr's terminal process status after firmware shutdown, is the runtime-probe result.

## Arduino library export

The Arduino export must contain:

- Upstream `pw_rpc` server **and client** sources and raw RPC interfaces.
- Upstream `pw_transfer` public headers and implementation sources.
- The generated `pw_transfer` PWPB and raw-RPC headers from the CMake build.
- The AVR cooperative compile definitions: `PW_TRANSFER_COOPERATIVE=1`, queue capacity 2, chunk storage 128 bytes.
- The upstream HDLC/RPC headers exposed by `PigweedAVR.h`.

The exporter refuses to package `pw_transfer` if the pinned-source cooperative patch or generated protocol headers are missing. This prevents exporting a header-only API that cannot be linked or a blocking upstream thread implementation that is unsuitable for AVR.

## Bridge integration contract

The port provides the transport and transfer implementation; the Bridge firmware still owns its application resource handlers. The Bridge should:

1. Own one statically allocated `pw::transfer::Thread<1, 1>` and call `Poll(budget)` from its cooperative main loop.
2. Register upstream `TransferService` handlers for resources that the MPU is allowed to read or write.
3. Use the upstream `pw_transfer::Client` for MCU-initiated transfers.
4. Never start a client transfer while a server transfer is active on that same thread.
5. Keep existing unary RPCs for small control operations; use `pw_transfer` for bounded, chunked file/data movement where its retry, timeout, and flow-control semantics add value.

The existing `FileSystemService.Read` server stream is not automatically equivalent to `pw_transfer`. Migrating it requires matching resource IDs, read/write handler lifetimes, MPU-side transfer support, and end-to-end tests. It must not be silently replaced by a second, uncoordinated file-transfer path.

## Remaining release gates

The following automated gates are complete on the current integrated revision:

- Both CRC configurations (\`PW_CHECKSUM_CRC32_1BITS\` and \`PW_CHECKSUM_CRC32_4BITS\`) pass.
- CI compiles and links \`tests/arduino_transfer_export_probe\` against the exported Arduino library for the minimum supported ATmega2560 target.
- The complete BridgeControl firmware compiles for Mega 2560; CI records Flash and static SRAM usage.
- simavr runs the Mega BridgeControl firmware and records a runtime stack watermark.
- The cooperative transfer probe verifies cancellation, retry recovery, queue overflow handling, and sequential client/server role reuse on one \`Thread<1, 1>\`. The two-endpoint transfer probe uses ATmega1284P because its simulated client and server state does not fit in the Mega's SRAM budget.

**Remaining release gate:** integrate the MCU and MPU implementations on a physical Arduino Mega 2560 over the real UART/HDLC transport. CI and simavr do not replace this hardware test.

No production-readiness claim should be made until the physical UART/HDLC gate passes.


## AVR memory-class compatibility

Arduino Mega 2560 (ATmega2560) is the minimum supported application target.
ATmega32U4 is not part of the supported target or CI test matrix.

The BridgeControl firmware resource report and simavr stack analysis from
\`arduino-yun-bridge2\` CI run
[46211244110](https://github.com/isantolin/arduino-yun-bridge2/actions/runs/46211244110)
record:

| Measurement | Result |
|---|---:|
| Flash used | 140,302 / 253,952 bytes (55.2%) |
| Static SRAM used | 5,940 / 8,192 bytes (72.5%) |
| Static SRAM remaining | 2,252 bytes |
| Runtime stack peak (simavr) | 1,468 bytes |
| Stack budget reported by simavr | 2,266 bytes |
| Stack margin reported by simavr | 798 bytes |

The stack figure is an emulated runtime measurement, not a physical-board
measurement. The transfer loopback probe remains on ATmega1284P; the Mega
export probe proves the Arduino library compiles and links on the minimum
application target, but does not claim that a complete two-endpoint transfer
loopback fits or runs on the Mega.