#!/usr/bin/env python3
"""Materialize the pinned avr-libstdc++ submodule as a local Bzlmod module."""

from pathlib import Path
import shutil

ROOT = Path(__file__).resolve().parents[2]
AVR_LIB_ROOT = ROOT / "third_party" / "avr-libstdcpp"
MODULE_ROOT = ROOT / "tools" / "bazel" / "avr_libstdcpp_module"


def sync_avr_libstdcpp_module() -> None:
    for directory in ("include", "gcc15"):
        source = AVR_LIB_ROOT / directory
        destination = MODULE_ROOT / directory
        if not source.is_dir():
            raise FileNotFoundError(f"Missing pinned avr-libstdcpp directory: {source}")
        shutil.rmtree(destination, ignore_errors=True)
        shutil.copytree(source, destination)

    source = AVR_LIB_ROOT / "examples" / "common" / "new.cpp"
    destination = MODULE_ROOT / "examples" / "common" / "new.cpp"
    destination.parent.mkdir(parents=True, exist_ok=True)
    shutil.copy2(source, destination)


if __name__ == "__main__":
    sync_avr_libstdcpp_module()
