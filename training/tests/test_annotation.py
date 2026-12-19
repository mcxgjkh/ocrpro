import csv
import json
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT))

from training.annotation.review import export_csv, import_csv  # noqa: E402


class AnnotationTest(unittest.TestCase):
    def _pseudo(self, tmp: Path) -> Path:
        path = tmp / "pseudo.json"
        path.write_text(json.dumps({
            "label_source": "pseudo_label", "verified": False,
            "samples": [
                {"image": "a.png", "text": "牛顿定律", "confidence": 0.9},
                {"image": "b.png", "text": "Newton law", "confidence": 0.8},
                {"image": "c.png", "text": "F = ma", "confidence": 0.7},
            ]}), encoding="utf-8")
        return path

    def test_export_then_import_marks_only_reviewed_rows(self):
        with tempfile.TemporaryDirectory() as tmpdir:
            tmp = Path(tmpdir)
            pseudo = self._pseudo(tmp)
            csv_path = tmp / "review.csv"
            self.assertEqual(export_csv(pseudo, csv_path), 3)
            rows = list(csv.DictReader(open(csv_path, encoding="utf-8")))
            rows[0]["accept_1_or_0"] = "1"
            rows[1]["corrected_text"] = "Newton's law"
            rows[2]["accept_1_or_0"] = "0"
            with open(csv_path, "w", newline="", encoding="utf-8") as fh:
                writer = csv.DictWriter(fh, fieldnames=list(rows[0].keys()))
                writer.writeheader()
                writer.writerows(rows)
            out = tmp / "verified.json"
            result = import_csv(pseudo, csv_path, out)
            self.assertEqual(result["verified"], 2)
            self.assertEqual(result["rejected"], 1)
            data = json.loads(out.read_text(encoding="utf-8"))
            self.assertTrue(data["verified"])
            texts = {s["image"]: s["text"] for s in data["samples"]}
            self.assertEqual(texts["a.png"], "牛顿定律")
            self.assertEqual(texts["b.png"], "Newton's law")
            self.assertNotIn("c.png", texts)
            for sample in data["samples"]:
                self.assertEqual(sample["label_source"], "verified_human")


if __name__ == "__main__":
    unittest.main()
