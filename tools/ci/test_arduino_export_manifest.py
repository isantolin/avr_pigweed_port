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


if __name__ == "__main__":
    unittest.main()
