#!/usr/bin/env python3
"""Apply the reviewed AVR compatibility patches to pinned third_party/pigweed."""

from pathlib import Path
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[2]
PW_ROOT = ROOT / "third_party" / "pigweed"
PATCH_FILES = [
    ROOT / "patches" / "0001-avr-pw-transfer-and-protobuf.patch",
    ROOT / "patches" / "0002-avr-pw-metric-no-stl.patch",
    ROOT / "patches" / "0003-avr-pw-base64-no-string-view.patch",
    ROOT / "patches" / "0004-avr-pw-status-no-stl.patch",
    ROOT / "patches" / "0005-avr-pw-span-hdlc-no-stl.patch",
    ROOT / "patches" / "0006-avr-pw-byte-primitives-no-stl.patch",
]
EXPECTED_PIGWEED_SHA = "247492d08e49dc912bc60e855b57c542a84257df"


def main() -> int:
    if not PW_ROOT.is_dir():
        print(f"ERROR: Pigweed directory not found: {PW_ROOT}", file=sys.stderr)
        return 1

    actual_sha = subprocess.check_output(
        ["git", "-C", str(PW_ROOT), "rev-parse", "HEAD"], text=True
    ).strip()
    if actual_sha != EXPECTED_PIGWEED_SHA:
        print(
            f"ERROR: Unexpected Pigweed commit {actual_sha}; expected {EXPECTED_PIGWEED_SHA}",
            file=sys.stderr,
        )
        return 1

    for patch_file in PATCH_FILES:
        # The AVR status patch uses insertion-only hunks so its reverse-check
        # cannot reliably identify an already-applied patch. Detect its unique
        # AVR StatusBase implementation marker instead to keep application
        # strictly idempotent.
        if patch_file.name == "0004-avr-pw-status-no-stl.patch":
            status_base = PW_ROOT / "pw_status" / "public" / "pw_status" / "status_base.h"
            if status_base.is_file() and (
                'return ok() ? "OK" : "NOT OK";' in status_base.read_text()
            ):
                print(f"[apply_pigweed_patches] {patch_file.name} already applied.")
                continue

        if patch_file.name == "0005-avr-pw-span-hdlc-no-stl.patch":
            span_impl = PW_ROOT / "pw_span" / "public" / "pw_span" / "internal" / "span_impl.h"
            if span_impl.is_file() and (
                "AVR implementation deliberately avoids the C++ standard library." in span_impl.read_text()
            ):
                print(f"[apply_pigweed_patches] {patch_file.name} already applied.")
                continue

        if patch_file.name == "0006-avr-pw-byte-primitives-no-stl.patch":
            byte_span = PW_ROOT / "pw_bytes" / "public" / "pw_bytes" / "span.h"
            if byte_span.is_file() and (
                "AVR byte spans use the native 8-bit integer type" in byte_span.read_text()
            ):
                print(f"[apply_pigweed_patches] {patch_file.name} already applied.")
                continue

        if not patch_file.is_file():
            print(f"ERROR: Patch file not found: {patch_file}", file=sys.stderr)
            return 1

        rev_check = subprocess.run(
            ["git", "-C", str(PW_ROOT), "apply", "--reverse", "--check", str(patch_file)],
            capture_output=True,
        )
        if rev_check.returncode == 0:
            print(f"[apply_pigweed_patches] {patch_file.name} already applied.")
            continue

        fwd_check = subprocess.run(
            ["git", "-C", str(PW_ROOT), "apply", "--check", str(patch_file)],
            capture_output=True,
            text=True,
        )
        if fwd_check.returncode != 0:
            print(
                f"ERROR: {patch_file.name} cannot be applied cleanly:\n{fwd_check.stderr}",
                file=sys.stderr,
            )
            return 1

        subprocess.run(
            ["git", "-C", str(PW_ROOT), "apply", str(patch_file)],
            check=True,
            capture_output=True,
        )
        print(f"[apply_pigweed_patches] Applied {patch_file.name}.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
