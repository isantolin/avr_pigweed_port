#!/usr/bin/env python3
"""Run an AVR firmware probe through Pigweed's pw_emu frontend."""
from __future__ import annotations

import argparse
import json
import os
import sys
import tempfile
import time
from pathlib import Path

from pw_emu.core import Connector, Error
from pw_emu.frontend import Emulator
from pw_emu_avr import SimavrConnector


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser()
    parser.add_argument(
        "--config",
        default=os.environ.get("PW_EMU_AVR_CONFIG", ""),
        help="Pigweed pw_emu configuration file",
    )
    parser.add_argument(
        "--firmware",
        default=os.environ.get("AVR_PROBE_FIRMWARE", ""),
        help="Path to AVR ELF firmware",
    )
    parser.add_argument(
        "--expected-marker",
        default=os.environ.get("AVR_EXPECTED_MARKER", ""),
        help="Substring required in UART0 output",
    )
    parser.add_argument(
        "--failure-marker",
        action="append",
        default=[],
        help="Marker indicating that the firmware completed with a failure",
    )
    parser.add_argument(
        "--timeout",
        type=float,
        default=float(os.environ.get("AVR_PROBE_TIMEOUT_SEC", "60")),
        help="Maximum execution time in seconds",
    )
    return parser.parse_args()


def read_until(
    stream: object,
    marker: bytes,
    failure_markers: list[bytes],
    timeout: float,
    connector: SimavrConnector,
) -> bytes:
    """Read UART until a marker, timeout, or the simulator exits."""
    output = bytearray()
    deadline = time.monotonic() + timeout
    exited_deadline: float | None = None
    while (
        marker not in output
        and not any(failure in output for failure in failure_markers)
        and time.monotonic() < deadline
    ):
        try:
            chunk = stream.read(256)  # type: ignore[attr-defined]
        except (OSError, TimeoutError):
            chunk = b""
        if chunk:
            output.extend(chunk)
        elif not connector.running():
            # Allow buffered socket/PTY bytes to finish draining after exit.
            if exited_deadline is None:
                exited_deadline = min(deadline, time.monotonic() + 0.5)
            elif time.monotonic() >= exited_deadline:
                break
            time.sleep(0.01)
        else:
            time.sleep(0.01)
    return bytes(output)


def make_stack_watermark_report(
    diagnostics: dict[str, object], firmware: Path, expected_marker: str
) -> dict[str, object]:
    """Convert SimAVR's sampled minimum SP into an observed stack watermark."""
    if diagnostics.get("min_sp_valid") is not True:
        raise ValueError("SimAVR did not capture a valid minimum stack pointer")

    min_sp = diagnostics.get("min_sp")
    ramend = diagnostics.get("ramend")
    if type(min_sp) is not int or type(ramend) is not int:
        raise ValueError("SimAVR stack diagnostics are missing integer min_sp/ramend")
    if min_sp < 0 or ramend < min_sp:
        raise ValueError(
            f"Invalid SimAVR stack range: min_sp={min_sp}, ramend={ramend}"
        )

    return {
        "schema_version": 1,
        "measurement": "simavr_runtime_stack_high_water",
        "mcu": "atmega2560",
        "firmware": firmware.name,
        "expected_marker": expected_marker,
        "ramend": ramend,
        "min_sp": min_sp,
        "observed_stack_bytes": ramend - min_sp,
        "peak_pc": diagnostics.get("peak_pc"),
        "crashed": bool(diagnostics.get("crashed", False)),
        "scope": (
            "Observed while this SimAVR test executed; not a static upper bound "
            "for unexecuted paths."
        ),
    }


def publish_stack_watermark_report(report: dict[str, object]) -> None:
    """Publish the runtime measurement as a Bazel undeclared test output."""
    rendered = json.dumps(report, indent=2, sort_keys=True)
    print(
        "[simavr stack watermark] "
        f"observed_stack_bytes={report['observed_stack_bytes']} "
        f"min_sp={report['min_sp']} ramend={report['ramend']} "
        f"peak_pc={report['peak_pc']}"
    )
    output_root = os.environ.get("TEST_UNDECLARED_OUTPUTS_DIR")
    if output_root:
        output_path = Path(output_root) / "simavr_stack_watermark.json"
        output_path.parent.mkdir(parents=True, exist_ok=True)
        output_path.write_text(rendered + "\n", encoding="utf-8")
        print(f"[simavr stack watermark] report={output_path}")


def capture_failure_snapshot(connector: SimavrConnector) -> dict[str, object]:
    """Capture live state, or persisted final state if SimAVR already exited."""
    snapshot: dict[str, object] = {}
    is_running = connector.running()
    snapshot["simavr_running"] = is_running

    # The runner persists diagnostics before exiting on cpu_Done/cpu_Crashed.
    # Read them first so a completed simulator still yields a useful PC/SP.
    diagnostics = connector.get_diagnostics()
    if diagnostics is not None:
        snapshot["diagnostics"] = diagnostics

    if not is_running:
        snapshot["simavr_exited_before_probe_timeout"] = True
        return snapshot

    try:
        connector.pause()
    except (Error, OSError) as exc:  # Preserve the original test failure.
        snapshot["pause_error"] = str(exc)

    try:
        snapshot["cpu"] = connector.status()
    except (Error, OSError) as exc:
        snapshot["status_error"] = str(exc)

    # ATmega2560 data-space addresses from the device register map.
    # Read registers without consuming UDR0 RX data.
    for name, address in (
        ("UCSR0A", 0xC0),
        ("UCSR0B", 0xC1),
        ("UCSR0C", 0xC2),
        ("UBRR0L", 0xC4),
        ("UBRR0H", 0xC5),
    ):
        try:
            snapshot[name] = connector.get_property("/sram", str(address))
        except (Error, OSError) as exc:
            snapshot[f"{name}_error"] = str(exc)

    status_a = snapshot.get("UCSR0A")
    if isinstance(status_a, int):
        snapshot["UDRE0"] = bool(status_a & (1 << 5))
        snapshot["TXC0"] = bool(status_a & (1 << 6))
    status_b = snapshot.get("UCSR0B")
    if isinstance(status_b, int):
        snapshot["TXEN0"] = bool(status_b & (1 << 3))

    for name in (
        "id",
        "type",
        "xon",
        "tx_bytes",
        "tx_queued",
        "rx_bytes",
        "rx_queued",
    ):
        try:
            snapshot[f"uart0_{name}"] = connector.get_property("/uart/uart0", name)
        except (Error, OSError) as exc:
            snapshot[f"uart0_{name}_error"] = str(exc)

    return snapshot


def main() -> int:
    args = parse_args()
    config = Path(args.config).resolve()
    firmware = Path(args.firmware).resolve()
    if not config.is_file():
        print(f"ERROR: pw_emu config not found: {config}", file=sys.stderr)
        return 2
    if not firmware.is_file():
        print(f"ERROR: AVR firmware ELF not found: {firmware}", file=sys.stderr)
        return 2
    if not args.expected_marker:
        print("ERROR: --expected-marker is required", file=sys.stderr)
        return 2

    output = bytearray()
    connector: SimavrConnector | None = None
    failure_snapshot: dict[str, object] | None = None
    failure_markers = [
        marker.encode("utf-8")
        for marker in (
            args.failure_marker
            + [
                item
                for item in os.environ.get("AVR_FAILURE_MARKERS", "").split(",")
                if item
            ]
        )
    ]
    with tempfile.TemporaryDirectory(prefix="avr_probe_") as tmp:
        emu = Emulator(Path(tmp) / "emu", config)
        started = False
        try:
            emu.start("atmega2560", file=firmware, pause=True)
            started = True
            current = Connector.get(Path(tmp) / "emu")
            if not isinstance(current, SimavrConnector):
                raise RuntimeError(
                    f"Expected SimavrConnector, got {type(current).__name__}"
                )
            connector = current

            with emu.get_channel_stream("uart0", timeout=0.1) as uart:
                emu.cont()
                output.extend(
                    read_until(
                        uart,
                        args.expected_marker.encode("utf-8"),
                        failure_markers,
                        args.timeout,
                        connector,
                    )
                )
                if args.expected_marker.encode("utf-8") not in output:
                    failure_snapshot = capture_failure_snapshot(connector)
        except Exception as exc:
            print(f"ERROR: pw_emu SimAVR execution failed: {exc}", file=sys.stderr)
            return 1
        finally:
            if started:
                emu.stop()

        if failure_snapshot is not None:
            print(
                "[simavr failure snapshot] "
                + json.dumps(failure_snapshot, sort_keys=True),
                file=sys.stderr,
            )

        uart_text = output.decode("utf-8", errors="replace")
        failed_marker = next(
            (
                marker.decode("utf-8")
                for marker in failure_markers
                if marker in output
            ),
            None,
        )
        sys.stdout.write(uart_text)
        if not uart_text.endswith("\n"):
            sys.stdout.write("\n")

        diagnostics = connector.get_diagnostics() if connector is not None else None
        if diagnostics is None:
            print("ERROR: SimAVR did not produce stack diagnostics", file=sys.stderr)
            return 1
        try:
            report = make_stack_watermark_report(
                diagnostics, firmware, args.expected_marker
            )
        except ValueError as exc:
            print(f"ERROR: invalid SimAVR stack diagnostics: {exc}", file=sys.stderr)
            return 1

        publish_stack_watermark_report(report)
        if report["crashed"]:
            print("ERROR: AVR firmware crashed during simulation", file=sys.stderr)
            return 1
        if failed_marker is not None:
            print(
                f"ERROR: AVR firmware emitted failure marker {failed_marker!r}",
                file=sys.stderr,
            )
            return 1
        if args.expected_marker not in uart_text:
            print(
                f"ERROR: expected marker {args.expected_marker!r} not found "
                "in UART0 output before timeout",
                file=sys.stderr,
            )
            return 1
        return 0


if __name__ == "__main__":
    raise SystemExit(main())
