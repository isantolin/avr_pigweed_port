# AVR simulator backend for `pw_emu`

This directory contains the host-side `libsimavr` runner and Pigweed `pw_emu`
adapter (`pw_emu_avr`) for the ATmega2560 target.

## Boundary

- Firmware remains a normal AVR ELF (or Intel HEX) built by the AVR toolchain.
- `simavr_pty_runner` runs strictly on the host and links to `libsimavr`.
- Up to four AVR USART channels (`0..3`, depending on MCU) can be exposed as
  POSIX PTYs or loopback TCP sockets.
- A synchronous loopback TCP `monitor` channel provides deterministic control
  (`reset`, `pause`, `cont`, `step`, `status`, `stack_stats`, `quit`) and a
  `libsimavr`-backed property model (`/cpu`, `/stack`, `/sram`, `/io`, `/flash`,
  `/eeprom`, `/gpio/port<A..L>`, `/adc`, `/uart/<name>`).
- Optional native `libsimavr` GDB RSP support (`avr_gdb_init`) exposes a `gdb`
  TCP channel for `pw emu gdb`, `pw emu gdb-cmds`, and `pw emu load`.
- No emulator code, threads, or host dependencies are linked into AVR firmware.

## Build

The host runner, SimAVR, ELF parser, and ATmega2560 test firmware are built by Bazel. The AVR compiler, binutils, and AVR-LibC are resolved through the pinned BCR `toolchains_avr` module; elfutils supplies the host ELF parser as a Bazel dependency. The runner no longer requires host `libelf-dev` or a separately installed SimAVR development package.

For optional interactive GDB sessions, install `gdb-avr` on the host.

From the repository root:

```sh
bazel build //tools/pw_emu_avr:simavr_pty_runner\nbazel build --platforms=//:atmega2560 //tools/pw_emu_avr:test_firmware_mega2560
bazel test //tools/pw_emu_avr:simavr_integration_test --test_output=errors
```

The resulting files are
`bazel-bin/tools/pw_emu_avr/simavr_pty_runner` and
`bazel-bin/tools/pw_emu_avr/test_firmware_mega2560.elf` and `bazel-bin/tools/pw_emu_avr/test_firmware_mega2560.hex`.

## Run standalone

```sh
bazel-bin/tools/pw_emu_avr/simavr_pty_runner \
  --firmware bazel-bin/tools/pw_emu_avr/test_firmware_mega2560.elf \
  --mcu atmega2560 \
  --frequency 16000000 \
  --uart-channel uart0:0:pty \
  --uart-channel uart1:1:tcp \
  --channels-file /tmp/simavr-channels.json \
  --diagnostics-file /tmp/simavr-diagnostics.json \
  --monitor-port 0 \
  --gdb-port 1234
```

`--mcu`, `--frequency`, and at least one `--uart-channel NAME:ID:pty|tcp` are
required. Pass `--pause` to start halted before advancing the MCU. Channel
endpoints are published atomically via `--channels-file`, runtime control
(`reset`, `pause`, `cont`, `step`, `quit`, properties) is handled over the
synchronous TCP `monitor` channel, and `SIGINT`/`SIGTERM` trigger graceful
shutdown and atomic `--diagnostics-file` emission.

## `pw_emu` integration

The repository registers `simavr` in the root `pigweed.json` and provides the
Python adapter as `//tools/pw_emu_avr:pw_emu_avr_py`. The host runner, firmware,
and complete integration suite are Bazel targets; CI executes the suite through
`pw_py_test`. The test target supplies the runner and firmware paths through
Bazel runfiles.

For interactive use of the `pw_emu` CLI outside Bazel, install the pinned
Pigweed environment packages and the local adapter:

```sh
python3 -m pip install -e third_party/pigweed/pw_env_setup/py
python3 -m pip install -e third_party/pigweed/pw_cli/py
python3 -m pip install -e third_party/pigweed/pw_emu/py
python3 -m pip install --no-build-isolation --no-deps -e tools/pw_emu_avr
```

Launch an ELF through the standard `pw_emu` frontend or CLI. The root config
resolves the runner from `PW_EMU_AVR_RUNNER`:

```sh
export PW_EMU_AVR_RUNNER="$PWD/bazel-bin/tools/pw_emu_avr/simavr_pty_runner"
pw emu start --file bazel-bin/tools/pw_emu_avr/test_firmware_mega2560.elf --pause atmega2560
pw emu prop-get /cpu mcu
pw emu resume
pw emu term uart0
pw emu gdb -e bazel-bin/tools/pw_emu_avr/test_firmware_mega2560.elf
pw emu stop
```

The only configured simulator target in `tools/pw_emu_avr/targets.json` is `atmega2560`.

> Note on multi-emulator `pigweed.json` configurations: upstream
> `pw_emu.core.Config` merges top-level `emulators` shallowly. Projects using
> `simavr` alongside `qemu` and/or `renode` in a single config file should list
> all desired backends under `pw.pw_emu.emulators`.

## Diagnostics

`simavr_pty_runner` tracks the runtime AVR stack low-water mark (`min_sp`), peak
call context, and crash snapshots, exposing them live via `/stack` and writing
`diagnostics.json` atomically on exit. `pw_emu_avr.diagnostics.symbolize_diagnostics()`
enriches those records using `avr-nm` and `avr-addr2line`.
