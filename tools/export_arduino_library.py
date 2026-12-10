#!/usr/bin/env python3
"""Package an Arduino library from a Bazel-declared, pinned source closure."""

import argparse
import json
import re
import shutil
from pathlib import Path

MODULES = {
    "pw_status", "pw_result", "pw_span", "pw_bytes", "pw_varint",
    "pw_containers", "pw_stream", "pw_checksum", "pw_hdlc", "pw_function",
    "pw_string", "pw_base64", "pw_tokenizer", "pw_chrono", "pw_sync",
    "pw_preprocessor", "pw_numeric", "pw_enum", "pw_memory", "pw_polyfill",
    "pw_protobuf", "pw_assert", "pw_rpc", "pw_transfer", "pw_log",
    "pw_metric", "pw_spi", "pw_digital_io", "pw_analog", "pw_toolchain",
}
EXCLUDED = {
    "pw_assert_examples.cc", "pw_assert_fake_backend.cc", "pw_polyfill_test.cc",
    "pw_containers_test_helpers.cc", "pw_tokenizer_generate_decoding_test_data.cc",
    "pw_tokenizer_tokenize_c99_test_entry_point.cc", "pw_tokenizer_csv.cc",
    "pw_tokenizer_detokenize.cc", "pw_tokenizer_detokenize_from_this_program.cc",
    "pw_tokenizer_token_database.cc", "pw_tokenizer_decode.cc",
    "pw_containers_aa_tree.cc", "pw_containers_aa_tree_item.cc",
    "pw_containers_intrusive_map.cc", "pw_stream_socket_stream.cc",
    "pw_stream_std_file_stream.cc", "pw_hdlc_hdlc_sys_io_system_server.cc",
    "pw_hdlc_router.cc", "pw_hdlc_wire_packet_parser.cc",
    "pw_chrono_wrap_time_build_time.cc", "pw_chrono_wrap_time_system_clock.cc",
    "pw_chrono_system_clock.cc", "pw_log_proto_utils.cc", "metric_service_nanopb.cc",
    "pw_digital_io_digital_io_service.cc", "pw_spi_mock_initiator.cc",
    "pw_crypto_aes_boringssl.cc", "pw_crypto_aes_mbedtls.cc",
    "pw_crypto_chacha20_boringssl.cc", "pw_crypto_chacha20_mbedtls.cc",
    "pw_crypto_ecdh_boringssl.cc", "pw_crypto_ecdh_mbedtls.cc",
    "pw_crypto_ecdsa_mbedtls.cc", "pw_crypto_sha256_mbedtls.cc",
    "pw_crypto_sha256_mock.cc", "pw_ring_buffer_prefixed_entry_ring_buffer.cc",
    "pw_string_string_builder.cc", "pw_string_type_to_string.cc",
    "pw_string_format.cc", "pw_string_utf_codecs.cc", "pw_bytes_byte_builder.cc",
    "pw_bytes_alignment.cc", "pw_containers_inline_var_len_entry_queue.cc",
    "pw_containers_intrusive_queue.cc", "pw_containers_var_len_entry.cc",
    "pw_containers_var_len_entry_queue_iterator.cc",
    "pw_transfer_atomic_file_transfer_handler.cc", "pw_transfer_handler_allocator.cc",
}
RPC_ROOT = {
    "call.cc", "client.cc", "client_call.cc", "channel.cc", "channel_list.cc",
    "endpoint.cc", "packet.cc", "packet_meta.cc", "server.cc", "server_call.cc",
    "service.cc",
}
BACKENDS = {
    "pw_assert_avr", "pw_chrono_avr", "pw_chrono_mcu", "pw_log_avr", "pw_metric_avr",
    "pw_platform_avr", "pw_spi_avr", "pw_digital_io_avr", "pw_analog_avr", "pw_stream_avr",
    "pw_transfer_avr",
}
DYNAMIC = (
    ("<vector>", re.compile(r"#\s*include\s*<vector>")),
    ("<string>", re.compile(r"#\s*include\s*<string>")),
    ("std::vector", re.compile(r"\bstd::vector\b")),
    ("std::string", re.compile(r"\bstd::string\b")),
    ("std::deque", re.compile(r"\bstd::deque\b")),
    ("std::list", re.compile(r"\bstd::list\b")),
    ("std::map", re.compile(r"\bstd::map\b")),
    ("std::set", re.compile(r"\bstd::set\b")),
    ("std::unordered_map", re.compile(r"\bstd::unordered_map\b")),
    ("std::unordered_set", re.compile(r"\bstd::unordered_set\b")),
    ("std::unique_ptr", re.compile(r"\bstd::unique_ptr\b")),
    ("std::shared_ptr", re.compile(r"\bstd::shared_ptr\b")),
    ("std::function", re.compile(r"\bstd::function\b")),
)
HOSTED = re.compile(
    r"#\s*include\s*<(vector|string|iostream|sstream|fstream|thread|"
    r"condition_variable|future|map|set|unordered_map|unordered_set|list|"
    r"deque|queue|stack|stdexcept|regex)>"
)


def uncomment(text):
    text = re.sub(r"/\*.*?\*/", lambda m: "\n" * m.group(0).count("\n"), text, flags=re.S)
    return re.sub(r"//[^\n]*", "", text)


def source(entry):
    path = Path(entry["path"])
    if not path.is_file():
        raise FileNotFoundError("Missing declared input: " + entry["path"])
    return path


def relative(entry):
    workspace = entry["workspace"]
    value = entry["short_path"].replace("\\", "/")
    if workspace:
        prefix = "../" + workspace + "/"
        if not value.startswith(prefix):
            raise ValueError("Unexpected external short_path: " + value)
        value = value[len(prefix):]
    return value


def header_path(entry, value):
    # Virtual include symlinks can also appear below bazel-out; skip them
    # before handling generated files so only their declared public headers
    # are exported.
    if "_virtual_includes/" in value:
        return None
    if entry["path"].startswith("bazel-out/"):
        package = entry.get("package", "")
        return value[len(package) + 1:] if package and value.startswith(package + "/") else value
    for marker in ("/public_overrides/", "/public/", "/cpp/public/"):
        if marker in "/" + value:
            return value.split(marker, 1)[1]
    if value.startswith("third_party/fuchsia/") and "/include/" in value:
        return value.split("/include/", 1)[1]
    return None


def stage_file(staged, name, source_file, priority, owner):
    name = name.replace("\\", "/").lstrip("/")
    if not name or name.startswith("../") or "/../" in name:
        raise ValueError("Unsafe output path: " + name)
    old = staged.get(name)
    if old:
        old_priority, old_source, old_owner = old
        if priority < old_priority:
            return
        if priority == old_priority:
            if old_source.read_bytes() != source_file.read_bytes():
                raise ValueError("Output collision at " + name + ": " + old_owner + " / " + owner)
            return
    staged[name] = (priority, source_file, owner)


def stage_rpc_source(entry, value, source_file, staged):
    parts = value.split("/")
    if len(parts) < 2 or not value.endswith(".cc"):
        return
    module, filename = parts[0], parts[-1]
    stem = Path(filename).stem.lower()
    flattened = module + "_" + Path(filename).stem + ".cc"
    if module not in MODULES or module == "pw_sync" or filename in EXCLUDED or flattened in EXCLUDED:
        return
    if filename.endswith(("_test.cc", "_fuzzer.cc", "_perf_test.cc")):
        return
    if any(term in stem for term in ("test", "example", "fuzzer", "perf", "fake", "mock")):
        return
    if module == "pw_rpc":
        if len(parts) == 2 and filename in RPC_ROOT:
            output = "pw_rpc_" + Path(filename).stem + ".cpp"
        elif len(parts) == 3 and parts[1] == "nanopb" and filename in {
            "common.cc", "method.cc", "server_reader_writer.cc"
        }:
            output = "pw_rpc_nanopb_" + Path(filename).stem + ".cpp"
        elif len(parts) == 3 and parts[1] == "raw" and filename == "method.cc":
            output = "pw_rpc_raw_method.cpp"
        else:
            return
    else:
        output = module + "_" + Path(filename).stem + ".cpp"
    stage_file(staged, "PigweedAVR/src/" + output, source_file, 1, entry["short_path"])


def package_inputs(entries, output):
    staged = {}
    for entry in entries:
        source_file = source(entry)
        workspace = entry["workspace"]
        value = relative(entry)
        suffix = source_file.suffix.lower()

        # Explicit export_data entries belong to this module even when Bazel
        # reports them under an external Bzlmod workspace (for example
        # avr_pigweed_port+). Handle the declared export contract before
        # workspace-specific transitive source collection.
        if entry.get("export", False):
            if value == "library.properties":
                stage_file(staged, "PigweedAVR/library.properties", source_file, 40, entry["short_path"])
            elif value == "arduino/Nanopb/library.properties":
                stage_file(staged, "Nanopb/library.properties", source_file, 40, entry["short_path"])
            elif value.startswith("examples/Atmega2560Rpc/"):
                relative_example = value[len("examples/Atmega2560Rpc/"):]
                stage_file(staged, "PigweedAVR/examples/Atmega2560Rpc/" + relative_example, source_file, 40, entry["short_path"])
            elif value.startswith("src/"):
                name = value.split("/", 1)[1]
                stage_file(staged, "PigweedAVR/src/" + name, source_file, 40, entry["short_path"])
            continue

        if workspace == "pigweed+":
            if suffix in {".h", ".hh", ".hpp", ".inc"}:
                include = header_path(entry, value)
                if include:
                    stage_file(staged, "PigweedAVR/src/" + include, source_file, 1, entry["short_path"])
            elif suffix == ".cc":
                stage_rpc_source(entry, value, source_file, staged)

        elif workspace and (value.startswith("gcc15/include/") or value.startswith("gcc15/src/")):
            # Source is fetched by the avr_libstdcpp Bzlmod module as a
            # pinned repository rule; identify it by its source layout rather
            # than depending on Bazel's generated canonical workspace name.
            if value.startswith("gcc15/include/"):
                stage_file(staged, "PigweedAVR/" + value, source_file, 1, entry["short_path"])
            elif value.startswith("gcc15/src/") and suffix == ".cc":
                stage_file(
                    staged, "PigweedAVR/src/avr_libstdcpp_" + source_file.stem + ".cpp",
                    source_file, 1, entry["short_path"]
                )

        elif workspace == "nanopb+" and suffix in {".h", ".c"}:
            stage_file(staged, "Nanopb/src/" + source_file.name, source_file, 1, entry["short_path"])

        elif workspace == "protobuf+" and suffix in {".h", ".hh", ".hpp", ".inc"}:
            # PWPB generation imports descriptor.pwpb.h from the pinned
            # protobuf repository. Preserve its generated google/protobuf
            # include path inside the Pigweed Arduino library.
            include = header_path(entry, value)
            if include and include.startswith("google/protobuf/"):
                stage_file(staged, "PigweedAVR/src/" + include, source_file, 1, entry["short_path"])

        elif value.partition("/")[0] in BACKENDS:
            first = value.partition("/")[0]
            if first in BACKENDS:
                if "/_virtual_includes/" in "/" + value:
                    continue
                override_marker = "/public_overrides_timer/" if "/public_overrides_timer/" in "/" + value else "/public_overrides/"
                if override_marker in "/" + value:
                    include = value.split(override_marker, 1)[1]
                    stage_file(staged, "PigweedAVR/src/" + include, source_file, 30, entry["short_path"])
                elif "/public/" in "/" + value:
                    include = value.split("/public/", 1)[1]
                    stage_file(staged, "PigweedAVR/src/" + include, source_file, 30, entry["short_path"])
                elif "/src/" in "/" + value and suffix in {".c", ".cc", ".cpp"}:
                    stage_file(staged, "PigweedAVR/src/" + source_file.name, source_file, 30, entry["short_path"])
                continue
    if "PigweedAVR/library.properties" not in staged:
        raise FileNotFoundError("Manifest omitted library.properties")

    for name, (_, source_file, _) in sorted(staged.items()):
        destination = output / name
        destination.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(source_file, destination)



def audit(output, entries):
    errors = []
    # The dynamic-container policy applies to this port's own production
    # sources. Upstream public headers may expose optional host APIs behind
    # compile-time configuration (for example PW_RPC_DYNAMIC_ALLOCATION=0);
    # scanning those inactive branches as plain text would be a false positive.
    for entry in entries:
        if entry["workspace"] != "":
            continue
        value = relative(entry)
        first = value.partition("/")[0]
        if not (value.startswith("src/") or first in BACKENDS):
            continue
        path = source(entry)
        if path.suffix.lower() not in {".c", ".cc", ".cpp", ".h", ".hh", ".hpp", ".inc", ".tcc"}:
            continue
        text = uncomment(path.read_text(encoding="utf-8", errors="ignore"))
        for number, line in enumerate(text.splitlines(), 1):
            for label, pattern in DYNAMIC:
                if pattern.search(line):
                    errors.append(value + ":" + str(number) + ": " + label)

    # Hosted standard-library includes are checked on the exported translation
    # units. Their preprocessor configuration is exercised by the Arduino CLI
    # consumer build using the same pinned AVR compiler.
    src = output / "PigweedAVR" / "src"
    for path in sorted(src.rglob("*.cpp")):
        text = uncomment(path.read_text(encoding="utf-8", errors="ignore"))
        for number, line in enumerate(text.splitlines(), 1):
            match = HOSTED.search(line)
            if match:
                errors.append(str(path.relative_to(src)) + ":" + str(number) + ": hosted <" + match.group(1) + ">")
    if errors:
        raise RuntimeError("AVR STL audit failed:\\n" + "\\n".join(errors))


AVR_DOUBLE_CONFIG = (
    "#if defined(__AVR__) && !defined(PB_CONVERT_DOUBLE_FLOAT)\n"
    "#define PB_CONVERT_DOUBLE_FLOAT 1\n"
    "#endif"
)


def configure_nanopb_avr_double_conversion(output):
    """Apply the AVR float-backed double ABI setting to the exported Nanopb runtime."""
    header = output / "Nanopb" / "src" / "pb.h"
    if not header.is_file():
        raise FileNotFoundError("Nanopb runtime header is missing from Arduino export")
    contents = header.read_text(encoding="utf-8")
    if AVR_DOUBLE_CONFIG not in contents:
        header.write_text(AVR_DOUBLE_CONFIG + "\n\n" + contents, encoding="utf-8")


def validate(output):
    root = output / "PigweedAVR"
    src = root / "src"
    required = (
        "library.properties", "src/PigweedAVR.h",
        "src/avr_uart_stream.h", "src/cxx_abi_stubs.cpp",
        "src/pw_rpc/internal/packet.pwpb.h", "src/pw_rpc/server.h",
        "src/pw_rpc/client.h", "src/pw_rpc_client.cpp", "src/pw_rpc_client_call.cpp",
        "src/pw_containers/inline_queue.h", "src/pw_containers/vector.h",
        "src/pw_string/util.h", "src/pw_protobuf/encoder.h",
        "src/pw_platform_avr/platform.h", "src/platform.cpp",
        "src/pw_transfer/transfer_thread.h", "src/pw_transfer/transfer.pwpb.h",
        "src/pw_transfer/transfer.raw_rpc.pb.h",
        "src/pw_transfer/cooperative_handler_registration.h",
        "src/pw_stream_avr/arduino_stream.h", "src/pw_chrono_cooperative/system_timer.h",
        "src/pw_chrono_backend/system_clock_config.h",
        "src/pw_sync_backend/mutex_native.h", "src/assert_avr.cpp", "src/atomic_avr.cpp",
        "src/pw_metric/metric.h", "src/pw_metric/global.h",
        "src/pw_metric_global.cpp",
        "src/pw_metric/metric_service_pwpb.h",
        "src/pw_metric_proto/metric_service.pwpb.h",
        "src/pw_metric_proto/metric_service.raw_rpc.pb.h",
        "src/pw_metric_metric.cpp", "src/pw_metric_metric_walker.cpp",
        "src/pw_metric_metric_service_pwpb.cpp", "src/pw_transfer_transfer_thread.cpp",
        "gcc15/include/array", "src/avr_libstdcpp_functexcept.cpp",
        "src/avr_libstdcpp_math.cpp",
    )
    missing = [item for item in required if not (root / item).is_file()]
    if missing:
        raise FileNotFoundError("Missing Arduino export components:\n" + "\n".join(missing))
    system_clocks = sorted(path.name for path in src.glob("system_clock_*.cpp"))
    if len(system_clocks) != 1:
        raise RuntimeError(
            "Expected exactly one SystemClock backend in PigweedAVR/src, found: "
            + (", ".join(system_clocks) if system_clocks else "<none>")
        )
    header = src / "pw_transfer" / "transfer_thread.h"
    if "PW_TRANSFER_COOPERATIVE 1" not in header.read_text(encoding="utf-8"):
        raise RuntimeError("Cooperative Transfer patch is absent from exported transfer_thread.h")
    if (src / "array").exists():
        raise RuntimeError("Unversioned STL header found in PigweedAVR/src")
    cc_files = sorted(src.rglob("*.cc"))
    if cc_files:
        raise RuntimeError("Arduino export contains .cc files: " + ", ".join(map(str, cc_files)))
    if not (output / "Nanopb" / "src" / "pb.h").is_file():
        raise FileNotFoundError("Nanopb runtime is missing from declared Bazel inputs")
    nanopb_header = (output / "Nanopb" / "src" / "pb.h").read_text(encoding="utf-8")
    if AVR_DOUBLE_CONFIG not in nanopb_header:
        raise RuntimeError("AVR Nanopb double conversion configuration is missing")
    if not (output / "Nanopb" / "library.properties").is_file():
        raise FileNotFoundError("Nanopb Arduino metadata is missing from declared Bazel inputs")
    if not (output / "PigweedAVR" / "examples" / "Atmega2560Rpc" / "Atmega2560Rpc.ino").is_file():
        raise FileNotFoundError("ATmega2560 RPC example is missing from declared Bazel inputs")


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--manifest", required=True, type=Path)
    parser.add_argument("--destination", required=True, type=Path)
    args = parser.parse_args()
    entries = json.loads(args.manifest.read_text(encoding="utf-8"))
    if not isinstance(entries, list) or not entries:
        raise ValueError("Expected a non-empty Bazel Arduino source manifest")
    args.destination.mkdir(parents=True, exist_ok=True)
    package_inputs(entries, args.destination)
    configure_nanopb_avr_double_conversion(args.destination)
    validate(args.destination)
    audit(args.destination, entries)
    print("Packaged " + str(len(entries)) + " Bazel-declared inputs")


if __name__ == "__main__":
    main()
