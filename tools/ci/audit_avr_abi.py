#!/usr/bin/env python3
"""Audit AVR C++ ABI symbols with the binutils pinned by toolchains_avr."""
from __future__ import annotations

import os
import re
import subprocess
import sys
from pathlib import Path


def _runfiles_root() -> Path:
    """Resolve Bazel runfiles for both `bazel run` and `bazel test`."""
    configured = os.environ.get("RUNFILES_DIR") or os.environ.get("TEST_SRCDIR")
    if configured:
        return Path(configured)

    # `bazel run` does not guarantee RUNFILES_DIR/TEST_SRCDIR. The Python
    # launcher executes this source from its sibling .runfiles tree instead.
    source = Path(__file__).resolve()
    for parent in source.parents:
        if parent.name.endswith(".runfiles"):
            return parent
    raise RuntimeError("Cannot locate Bazel runfiles directory")


def main() -> int:
    runfiles = _runfiles_root()
    nm_runfile = os.environ["AVR_NM_RUNFILE"]
    nm = runfiles / nm_runfile
    if not nm.is_file():
        raise FileNotFoundError(f"Pinned avr-nm runfile does not exist: {nm}")

    output = Path(sys.argv[1])
    output.mkdir(parents=True, exist_ok=True)
    pattern = re.compile(r"(__cxa_|operator delete|operator new|__atomic_)")
    for elf in map(Path, sys.argv[2:]):
        if not elf.is_file():
            raise FileNotFoundError(elf)
        name = elf.stem
        undefined = subprocess.run(
            [str(nm), "-C", "-u", str(elf)],
            check=True,
            capture_output=True,
            text=True,
        ).stdout
        defined = subprocess.run(
            [str(nm), "-C", "--defined-only", str(elf)],
            check=True,
            capture_output=True,
            text=True,
        ).stdout
        (output / f"{name}.undefined.txt").write_text(undefined, encoding="utf-8")
        (output / f"{name}.defined.txt").write_text(defined, encoding="utf-8")
        report = ["=== Undefined C++ ABI/runtime symbols ==="]
        report += [line for line in undefined.splitlines() if pattern.search(line)]
        report += ["=== Defined C++ ABI/runtime symbols ==="]
        report += [line for line in defined.splitlines() if pattern.search(line)]
        (output / f"{name}.runtime-symbols.txt").write_text(
            "\n".join(report) + "\n",
            encoding="utf-8",
        )
        print(f"Audited {elf}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
