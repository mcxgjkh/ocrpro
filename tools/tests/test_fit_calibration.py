import json
import os
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

from fit_calibration import (build_calibration, ece, fit_platt, load_samples,  # noqa: E402
                             review_metrics)


def make_samples():
    # Raw confidences are overconfident: high scores include many errors, while
    # low scores are reliable. Platt scaling should reduce ECE.
    rows = []
    for i in range(20):
        rows.append({"sample": "s1", "kind": "zh", "raw": 0.55 + 0.01 * i, "correct": True})
    for i in range(10):
        rows.append({"sample": "s1", "kind": "zh", "raw": 0.80 + 0.01 * i, "correct": False})
    for i in range(10):
        rows.append({"sample": "s1", "kind": "zh", "raw": 0.92 + 0.005 * i, "correct": True})
    return rows


class FitCalibrationTest(unittest.TestCase):
    def test_platt_lowers_ece_for_overconfident_errors(self):
        rows = make_samples()
        pairs = [(r["raw"], r["correct"]) for r in rows]
        before = ece(pairs, 1.0, 0.0)
        a, b = fit_platt(pairs)
        after = ece(pairs, a, b)
        self.assertLess(after, before)
        self.assertGreaterEqual(a, 0.05)
        self.assertLessEqual(a, 8.0)

    def test_build_calibration_json_matches_cpp_loader_shape(self):
        cal = build_calibration(make_samples(), "test-cal", "model-x", min_kind_samples=5)
        self.assertEqual(cal["id"], "test-cal")
        kinds = [p["kind"] for p in cal["params"]]
        self.assertIn("*", kinds)
        self.assertIn("zh", kinds)
        for p in cal["params"]:
            self.assertEqual(p["model_id"], "model-x")
            for key in ("a", "b", "sample_count", "ece_before", "ece_after"):
                self.assertIn(key, p)

    def test_unverified_references_are_rejected(self):
        odm = {"pages": [{"original_image": "/x/foo.png", "ocr_results": [
            {"text": "abc", "confidence": 0.9, "kind": "en"}]}]}
        with tempfile.TemporaryDirectory() as tmp:
            ref = {"reference_status": "provisional_consensus", "reference_text": "abc"}
            (Path(tmp) / "foo.json").write_text(json.dumps(ref), encoding="utf-8")
            self.assertEqual(load_samples(odm, Path(tmp)), [])
            allowed = load_samples(odm, Path(tmp), ("user_provided",))
            self.assertEqual(allowed, [])
            ref["reference_status"] = "user_provided"
            (Path(tmp) / "foo.json").write_text(json.dumps(ref), encoding="utf-8")
            self.assertEqual(len(load_samples(odm, Path(tmp), ("user_provided",))), 1)
            ref["reference_status"] = "verified_synthetic"
            (Path(tmp) / "foo.json").write_text(json.dumps(ref), encoding="utf-8")
            samples = load_samples(odm, Path(tmp))
            self.assertEqual(len(samples), 1)
            self.assertTrue(samples[0]["correct"])

    def test_review_metrics_threshold(self):
        rows = make_samples()
        pairs = [(r["raw"], r["correct"]) for r in rows]
        m = review_metrics(pairs, 1.0, 0.0, threshold=0.75)
        self.assertEqual(m["total"], len(make_samples()))
        self.assertEqual(m["errors_total"], 10)
        self.assertGreaterEqual(m["flagged"], 0)


if __name__ == "__main__":
    unittest.main()
