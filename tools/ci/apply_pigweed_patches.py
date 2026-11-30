#!/usr/bin/env python3
"""Apply the reviewed AVR compatibility patches to pinned third_party/pigweed."""

from pathlib import Path
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[2]
PW_ROOT = ROOT / "third_party" / "pigweed"
PATCH_FILES = [
    ROOT / "patches" / "0000-avr-libstdcpp-headers.patch",
    ROOT / "patches" / "0001-avr-pw-transfer-and-protobuf.patch",
    ROOT / "patches" / "0002-avr-pw-metric-no-stl.patch",
    ROOT / "patches" / "0003-avr-pw-base64-no-string-view.patch",
    ROOT / "patches" / "0004-avr-pw-status-no-stl.patch",
    ROOT / "patches" / "0005-avr-pw-span-hdlc-no-stl.patch",
]
EXPECTED_PIGWEED_SHA = "247492d08e49dc912bc60e855b57c542a84257df"
AVR_LIB_ROOT = ROOT / "third_party" / "avr-libstdcpp"
AVR_LIB_MODULE_ROOT = ROOT / "tools" / "bazel" / "avr_libstdcpp_module"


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
    content = content.replace(anchor, anchor + "\\n" + "\\n".join(required), 1)
    module_file.write_text(content)


def sync_avr_libstdcpp_module() -> None:
    """Materialize the pinned upstream sources in the Bzlmod wrapper module."""
    for directory in ("include", "gcc15"):
        source = AVR_LIB_ROOT / directory
        destination = AVR_LIB_MODULE_ROOT / directory
        if not source.is_dir():
            raise FileNotFoundError(f"Missing pinned avr-libstdcpp directory: {source}")
        shutil.rmtree(destination, ignore_errors=True)
        shutil.copytree(source, destination)

    source = AVR_LIB_ROOT / "examples" / "common" / "new.cpp"
    destination = AVR_LIB_MODULE_ROOT / "examples" / "common" / "new.cpp"
    destination.parent.mkdir(parents=True, exist_ok=True)
    shutil.copy2(source, destination)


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
