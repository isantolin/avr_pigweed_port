#!/usr/bin/env python3
"""Audit C++ ABI/runtime symbols in AVR ELF outputs using pinned Bazel binutils."""
from __future__ import annotations

import argparse
import os
import subprocess
import sys
from pathlib import Path


def resolve_nm() -> str:
    runfile = os.environ.get("AVR_NM_RUNFILE")
    if not runfile:
        raise RuntimeError("AVR_NM_RUNFILE was not supplied by the Bazel target")
    path = Path(runfile)
    if not path.is_absolute():
        root = os.environ.get("RUNFILES_DIR") or os.environ.get("TEST_SRCDIR")
        path = Path(root) / path if root else Path.cwd() / path
    if not path.is_file():
        raise RuntimeError(f"Bazel-provided avr-nm is missing: {path}")
    return str(path)


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("elfs", nargs="+", type=Path)
    args = parser.parse_args()
    nm = resolve_nm()
    args.output.mkdir(parents=True, exist_ok=True)
    for elf in args.elfs:
        if not elf.is_file() or elf.stat().st_size == 0:
            parser.error(f"ELF is missing or empty: {elf}")
        name = elf.stem
        undefined = subprocess.run(
            [nm, "-C", "-u", str(elf)], check=True, capture_output=True, text=True
        ).stdout
        defined = subprocess.run(
            [nm, "-C", "--defined-only", str(elf)], check=True, capture_output=True, text=True
        ).stdout
        (args.output / f"{name}.undefined.txt").write_text(undefined, encoding="utf-8")
        (args.output / f"{name}.defined.txt").write_text(defined, encoding="utf-8")
        runtime = [
            "=== Undefined C++ ABI/runtime symbols ===",
            *[
                line
                for line in undefined.splitlines()
                if any(token in line for token in ("__cxa_", "operator delete", "operator new", "__atomic_"))
            ],
            "=== Defined C++ ABI/runtime symbols ===",
            *[
                line
                for line in defined.splitlines()
                if any(token in line for token in ("__cxa_", "operator delete", "operator new", "__atomic_"))
            ],
        ]
        (args.output / f"{name}.runtime-symbols.txt").write_text(
            "\n".join(runtime) + "\n", encoding="utf-8"
        )
        print(f"Audited {elf}")
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except (OSError, RuntimeError, subprocess.CalledProcessError) as exc:
        print(f"AVR ABI audit failed: {exc}", file=sys.stderr)
        raise SystemExit(1)
