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
