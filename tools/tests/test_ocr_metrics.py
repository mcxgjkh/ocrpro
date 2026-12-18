import os
import sys
import unittest

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

from ocr_metrics import (  # noqa: E402
    ScanRecord,
    cer,
    detection_recall,
    edit_distance,
    evaluate,
    line_match_rate,
    wer,
)


class MetricsTest(unittest.TestCase):
    def test_edit_distance(self):
        self.assertEqual(edit_distance("abc", "abc"), 0)
        self.assertEqual(edit_distance("abc", "abd"), 1)
        self.assertEqual(edit_distance("kitten", "sitting"), 3)
        self.assertEqual(edit_distance("", "abc"), 3)

    def test_cer_chinese(self):
        self.assertAlmostEqual(cer("牛顿运动定律", "牛顿运动定律"), 0.0)
        self.assertAlmostEqual(cer("牛顿运动定律", "牛顿定律"), 2 / 6)
        self.assertEqual(cer("", ""), 0.0)
        self.assertEqual(cer("", "x"), 1.0)

    def test_wer(self):
        self.assertAlmostEqual(wer("hello world", "hello word"), 0.5)
        self.assertAlmostEqual(wer("Hello World", "hello world"), 0.0)

    def test_line_match_rate(self):
        rate = line_match_rate(["a", "b", "c"], ["c", "a", "x"])
        self.assertAlmostEqual(rate, 2 / 3)

    def test_detection_recall(self):
        ref = [{"x": 0, "y": 0, "w": 10, "h": 10}, {"x": 100, "y": 0, "w": 10, "h": 10}]
        hyp = [{"x": 0, "y": 0, "w": 10, "h": 10}]
        self.assertAlmostEqual(detection_recall(ref, hyp), 0.5)
        self.assertAlmostEqual(detection_recall(ref, ref), 1.0)

    def test_evaluate_excludes_provisional(self):
        records = [
            ScanRecord("s1", "chinese", "牛顿定律", "牛顿定律", "verified"),
            ScanRecord("s2", "chinese", "牛顿定律", "牛顿定率", "verified"),
            ScanRecord("s3", "chinese", "完全错误", "完全错误", "provisional"),
        ]
        report = evaluate(records)
        self.assertEqual(report["verified_samples"], 2)
        self.assertEqual(report["skipped_provisional"], 1)
        self.assertIn("chinese", report["scenarios"])
        self.assertAlmostEqual(report["scenarios"]["chinese"]["cer"], 0.125)
        self.assertEqual(report["scenarios"]["chinese"]["samples"], 2)


if __name__ == "__main__":
    unittest.main()
