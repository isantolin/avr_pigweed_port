#!/usr/bin/env python3
"""Convert an ESP-IDF sdkconfig file into the generated sdkconfig.h header."""

from __future__ import annotations

import argparse
from pathlib import Path


def convert(source: Path) -> str:
    definitions: list[str] = [
        "/* Generated from the pinned ESP-IDF sdkconfig; do not edit. */",
        "#pragma once",
        "",
    ]
    for raw_line in source.read_text(encoding="utf-8").splitlines():
        line = raw_line.strip()
        if not line or line.startswith("#"):
            continue
        if not line.startswith("CONFIG_") or "=" not in line:
            continue
        key, value = line.split("=", 1)
        if not key.replace("_", "").isalnum():
            raise ValueError(f"Invalid Kconfig symbol: {key!r}")
        if value == "y":
            definitions.append(f"#define {key} 1")
        elif value == "n":
            definitions.append(f"/* {key} is not set */")
        elif value.startswith('"') and value.endswith('"'):
            definitions.append(f"#define {key} {value}")
        else:
            definitions.append(f"#define {key} {value}")
    definitions.append("")
    return "\n".join(definitions)


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("input", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    args.output.write_text(convert(args.input), encoding="utf-8")


if __name__ == "__main__":
    main()
