#!/usr/bin/env python3
"""Apply the reviewed AVR compatibility patches to pinned third_party/pigweed."""

from pathlib import Path
import subprocess
import sys

from sync_avr_libstdcpp_module import sync_avr_libstdcpp_module

ROOT = Path(__file__).resolve().parents[2]
PW_ROOT = ROOT / "third_party" / "pigweed"
PATCH_FILES = [
    ROOT / "patches" / "0000-avr-libstdcpp-headers.patch",
    ROOT / "patches" / "0001-avr-pw-transfer-and-protobuf.patch",
]
EXPECTED_PIGWEED_SHA = "247492d08e49dc912bc60e855b57c542a84257df"


def patch_pigweed_module_dependencies() -> None:
    """Expose the AVR toolchain and libstdc++ modules to Pigweed's repo mapping."""
    module_file = PW_ROOT / "MODULE.bazel"
    content = module_file.read_text()
    required = (
        'bazel_dep(name = "toolchains_avr", version = "0.1.2", repo_name = "avr")',
        'bazel_dep(name = "avr_libstdcpp", version = "0.1.0")',
    )
    if all(line in content for line in required):
        return
    if any(line in content for line in required):
        raise RuntimeError("Pigweed MODULE.bazel contains only part of the AVR dependencies")
    anchor = 'bazel_dep(name = "platforms", version = "1.1.0")'
    if anchor not in content:
        raise RuntimeError("Pigweed MODULE.bazel platforms dependency anchor changed")
    content = content.replace(anchor, anchor + "\n" + "\n".join(required), 1)
    module_file.write_text(content)



def patch_pigweed_avr_vsnprintf() -> None:
    """Use avr-libc's global vsnprintf in the freestanding AVR build.

    avr-libstdcpp deliberately disables the complete C99 stdio namespace
    exposure because avr-libc does not provide every C99 stdio symbol
    (notably vsscanf). Pigweed's formatter needs only vsnprintf, which AVR
    libc provides globally. Patch that one call without fabricating symbols
    in namespace std or enabling the incomplete C99 stdio feature group.
    """
    source = PW_ROOT / "pw_string" / "format.cc"
    content = source.read_text()
    standard_call = "std::vsnprintf("
    avr_call = "::vsnprintf("
    standard_count = content.count(standard_call)
    avr_count = content.count(avr_call)
    if standard_count == 1 and avr_count == 0:
        source.write_text(content.replace(standard_call, avr_call, 1))
        print("[apply_pigweed_patches] Applied AVR pw_string vsnprintf compatibility.")
    elif standard_count == 0 and avr_count == 1:
        print("[apply_pigweed_patches] AVR pw_string vsnprintf compatibility already applied.")
    else:
        raise RuntimeError(
            "Pinned pw_string/format.cc changed: expected exactly one std::vsnprintf "
            "or one already-patched ::vsnprintf call; refusing an ambiguous edit."
        )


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

    sync_avr_libstdcpp_module()
    patch_pigweed_module_dependencies()

    for patch_file in PATCH_FILES:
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

    patch_pigweed_avr_vsnprintf()
    return 0


if __name__ == "__main__":
    sys.exit(main())
