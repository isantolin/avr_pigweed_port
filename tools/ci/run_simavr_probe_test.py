#!/usr/bin/env python3
"""Hermetic Bazel test driver running an AVR ELF under simavr_pty_runner."""
from __future__ import annotations

import argparse
import json
import os
import select
import socket
import subprocess
import sys
import tempfile
import time
from pathlib import Path

from pw_emu_avr.simavr import SimavrMonitorClient


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser()
    parser.add_argument(
        "--runner",
        default=os.environ.get("SIMAVR_PTY_RUNNER", ""),
        help="Path to simavr_pty_runner executable",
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
        "--timeout",
        type=float,
        default=float(os.environ.get("AVR_PROBE_TIMEOUT_SEC", "60")),
        help="Maximum execution time in seconds",
    )
    return parser.parse_args()


def main() -> int:
    args = parse_args()
    runner = Path(args.runner).resolve()
    firmware = Path(args.firmware).resolve()
    if not runner.is_file():
        print(f"ERROR: simavr runner not found: {runner}", file=sys.stderr)
        return 2
    if not firmware.is_file():
        print(f"ERROR: firmware ELF not found: {firmware}", file=sys.stderr)
        return 2
    if not args.expected_marker:
        print("ERROR: --expected-marker is required", file=sys.stderr)
        return 2

    with tempfile.TemporaryDirectory(prefix="avr_probe_") as tmp:
        wdir = Path(tmp)
        channels_file = wdir / "channels.json"
        diagnostics_file = wdir / "diagnostics.json"
        cmd = [
            str(runner),
            "--mcu",
            "atmega2560",
            "--frequency",
            "16000000",
            "--firmware",
            str(firmware),
            "--uart-channel",
            "uart0:0:pty",
            "--channels-file",
            str(channels_file),
            "--diagnostics-file",
            str(diagnostics_file),
            "--monitor-port",
            "0",
            "--pause",
        ]
        proc = subprocess.Popen(
            cmd,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            text=True,
        )
        pty_fd: int | None = None
        captured = bytearray()
        try:
            startup_deadline = time.monotonic() + 10.0
            while not channels_file.is_file():
                if proc.poll() is not None:
                    _, err_out = proc.communicate(timeout=2.0)
                    print(
                        f"ERROR: simavr_pty_runner exited early ({proc.returncode}):\n{err_out}",
                        file=sys.stderr,
                    )
                    return 1
                if time.monotonic() >= startup_deadline:
                    print("ERROR: timed out waiting for channels.json", file=sys.stderr)
                    return 1
                time.sleep(0.02)

            meta = json.loads(channels_file.read_text(encoding="utf-8"))
            pty_path = meta["uarts"]["uart0"]["path"]
            mon_host = str(meta["monitor"]["host"])
            mon_port = int(meta["monitor"]["port"])

            # Open the PTY slave before resuming CPU so zero early TX bytes drop.
            pty_fd = os.open(pty_path, os.O_RDONLY | os.O_NOCTTY | os.O_NONBLOCK)

            with socket.create_connection((mon_host, mon_port), timeout=5.0) as sock:
                sock.settimeout(5.0)
                stream = sock.makefile("rwb", buffering=0)
                try:
                    SimavrMonitorClient(stream).request("cont")
                finally:
                    stream.close()

            deadline = time.monotonic() + args.timeout
            marker_bytes = args.expected_marker.encode("utf-8")
            marker_seen_at: float | None = None

            while time.monotonic() < deadline:
                ready, _, _ = select.select([pty_fd], [], [], 0.05)
                if ready:
                    while True:
                        try:
                            chunk = os.read(pty_fd, 4096)
                        except BlockingIOError:
                            break
                        except OSError:
                            chunk = b""
                        if not chunk:
                            break
                        captured.extend(chunk)

                if marker_seen_at is None and marker_bytes in captured:
                    marker_seen_at = time.monotonic()

                if proc.poll() is not None:
                    # Drain any remaining buffered PTY bytes after exit.
                    while True:
                        try:
                            chunk = os.read(pty_fd, 4096)
                            if not chunk:
                                break
                            captured.extend(chunk)
                        except OSError:
                            break
                    break

                # If the firmware emitted the pass marker and spins in an idle loop
                # rather than sleeping with interrupts disabled, stop cleanly after
                # draining trailing newline/log bytes.
                if marker_seen_at is not None and (time.monotonic() - marker_seen_at) >= 0.25:
                    try:
                        with socket.create_connection((mon_host, mon_port), timeout=2.0) as sock:
                            sock.settimeout(2.0)
                            stream = sock.makefile("rwb", buffering=0)
                            try:
                                SimavrMonitorClient(stream).request("quit")
                            finally:
                                stream.close()
                    except Exception:
                        proc.terminate()
                    proc.wait(timeout=5.0)
                    break
        finally:
            if pty_fd is not None:
                try:
                    os.close(pty_fd)
                except OSError:
                    pass
            if proc.poll() is None:
                proc.kill()
                proc.wait(timeout=2.0)

        _, stderr_text = proc.communicate(timeout=2.0)
        uart_text = captured.decode("utf-8", errors="replace")
        sys.stdout.write(uart_text)
        if not uart_text.endswith("\n"):
            sys.stdout.write("\n")
        if stderr_text.strip():
            sys.stderr.write(stderr_text)

        crashed = False
        if diagnostics_file.is_file():
            diag = json.loads(diagnostics_file.read_text(encoding="utf-8"))
            crashed = bool(diag.get("crashed", False))
            print(
                f"[simavr diagnostics] min_sp={diag.get('min_sp')} "
                f"crashed={crashed}"
            )

        if crashed:
            print("ERROR: AVR firmware crashed during simulation", file=sys.stderr)
            return 1
        if args.expected_marker not in uart_text:
            print(
                f"ERROR: expected marker {args.expected_marker!r} not found in UART0 output",
                file=sys.stderr,
            )
            return 1
        return 0


if __name__ == "__main__":
    raise SystemExit(main())
