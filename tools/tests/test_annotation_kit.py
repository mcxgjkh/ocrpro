import hashlib
import json
import os
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

from annotation_kit import (  # noqa: E402
    build_manifest,
    finalize_doc,
    main,
    suggest_from_odm,
    validate_doc,
    validate_tree,
    verify_item,
)


def sample_odm():
    return {
        "odm_version": "1.1.0",
        "pages": [{
            "index": 0,
            "original_image": "pages/page-1.png",
            "width": 1000.0,
            "height": 800.0,
            "ocr_results": [
                {"id": "n1", "text": "hello", "confidence": 0.9, "bbox": {"x": 10, "y": 20, "w": 200, "h": 30}},
                {"id": "n2", "text": "x=1", "confidence": 0.8, "bbox": {"x": 30, "y": 100, "w": 150, "h": 40}},
            ],
            "layout_blocks": [
                {"id": "b1", "type": "paragraph", "bbox": {"x": 10, "y": 15, "w": 210, "h": 40}},
                {"id": "b2", "type": "formula", "bbox": {"x": 25, "y": 90, "w": 160, "h": 55}, "formula_latex": "x=1"},
            ],
        }],
    }


class AnnotationKitTest(unittest.TestCase):
    def test_suggest_creates_pseudo_labels_never_human(self):
        docs = suggest_from_odm(sample_odm(), "sample1")
        self.assertEqual(len(docs["detection"]), 1)
        self.assertEqual(len(docs["detection"][0]["boxes"]), 2)
        self.assertEqual(len(docs["layout"][0]["blocks"]), 2)
        self.assertEqual(len(docs["formula"][0]["formulas"]), 1)
        for kind in ("detection", "layout", "formula"):
            doc = docs[kind][0]
            self.assertEqual(doc["reference_status"], "pseudo_label")
            self.assertEqual(doc["source"], "model_suggestion")
            self.assertEqual(validate_doc(doc, expected_kind=kind), [])
        self.assertEqual(docs["formula"][0]["formulas"][0]["latex"], "x=1")

    def test_verify_and_finalize_enforce_checklist(self):
        doc = suggest_from_odm(sample_odm(), "s")["detection"][0]
        with self.assertRaises(ValueError):
            finalize_doc(doc, "detection", "tester")  # nothing verified yet
        self.assertTrue(verify_item(doc, "detection", "n1"))
        self.assertFalse(verify_item(doc, "detection", "missing"))
        with self.assertRaises(ValueError):
            finalize_doc(doc, "detection", "tester")  # n2 still unverified
        self.assertTrue(verify_item(doc, "detection", "n2"))
        with self.assertRaises(ValueError):
            finalize_doc(doc, "detection", "  ")  # verified_by required
        finalize_doc(doc, "detection", "tester")
        self.assertEqual(doc["reference_status"], "verified_human")
        self.assertEqual(doc["verified_by"], "tester")
        self.assertTrue(doc["verified_at"])
        self.assertEqual(validate_doc(doc, expected_kind="detection"), [])

    def test_validate_flags_verified_without_fields_and_bounds(self):
        doc = suggest_from_odm(sample_odm(), "s")["detection"][0]
        doc["reference_status"] = "verified_human"
        problems = validate_doc(doc, expected_kind="detection")
        self.assertTrue(any("verified_by" in p for p in problems))
        self.assertTrue(any("every item verified" in p for p in problems))
        doc["reference_status"] = "pseudo_label"
        doc["boxes"][0]["x"] = 950  # 950 + 200 > 1000
        self.assertTrue(any("exceeds image width" in p for p in validate_doc(doc, "detection")))

    def test_validate_tree_and_manifest(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            docs = suggest_from_odm(sample_odm(), "s")
            for kind in ("detection", "layout", "formula"):
                path = root / {"detection": "detection_annotations", "layout": "layout_annotations",
                               "formula": "formula_annotations"}[kind] / "s" / "page-1.json"
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_text(json.dumps(docs[kind][0], ensure_ascii=False), encoding="utf-8")
            report = validate_tree(root)
            self.assertTrue(report["ok"], report["errors"])
            self.assertEqual(report["counts"]["detection"], 1)
            self.assertEqual(report["by_status"]["pseudo_label"], 3)

            images = root / "pages"
            images.mkdir()
            (images / "page-1.png").write_bytes(b"image-bytes")
            manifest = build_manifest(root, "demo", "v1", [images])
            self.assertEqual(manifest["annotation_counts"]["detection"], 1)
            self.assertEqual(manifest["image_count"], 1)
            image_entry = next(e for e in manifest["entries"] if e["role"] == "image")
            self.assertEqual(image_entry["sha256"], hashlib.sha256(b"image-bytes").hexdigest())

    def test_cli_end_to_end(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            odm_path = root / "odm.json"
            odm_path.write_text(json.dumps(sample_odm(), ensure_ascii=False), encoding="utf-8")
            self.assertEqual(main(["suggest", "--odm", str(odm_path), "--sample", "s1", "--root", str(root)]), 0)
            det_file = root / "detection_annotations" / "s1" / "page-1.json"
            self.assertTrue(det_file.is_file())
            self.assertEqual(main(["verify", "--kind", "detection", "--file", str(det_file), "--item", "n1"]), 0)
            self.assertEqual(main(["verify", "--kind", "detection", "--file", str(det_file), "--item", "n2"]), 0)
            self.assertEqual(main(["finalize", "--kind", "detection", "--file", str(det_file),
                                   "--verified-by", "local-user"]), 0)
            data = json.loads(det_file.read_text(encoding="utf-8"))
            self.assertEqual(data["reference_status"], "verified_human")
            self.assertEqual(main(["validate", "--root", str(root)]), 0)
            out = root / "manifest.json"
            self.assertEqual(main(["manifest", "--root", str(root), "--dataset", "s1", "--version", "v1",
                                   "--out", str(out)]), 0)
            self.assertTrue(out.is_file())


if __name__ == "__main__":
    unittest.main()
