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
            arduino_clock_source = root / "system_clock_arduino.cpp"
            arduino_clock_source.write_text("int64_t GetSystemClockTickCount() { return 0; }\n", encoding="utf-8")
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
                {
                    "path": str(arduino_clock_source),
                    "short_path": "../avr_pigweed_port+/pw_chrono_mcu/src/system_clock_arduino.cpp",
                    "workspace": "avr_pigweed_port+",
                    "package": "pw_chrono_mcu",
                    "basename": "system_clock_arduino.cpp",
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
            self.assertEqual(
                (output / "PigweedAVR/src/system_clock_arduino.cpp").read_text(encoding="utf-8"),
                "int64_t GetSystemClockTickCount() { return 0; }\n",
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


if __name__ == "__main__":
    unittest.main()
