#!/usr/bin/env python3
"""Regression tests for AVR GCC call-graph stack analysis."""

import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from generate_avr_stack_usage import analyze


def node(name, frame):
    return {
        "key": name,
        "function": name,
        "frame_bytes": frame,
        "kind": "static",
        "qualifier": "",
    }


class AnalyzeCallGraphTest(unittest.TestCase):
    def test_duplicate_cross_translation_unit_edge_is_not_a_cycle(self):
        result = analyze(
            {"caller": node("caller", 4), "callee": node("callee", 5)},
            [("caller", "callee"), ("caller", "callee")],
        )

        self.assertEqual(result["edge_count"], 1)
        self.assertEqual(result["recursive_or_cyclic_nodes"], [])
        self.assertEqual(result["maximum_known_path_bytes"], 12)
        self.assertEqual(
            [entry["function"] for entry in result["maximum_known_path"]],
            ["caller", "callee"],
        )

    def test_real_cycle_is_reported(self):
        result = analyze(
            {"first": node("first", 4), "second": node("second", 5)},
            [("first", "second"), ("second", "first")],
        )

        self.assertEqual(result["recursive_or_cyclic_nodes"], ["first", "second"])
        self.assertIsNone(result["maximum_known_path_bytes"])

    def test_unmeasured_external_call_remains_unresolved(self):
        result = analyze(
            {"caller": node("caller", 4)},
            [("caller", "external_function")],
        )

        self.assertEqual(len(result["unresolved_calls"]), 1)
        self.assertFalse(result["complete_call_graph_upper_bound"])


if __name__ == "__main__":
    unittest.main()
