#!/usr/bin/env python3
"""Audit AVR C++ ABI symbols with the binutils pinned by toolchains_avr."""
from __future__ import annotations

import os
import re
import subprocess
import sys
from pathlib import Path


def _find_nm() -> Path:
    """Resolve the declared avr-nm runfile without assuming Bazel env vars."""
    runfile = os.environ["AVR_NM_RUNFILE"]
    candidates: list[Path] = []

    for variable in ("RUNFILES_DIR", "TEST_SRCDIR", "JAVA_RUNFILES"):
        value = os.environ.get(variable)
        if value:
            candidates.append(Path(value))

    # bazel run may omit RUNFILES_DIR. Its launcher and runfiles tree are
    # siblings; use argv[0] because rules_python may stage __file__ elsewhere.
    launcher = Path(sys.argv[0]).absolute()
    candidates.extend((Path(str(launcher) + ".runfiles"), launcher.parent / (launcher.name + ".runfiles")))

    # Inspect the Python bootstrap and working directory too. Do not resolve
    # symlinks: doing so can leave the runfiles tree.
    for source in (Path(__file__).absolute(), Path.cwd()):
        for parent in (source, *source.parents):
            if parent.name.endswith(".runfiles"):
                candidates.append(parent)

    for root in candidates:
        candidate = root / runfile
        if candidate.is_file():
            return candidate

    manifest = os.environ.get("RUNFILES_MANIFEST_FILE")
    if manifest:
        manifest_path = Path(manifest)
        if manifest_path.is_file():
            for line in manifest_path.read_text(encoding="utf-8").splitlines():
                key, _, value = line.partition(" ")
                if key == runfile and value and Path(value).is_file():
                    return Path(value)

    checked = ", ".join(str(root / runfile) for root in candidates)
    raise RuntimeError(
        f"Cannot resolve pinned avr-nm runfile {runfile!r}; "
        f"checked runfiles candidates: {checked or '<none>'}"
    )


def main() -> int:
    nm = _find_nm()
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
            "\\n".join(report) + "\\n",
            encoding="utf-8",
        )
        print(f"Audited {elf}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
