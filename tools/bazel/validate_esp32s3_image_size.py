#!/usr/bin/env python3
"""Validate that a generated Nano ESP32 application image fits its partition."""

from pathlib import Path
import sys


def main() -> int:
    if len(sys.argv) != 3:
        print("usage: validate_esp32s3_image_size.py IMAGE MAX_BYTES", file=sys.stderr)
        return 2

    image = Path(sys.argv[1])
    limit = int(sys.argv[2])
    size = image.stat().st_size
    print(f"{image}: {size} bytes (limit: {limit} bytes)")
    if size > limit:
        print(f"error: {image} exceeds the Nano ESP32 application partition", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
