#!/usr/bin/env python3
"""Regression tests for Bazel Arduino export manifest ownership."""

import importlib.util
import tempfile
import unittest
from pathlib import Path

MODULE_PATH = Path(__file__).resolve().parents[1] / "export_arduino_library.py"
SPEC = importlib.util.spec_from_file_location("export_arduino_library", MODULE_PATH)
assert SPEC is not None and SPEC.loader is not None
EXPORTER = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(EXPORTER)


class ExternalBzlmodExportTest(unittest.TestCase):
    def test_nanopb_runtime_gets_avr_double_conversion_once(self):
        with tempfile.TemporaryDirectory() as temporary:
            output = Path(temporary)
            header = output / "Nanopb" / "src" / "pb.h"
            header.parent.mkdir(parents=True)
            header.write_text("#pragma once\n", encoding="utf-8")

            EXPORTER.configure_nanopb_avr_double_conversion(output)
            first = header.read_text(encoding="utf-8")
            EXPORTER.configure_nanopb_avr_double_conversion(output)
            second = header.read_text(encoding="utf-8")

            self.assertTrue(first.startswith(EXPORTER.AVR_DOUBLE_CONFIG + "\n\n"))
            self.assertEqual(second, first)
            self.assertEqual(second.count("PB_CONVERT_DOUBLE_FLOAT 1"), 1)

    def test_library_metadata_is_exported_from_external_workspace(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            source = root / "library.properties"
            source.write_text("name=PigweedAVR\n", encoding="utf-8")
            output = root / "out"
            entry = {
                "path": str(source),
                "short_path": "../avr_pigweed_port+/library.properties",
                "workspace": "avr_pigweed_port+",
                "package": "",
                "basename": "library.properties",
                "export": True,
            }

            EXPORTER.package_inputs([entry], output)

            exported = output / "PigweedAVR" / "library.properties"
            self.assertEqual(exported.read_text(encoding="utf-8"), "name=PigweedAVR\n")


    def test_cooperative_chrono_backend_headers_and_sources_are_exported(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            metadata = root / "library.properties"
            metadata.write_text("name=PigweedAVR\n", encoding="utf-8")
            header = root / "system_timer.h"
            header.write_text("#pragma once\n", encoding="utf-8")
            source = root / "system_timer.cpp"
            source.write_text("void timer_backend() {}\n", encoding="utf-8")
            native_header = root / "system_timer_native.h"
            native_header.write_text("#pragma once\n", encoding="utf-8")
            inline_header = root / "system_timer_inline.h"
            inline_header.write_text("#pragma once\n", encoding="utf-8")
            clock_config_header = root / "system_clock_config.h"
            clock_config_header.write_text("#define CLOCK_PERIOD_MS 1\n", encoding="utf-8")
            entries = [
                {
                    "path": str(metadata),
                    "short_path": "../avr_pigweed_port+/library.properties",
                    "workspace": "avr_pigweed_port+",
                    "package": "",
                    "basename": "library.properties",
                    "export": True,
                },
                {
                    "path": str(header),
                    "short_path": "../avr_pigweed_port+/pw_chrono_mcu/public/pw_chrono_cooperative/system_timer.h",
                    "workspace": "avr_pigweed_port+",
                    "package": "pw_chrono_mcu",
                    "basename": "system_timer.h",
                    "export": False,
                },
                {
                    "path": str(source),
                    "short_path": "../avr_pigweed_port+/pw_chrono_mcu/src/system_timer.cpp",
                    "workspace": "avr_pigweed_port+",
                    "package": "pw_chrono_mcu",
                    "basename": "system_timer.cpp",
                    "export": False,
                },
                {
                    "path": str(native_header),
                    "short_path": "../avr_pigweed_port+/pw_chrono_mcu/public_overrides_timer/pw_chrono_backend/system_timer_native.h",
                    "workspace": "avr_pigweed_port+",
                    "package": "pw_chrono_mcu",
                    "basename": "system_timer_native.h",
                    "export": False,
                },
                {
                    "path": str(inline_header),
                    "short_path": "../avr_pigweed_port+/pw_chrono_mcu/public_overrides_timer/pw_chrono_backend/system_timer_inline.h",
                    "workspace": "avr_pigweed_port+",
                    "package": "pw_chrono_mcu",
                    "basename": "system_timer_inline.h",
                    "export": False,
                },
                {
                    "path": str(clock_config_header),
                    "short_path": "../avr_pigweed_port+/pw_chrono_mcu/public_overrides/pw_chrono_backend/system_clock_config.h",
                    "workspace": "avr_pigweed_port+",
                    "package": "pw_chrono_mcu",
                    "basename": "system_clock_config.h",
                    "export": False,
                },
            ]
            output = root / "out"

            EXPORTER.package_inputs(entries, output)

            self.assertEqual(
                (output / "PigweedAVR/src/pw_chrono_cooperative/system_timer.h").read_text(encoding="utf-8"),
                "#pragma once\n",
            )
            self.assertEqual(
                (output / "PigweedAVR/src/system_timer.cpp").read_text(encoding="utf-8"),
                "void timer_backend() {}\n",
            )
            self.assertEqual(
                (output / "PigweedAVR/src/pw_chrono_backend/system_timer_native.h").read_text(encoding="utf-8"),
                "#pragma once\n",
            )
            self.assertEqual(
                (output / "PigweedAVR/src/pw_chrono_backend/system_timer_inline.h").read_text(encoding="utf-8"),
                "#pragma once\n",
            )
            self.assertEqual(
                (output / "PigweedAVR/src/pw_chrono_backend/system_clock_config.h").read_text(encoding="utf-8"),
                "#define CLOCK_PERIOD_MS 1\n",
            )

    def test_backend_sources_are_exported_from_external_bzlmod_workspace(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            metadata = root / "library.properties"
            metadata.write_text("name=PigweedAVR\\n", encoding="utf-8")
            assert_src = root / "assert_avr.cpp"
            assert_src.write_text("void assert_backend() {}\\n", encoding="utf-8")
            atomic_src = root / "atomic_avr.cpp"
            atomic_src.write_text("void atomic_backend() {}\\n", encoding="utf-8")
            entries = [
                {
                    "path": str(metadata),
                    "short_path": "../avr_pigweed_port+/library.properties",
                    "workspace": "avr_pigweed_port+",
                    "package": "",
                    "basename": "library.properties",
                    "export": True,
                },
                {
                    "path": str(assert_src),
                    "short_path": "../avr_pigweed_port+/pw_assert_avr/src/assert_avr.cpp",
                    "workspace": "avr_pigweed_port+",
                    "package": "pw_assert_avr",
                    "basename": "assert_avr.cpp",
                    "export": False,
                },
                {
                    "path": str(atomic_src),
                    "short_path": "../avr_pigweed_port+/pw_metric_avr/src/atomic_avr.cpp",
                    "workspace": "avr_pigweed_port+",
                    "package": "pw_metric_avr",
                    "basename": "atomic_avr.cpp",
                    "export": False,
                },
            ]
            output = root / "out"

            EXPORTER.package_inputs(entries, output)

            self.assertEqual(
                (output / "PigweedAVR/src/assert_avr.cpp").read_text(encoding="utf-8"),
                "void assert_backend() {}\\n",
            )
            self.assertEqual(
                (output / "PigweedAVR/src/atomic_avr.cpp").read_text(encoding="utf-8"),
                "void atomic_backend() {}\\n",
            )

    def test_platform_avr_and_pigweed_mcubridge_apis_are_exported(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            metadata = root / "library.properties"
            metadata.write_text("name=PigweedAVR\n", encoding="utf-8")
            platform_hdr = root / "platform.h"
            platform_hdr.write_text("#pragma once\n", encoding="utf-8")
            platform_src = root / "platform.cpp"
            platform_src.write_text("void platform_avr() {}\n", encoding="utf-8")
            string_util_hdr = root / "util.h"
            string_util_hdr.write_text("#pragma once\n", encoding="utf-8")
            inline_queue_hdr = root / "inline_queue.h"
            inline_queue_hdr.write_text("#pragma once\n", encoding="utf-8")
            metric_global_src = root / "global.cc"
            metric_global_src.write_text("int global_metrics_anchor = 0;\n", encoding="utf-8")
            entries = [
                {
                    "path": str(metadata),
                    "short_path": "../avr_pigweed_port+/library.properties",
                    "workspace": "avr_pigweed_port+",
                    "package": "",
                    "basename": "library.properties",
                    "export": True,
                },
                {
                    "path": str(platform_hdr),
                    "short_path": "../avr_pigweed_port+/pw_platform_avr/public/pw_platform_avr/platform.h",
                    "workspace": "avr_pigweed_port+",
                    "package": "pw_platform_avr",
                    "basename": "platform.h",
                    "export": False,
                },
                {
                    "path": str(platform_src),
                    "short_path": "../avr_pigweed_port+/pw_platform_avr/src/platform.cpp",
                    "workspace": "avr_pigweed_port+",
                    "package": "pw_platform_avr",
                    "basename": "platform.cpp",
                    "export": False,
                },
                {
                    "path": str(string_util_hdr),
                    "short_path": "../pigweed+/pw_string/public/pw_string/util.h",
                    "workspace": "pigweed+",
                    "package": "pw_string",
                    "basename": "util.h",
                    "export": False,
                },
                {
                    "path": str(inline_queue_hdr),
                    "short_path": "../pigweed+/pw_containers/public/pw_containers/inline_queue.h",
                    "workspace": "pigweed+",
                    "package": "pw_containers",
                    "basename": "inline_queue.h",
                    "export": False,
                },
                {
                    "path": str(metric_global_src),
                    "short_path": "../pigweed+/pw_metric/global.cc",
                    "workspace": "pigweed+",
                    "package": "pw_metric",
                    "basename": "global.cc",
                    "export": False,
                },
            ]
            output = root / "out"

            EXPORTER.package_inputs(entries, output)

            self.assertEqual(
                (output / "PigweedAVR/src/pw_platform_avr/platform.h").read_text(encoding="utf-8"),
                "#pragma once\n",
            )
            self.assertEqual(
                (output / "PigweedAVR/src/platform.cpp").read_text(encoding="utf-8"),
                "void platform_avr() {}\n",
            )
            self.assertEqual(
                (output / "PigweedAVR/src/pw_string/util.h").read_text(encoding="utf-8"),
                "#pragma once\n",
            )
            self.assertEqual(
                (output / "PigweedAVR/src/pw_containers/inline_queue.h").read_text(encoding="utf-8"),
                "#pragma once\n",
            )
            self.assertEqual(
                (output / "PigweedAVR/src/pw_metric_global.cpp").read_text(encoding="utf-8"),
                "int global_metrics_anchor = 0;\n",
            )

    def test_validate_rejects_duplicate_system_clock_backends(self):
        with tempfile.TemporaryDirectory() as temporary:
            output = Path(temporary)
            root = output / "PigweedAVR"
            src = root / "src"
            for rel in (
                "library.properties",
                "src/PigweedAVR.h",
                "src/avr_uart_stream.h",
                "src/cxx_abi_stubs.cpp",
                "src/pw_rpc/internal/packet.pwpb.h",
                "src/pw_rpc/server.h",
                "src/pw_rpc/client.h",
                "src/pw_rpc_client.cpp",
                "src/pw_rpc_client_call.cpp",
                "src/pw_containers/inline_queue.h",
                "src/pw_containers/vector.h",
                "src/pw_string/util.h",
                "src/pw_protobuf/encoder.h",
                "src/pw_platform_avr/platform.h",
                "src/platform.cpp",
                "src/pw_transfer/transfer.pwpb.h",
                "src/pw_transfer/transfer.raw_rpc.pb.h",
                "src/pw_transfer/cooperative_handler_registration.h",
                "src/pw_stream_avr/arduino_stream.h",
                "src/pw_chrono_cooperative/system_timer.h",
                "src/pw_chrono_backend/system_clock_config.h",
                "src/pw_sync_backend/mutex_native.h",
                "src/assert_avr.cpp",
                "src/atomic_avr.cpp",
                "src/pw_metric/metric.h",
                "src/pw_metric/global.h",
                "src/pw_metric_global.cpp",
                "src/pw_metric/metric_service_pwpb.h",
                "src/pw_metric_proto/metric_service.pwpb.h",
                "src/pw_metric_proto/metric_service.raw_rpc.pb.h",
                "src/pw_metric_metric.cpp",
                "src/pw_metric_metric_walker.cpp",
                "src/pw_metric_metric_service_pwpb.cpp",
                "src/pw_transfer_transfer_thread.cpp",
                "gcc15/include/array",
                "src/avr_libstdcpp_functexcept.cpp",
                "src/avr_libstdcpp_math.cpp",
            ):
                target = root / rel
                target.parent.mkdir(parents=True, exist_ok=True)
                target.write_text("stub\n", encoding="utf-8")
            (src / "pw_transfer" / "transfer_thread.h").write_text(
                "#define PW_TRANSFER_COOPERATIVE 1\n",
                encoding="utf-8",
            )
            (output / "Nanopb/src").mkdir(parents=True, exist_ok=True)
            (output / "Nanopb/src/pb.h").write_text(EXPORTER.AVR_DOUBLE_CONFIG + "\n", encoding="utf-8")
            (output / "Nanopb/library.properties").write_text("name=Nanopb\n", encoding="utf-8")
            (root / "examples/Atmega2560Rpc").mkdir(parents=True, exist_ok=True)
            (root / "examples/Atmega2560Rpc/Atmega2560Rpc.ino").write_text("void setup(){}\n", encoding="utf-8")

            (src / "system_clock_avr.cpp").write_text("int64_t clk1() { return 0; }\n", encoding="utf-8")
            EXPORTER.validate(output)

            (src / "system_clock_arduino.cpp").write_text("int64_t clk2() { return 0; }\n", encoding="utf-8")
            with self.assertRaises(RuntimeError):
                EXPORTER.validate(output)


if __name__ == "__main__":
    unittest.main()
