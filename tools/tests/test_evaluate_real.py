import json
import os
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

from evaluate_real import evaluate_model, load_reference, normalize  # noqa: E402


def odm_with_texts(texts):
    return {"pages": [
        {"ocr_results": [{"text": t, "bbox": {"x": 0, "y": i * 20, "w": 100, "h": 15}}]}
        for i, t in enumerate(texts)
    ]}


class EvaluateRealTest(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        root = Path(self.tmp.name)
        (root / "page-1.json").write_text(json.dumps({
            "page": 1, "reference_status": "user_provided", "verified": False,
            "reference_text": "Hello world\n中文笔记"}), encoding="utf-8")
        (root / "page-2.json").write_text(json.dumps({
            "page": 2, "reference_status": "verified_human", "verified": True,
            "reference_text": "second page"}), encoding="utf-8")
        self.ref = load_reference(root)

    def tearDown(self):
        self.tmp.cleanup()

    def test_cer_and_status_flags(self):
        odm = Path(self.tmp.name) / "m.json"
        odm.write_text(json.dumps(odm_with_texts(["Hello wrld", "中文记"])), encoding="utf-8")
        result = evaluate_model(odm, self.ref)
        self.assertEqual(result["pages"], 2)
        self.assertFalse(result["verified_reference"])  # mixed with user_provided
        self.assertIn("user_provided", result["reference_status"])
        self.assertGreater(result["cer"], 0)
        self.assertLess(result["cer"], 1)
        self.assertIsNotNone(result["latin_wer"])

    def test_verified_only_reference(self):
        ref = {1: {"page": 1, "reference_status": "verified_human", "reference_text": "abc"}}
        odm = Path(self.tmp.name) / "m2.json"
        odm.write_text(json.dumps(odm_with_texts(["abc"])), encoding="utf-8")
        result = evaluate_model(odm, ref)
        self.assertTrue(result["verified_reference"])
        self.assertEqual(result["cer"], 0.0)

    def test_normalize_strips_whitespace_and_nfkc(self):
        self.assertEqual(normalize("Ａ B\n c"), "ABc")


if __name__ == "__main__":
    unittest.main()
