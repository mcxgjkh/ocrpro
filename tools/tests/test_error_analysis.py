import json
import os
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

from error_analysis import align, analyze  # noqa: E402


class ErrorAnalysisTest(unittest.TestCase):
    def test_align_counts_edits(self):
        subs, ins, dels, pairs = align("abc", "abd")
        self.assertEqual((subs, ins, dels), (1, 0, 0))
        self.assertEqual(pairs, [("c", "d")])
        subs, ins, dels, _ = align("ab", "abc")
        self.assertEqual((subs, ins, dels), (0, 1, 0))
        subs, ins, dels, _ = align("abc", "ab")
        self.assertEqual((subs, ins, dels), (0, 0, 1))

    def test_analyze_reports_groups_and_confusions(self):
        with tempfile.TemporaryDirectory() as tmpdir:
            root = Path(tmpdir)
            (root / "page-1.json").write_text(json.dumps({
                "page": 1, "reference_status": "user_provided",
                "reference_lines": ["牛顿定律", "Newton law"]}), encoding="utf-8")
            odm = root / "m.json"
            odm.write_text(json.dumps({"pages": [{"ocr_results": [
                {"text": "牛顿定率", "bbox": {"x": 0, "y": 0, "w": 100, "h": 20}},
                {"text": "Newton Iaw", "bbox": {"x": 0, "y": 40, "w": 100, "h": 20}},
            ]}]}), encoding="utf-8")
            report = analyze(odm, root)
            self.assertFalse(report["verified_reference"])
            self.assertIn("all", report["groups"])
            self.assertGreater(report["groups"]["all"]["cer"], 0)
            confusions = {(c["ref"], c["hyp"]) for c in report["top_confusions"]}
            self.assertIn(("律", "率"), confusions)
            self.assertEqual(report["fragmentation"]["nodes_per_reference_line"], 1.0)


if __name__ == "__main__":
    unittest.main()
