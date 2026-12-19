import csv
import json
import os
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

from provisional_eval import (apply_review_csv, build_provisional_reference,  # noqa: E402
                              evaluate_model, export_review_csv)


def line(text, x=10, y=10, w=200, h=30, conf=0.9):
    return {"text": text, "bbox": {"x": x, "y": y, "w": w, "h": h}, "confidence": conf}


class ProvisionalEvalTest(unittest.TestCase):
    def test_consensus_prefers_majority_and_flags_disputed(self):
        outputs = {
            "a": [[line("Newton law", 10, 10), line("F = ma", 10, 80)]],
            "b": [[line("Newton law", 12, 11), line("F = m a", 11, 82)]],
            "c": [[line("Newton law", 11, 12), line("F = mb", 11, 81)]],
        }
        ref = build_provisional_reference(outputs)
        self.assertFalse(ref["verified"])
        lines = ref["pages"][0]["lines"]
        self.assertEqual(len(lines), 2)
        first, second = sorted(lines, key=lambda l: l["bbox"]["y"])
        self.assertEqual(first["text"], "Newton law")
        self.assertEqual(first["reference_status"], "provisional_consensus")
        self.assertEqual(second["reference_status"], "provisional_consensus")
        # Two of three models agree on "F = ma"; agreement counts within threshold.
        self.assertGreaterEqual(first["agreement"], 0.6)

    def test_disputed_when_models_all_differ(self):
        outputs = {
            "a": [[line("alpha")]], "b": [[line("zzzzz")]], "c": [[line("qqqqq")]],
        }
        ref = build_provisional_reference(outputs)
        self.assertEqual(ref["pages"][0]["lines"][0]["reference_status"], "provisional_disputed")

    def test_evaluate_flags_provisional_and_computes_cer(self):
        ref = build_provisional_reference({
            "a": [[line("abcd")]], "b": [[line("abcd")]], "c": [[line("abcd")]],
        })
        report = evaluate_model([[line("abxd")]], ref)
        self.assertFalse(report["verified_reference"])
        self.assertEqual(report["provisional_lines"], 1)
        self.assertAlmostEqual(report["cer"], 0.25, places=4)

    def test_review_flow_marks_verified(self):
        ref = build_provisional_reference({
            "a": [[line("hello world")]], "b": [[line("hello world")]], "c": [[line("hello world")]],
        })
        with tempfile.TemporaryDirectory() as tmp:
            csv_path = os.path.join(tmp, "review.csv")
            self.assertEqual(export_review_csv(ref, csv_path), 1)
            with open(csv_path, encoding="utf-8-sig", newline="") as fh:
                rows = list(csv.DictReader(fh))
            rows[0]["accept_1_or_0"] = "1"
            rows[0]["reviewer"] = "tester"
            with open(csv_path, "w", encoding="utf-8-sig", newline="") as fh:
                writer = csv.DictWriter(fh, fieldnames=rows[0].keys())
                writer.writeheader()
                writer.writerows(rows)
            verified = apply_review_csv(ref, csv_path)
            self.assertTrue(verified["verified"])
            self.assertEqual(verified["verified_lines"], 1)
            report = evaluate_model([[line("hello world")]], verified)
            self.assertTrue(report["verified_reference"])
            self.assertAlmostEqual(report["cer"], 0.0, places=4)

    def test_corrected_text_becomes_verified(self):
        ref = build_provisional_reference({"a": [[line("wrng")]], "b": [[line("wrng")]]})
        with tempfile.TemporaryDirectory() as tmp:
            csv_path = os.path.join(tmp, "review.csv")
            export_review_csv(ref, csv_path)
            verified = apply_review_csv(ref, csv_path)
            self.assertEqual(verified["verified_lines"], 0)
        ref2 = json.loads(json.dumps(ref))
        ref2["pages"][0]["lines"][0]["corrected_text"] = "right"
        with tempfile.TemporaryDirectory() as tmp:
            path = os.path.join(tmp, "r.csv")
            with open(path, "w", encoding="utf-8-sig", newline="") as fh:
                w = csv.writer(fh)
                w.writerow(["page", "line_id", "reference_status", "agreement", "text",
                            "accept_1_or_0", "corrected_text", "reviewer", "notes"])
                w.writerow([0, ref2["pages"][0]["lines"][0]["id"], "", "", "",
                            "", "right", "tester", ""])
            out = apply_review_csv(ref2, path)
            self.assertEqual(out["pages"][0]["lines"][0]["text"], "right")
            self.assertEqual(out["pages"][0]["lines"][0]["reference_status"], "verified_human")


if __name__ == "__main__":
    unittest.main()
