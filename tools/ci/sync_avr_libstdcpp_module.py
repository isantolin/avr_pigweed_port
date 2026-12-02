#!/usr/bin/env python3
"""Materialize the pinned avr-libstdc++ GCC 15 tree as a local Bzlmod module."""

from pathlib import Path
import shutil

ROOT = Path(__file__).resolve().parents[2]
AVR_LIB_ROOT = ROOT / "third_party" / "avr-libstdcpp"
MODULE_ROOT = ROOT / "tools" / "bazel" / "avr_libstdcpp_module"


def sync_avr_libstdcpp_module() -> None:
    # Remove any legacy unversioned include/examples trees from earlier layouts.
    for obsolete in ("include", "examples"):
        shutil.rmtree(MODULE_ROOT / obsolete, ignore_errors=True)

    source = AVR_LIB_ROOT / "gcc15"
    destination = MODULE_ROOT / "gcc15"
    if not source.is_dir():
        raise FileNotFoundError(f"Missing pinned avr-libstdcpp directory: {source}")
    shutil.rmtree(destination, ignore_errors=True)
    shutil.copytree(source, destination)


if __name__ == "__main__":
    sync_avr_libstdcpp_module()
