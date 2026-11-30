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
        if not patch_file.is_file():
            print(f"ERROR: Patch file not found: {patch_file}", file=sys.stderr)
            return 1

        # Check if this patch is already applied.
        rev_check = subprocess.run(
            ["git", "-C", str(PW_ROOT), "apply", "--reverse", "--check", str(patch_file)],
            capture_output=True,
        )
        if rev_check.returncode == 0:
            print(f"[apply_pigweed_patches] {patch_file.name} already applied.")
            continue

        # Verify that the patch applies cleanly before changing the worktree.
        fwd_check = subprocess.run(
            ["git", "-C", str(PW_ROOT), "apply", "--check", str(patch_file)],
            capture_output=True,
            text=True,
        )
        if fwd_check.returncode != 0:
            print(
                f"ERROR: {patch_file.name} cannot be applied cleanly:\\n{fwd_check.stderr}",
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

    # Verify that the patch applies cleanly
    fwd_check = subprocess.run(
        ["git", "-C", str(PW_ROOT), "apply", "--check", str(PATCH_FILE)],
        capture_output=True,
        text=True,
    )
    if fwd_check.returncode != 0:
        print(
            f"ERROR: Pigweed AVR patch cannot be applied cleanly:\n{fwd_check.stderr}",
            file=sys.stderr,
        )
        return 1

    # Apply the patch using git apply
    subprocess.run(
        ["git", "-C", str(PW_ROOT), "apply", str(PATCH_FILE)],
        check=True,
        capture_output=True,
    )
    print(f"[apply_pigweed_patches] Applied {PATCH_FILE.name} successfully.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
