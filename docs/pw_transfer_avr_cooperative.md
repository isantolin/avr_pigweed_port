# Cooperative upstream `pw_transfer` on AVR

## Source and build ownership

The AVR port consumes one Pigweed source tree: the exact Git commit
`247492d08e49dc912bc60e855b57c542a84257df`, resolved by the root Bzlmod
`git_override`. The reviewed AVR changes, including cooperative transfer and
the Bazel targets, are applied while Bazel resolves `@pigweed`.

There is no Pigweed submodule, patch bootstrap script, copied `pw_transfer`
repository, or legacy dispatcher. Both production and test consumers use the
targets declared directly in `@pigweed//pw_transfer`:

- `pw_transfer_avr` — cooperative implementation for firmware.
- `pw_transfer_avr_test` — same implementation plus deterministic bounded
  queue hooks for host and emulated integration tests.

The targets compile the pinned upstream `pw_transfer` source files directly.
The public API is the upstream Pigweed API; the AVR-specific queue and
cooperative execution changes are applied as a patch to that source.

## AVR execution model

The AVR variant uses a fixed-capacity cooperative event queue and requires the
main loop to call `TransferThread::Poll(budget)`. It does not start an operating
system thread or use the blocking `Run()` loop. The Bazel targets set:

- `PW_TRANSFER_COOPERATIVE=1`
- `PW_TRANSFER_COOPERATIVE_QUEUE_CAPACITY=2`
- `PW_TRANSFER_COOPERATIVE_CHUNK_BUFFER_SIZE=32`

Production firmware depends on `@pigweed//pw_transfer:pw_transfer_avr`.
Only tests depend on `@pigweed//pw_transfer:pw_transfer_avr_test`.

The `CooperativeHandlerRegistration` helper is part of the patched public
transfer headers. It drains queued events around registration changes so a
handler is detached before its lifetime ends.

## Validation

CI validates the same resolved `@pigweed` source for both CRC configurations.
The host test exercises attach/detach ordering, queue draining, queue overflow,
and recovery. ATmega2560 probes compile and link the upstream RPC and
cooperative transfer implementations; SimAVR exercises their end-to-end path.

Runtime stack watermarks are runtime measurements, not a static upper bound.
The physical UART/HDLC test remains a hardware validation gate and is distinct
from Bazel source resolution or simulated execution.

## Build commands

```sh
bazel mod deps --lockfile_mode=error
bazel test --config=host_cooperative //tests/host:cooperative_transfer_host_test
bazel build --config=avr //:pw_transfer_upstream_probe_mega2560
```
