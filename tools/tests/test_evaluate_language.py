import json
import os
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

from evaluate_language import (evaluate, filter_script, load_reference, node_language,  # noqa: E402
                               script_of)


class EvaluateLanguageTest(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        root = Path(self.tmp.name)
        (root / "page-1.json").write_text(json.dumps({
            "page": 1, "reference_status": "user_provided",
            "reference_lines": ["牛顿运动定律", "Newton second law", "今天学习 Newton law"],
        }), encoding="utf-8")
        self.ref_dir = root
        self.ref = load_reference(root)

    def tearDown(self):
        self.tmp.cleanup()

    def _odm(self, nodes):
        path = Path(self.tmp.name) / "m.json"
        path.write_text(json.dumps({"pages": [{"ocr_results": [
            {"text": t, "kind": k, "bbox": {"x": 0, "y": i * 20, "w": 100, "h": 15}}
            for i, (t, k) in enumerate(nodes)]}]}), encoding="utf-8")
        return path

    def test_script_grouping(self):
        self.assertEqual(script_of("牛顿定律"), "zh")
        self.assertEqual(script_of("Newton law"), "en")
        self.assertEqual(script_of("今天 Newton"), "mixed")
        self.assertEqual(script_of("123"), "other")
        # Grouping is script based: the engine kind tag is only a hint and never
        # overrides the actual characters.
        self.assertEqual(node_language({"kind": "chinese", "text": "x"}), "en")
        self.assertEqual(node_language({"kind": "english", "text": "定律"}), "zh")

    def test_filter_script_keeps_only_one_script(self):
        self.assertEqual(filter_script("定律 F = ma 123", "zh"), "定律")
        self.assertEqual(filter_script("定律 F = ma 123", "en"), "Fma123")
        self.assertEqual(filter_script("定律 F = ma", "other"), "=")

    def test_groups_reported_with_status(self):
        odm = self._odm([("牛顿运动定律", "chinese"), ("Newton second law", "english"),
                         ("今天学习 Newton law", "mixed")])
        result = evaluate(odm, self.ref)
        self.assertFalse(result["verified_reference"])
        self.assertIn("user_provided", result["reference_status"])
        for lang in ("zh", "en", "all"):
            self.assertIn(lang, result["groups"])
            self.assertEqual(result["groups"][lang]["cer"], 0.0)
        self.assertEqual(result["groups"]["en"]["latin_wer"], 0.0)

    def test_errors_counted_per_group(self):
        odm = self._odm([("牛顿运动定率", "chinese"), ("Newton second Iaw", "english"),
                         ("今天学习 Newton law", "mixed")])
        result = evaluate(odm, self.ref)
        self.assertGreater(result["groups"]["zh"]["cer"], 0)
        self.assertGreater(result["groups"]["en"]["cer"], 0)
        self.assertGreater(result["groups"]["all"]["cer"], 0)

    def test_verified_reference_flag(self):
        (self.ref_dir / "page-1.json").write_text(json.dumps({
            "page": 1, "reference_status": "verified_human",
            "reference_lines": ["牛顿运动定律"]}), encoding="utf-8")
        ref = load_reference(self.ref_dir)
        odm = self._odm([("牛顿运动定律", "chinese")])
        result = evaluate(odm, ref)
        self.assertTrue(result["verified_reference"])


if __name__ == "__main__":
    unittest.main()
