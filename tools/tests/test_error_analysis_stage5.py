import json
import os
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))

import tools.error_analysis_stage5 as ea  # noqa: E402


class ErrorAnalysisTest(unittest.TestCase):
    def test_align_ops(self):
        ops = ea.align("ab", "axb")
        # cost-1 alignment: either I or (S,D); count of non-match ops is >=1 and total edits 1
        non_match = sum(1 for o in ops if o[0] != "=")
        self.assertGreaterEqual(non_match, 1)
        self.assertLessEqual(non_match, 2)
        ops2 = ea.align("abc", "")
        self.assertEqual([o[0] for o in ops2], ["D", "D", "D"])

    def test_analysis_counts_and_categories(self):
        rows = [
            {"sample_index": 0, "reference": "牛顿 F=ma", "prediction": "牛顿 F=n", "edits": 3,
             "ref_len": 6, "language": "mixed"},
            {"sample_index": 1, "reference": "hello world", "prediction": "helo world", "edits": 1,
             "ref_len": 10, "language": "en"},
        ]
        meta = {0: {"writer_id": "w1", "dataset_id": "d1"}, 1: {"writer_id": "w2", "dataset_id": "d2"}}
        data = ea.analyze(rows, meta)
        self.assertEqual(data["totals"]["samples"], 2)
        self.assertEqual(data["totals"]["edits"], 4)
        self.assertEqual(data["by_char_class"]["cjk"]["ref_chars"], 2)
        self.assertEqual(data["by_char_class"]["latin"]["ref_chars"], 13)
        confusion_pairs = {(c["ref"], c["pred"]) for c in data["top_confusions"]}
        self.assertIn(("a", "n"), confusion_pairs)
        self.assertEqual(data["per_writer_top_errors"][0]["writer_id"], "w1")
        self.assertIn("d1", data["per_dataset"])

    def test_length_buckets_and_render(self):
        rows = [
            {"sample_index": 0, "reference": "a" * 5, "prediction": "a" * 4, "edits": 1},
            {"sample_index": 1, "reference": "b" * 60, "prediction": "b" * 55, "edits": 5},
        ]
        data = ea.analyze(rows)
        self.assertEqual(data["length_bucket_cer"]["1-10"]["samples"], 1)
        self.assertEqual(data["length_bucket_cer"]["51+"]["samples"], 1)
        self.assertEqual(data["length_bucket_cer"]["51+"]["cer"], round(5 / 60, 4))
        md = ea.render_markdown(data, "test")
        self.assertIn("错误分析", md)
        self.assertIn("最难样本", md)
        self.assertIn("| 1-10 |", md)


if __name__ == "__main__":
    unittest.main()
