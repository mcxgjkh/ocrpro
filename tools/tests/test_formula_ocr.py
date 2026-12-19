import json
import os
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

from formula_ocr import apply_formulas, crop_block, load_registry  # noqa: E402


def page_with_blocks(blocks, image=""):
    return {"original_image": image, "layout_blocks": blocks}


def formula_block(latex="", unrecognized=False):
    return {"type": "formula", "formula_latex": latex, "unrecognized": unrecognized,
            "bbox": {"x": 10, "y": 10, "w": 50, "h": 20}}


class FormulaOcrTest(unittest.TestCase):
    def test_fills_only_eligible_formula_blocks(self):
        doc = {"pages": [page_with_blocks([
            formula_block(),
            formula_block(latex="x^2"),
            formula_block(unrecognized=True),
            {"type": "paragraph", "bbox": {"x": 0, "y": 0, "w": 10, "h": 10}},
        ])]}
        calls = []

        def fake_recognize(image):
            calls.append(image)
            return " \\frac{a}{b} "

        counters = apply_formulas(doc, lambda p, b: object(), fake_recognize)
        blocks = doc["pages"][0]["layout_blocks"]
        self.assertEqual(counters["candidates"], 1)
        self.assertEqual(counters["recognized"], 1)
        self.assertEqual(blocks[0]["formula_latex"], "\\frac{a}{b}")
        self.assertEqual(blocks[1]["formula_latex"], "x^2")
        self.assertTrue(blocks[2]["unrecognized"])
        self.assertEqual(len(calls), 1)

    def test_failure_marks_unrecognized_without_inventing(self):
        doc = {"pages": [page_with_blocks([formula_block()])]}

        def boom(image):
            raise RuntimeError("backend down")

        counters = apply_formulas(doc, lambda p, b: object(), boom)
        block = doc["pages"][0]["layout_blocks"][0]
        self.assertEqual(counters["failed"], 1)
        self.assertEqual(block["formula_latex"], "")
        self.assertTrue(block["unrecognized"])

    def test_missing_image_is_not_fabricated(self):
        doc = {"pages": [page_with_blocks([formula_block()])]}
        counters = apply_formulas(doc, lambda p, b: None, lambda img: "x")
        self.assertEqual(counters["no_image"], 1)
        self.assertEqual(doc["pages"][0]["layout_blocks"][0]["formula_latex"], "")

    def test_crop_block_uses_original_image_with_padding(self):
        from PIL import Image
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "page.png"
            Image.new("RGB", (200, 100), (255, 255, 255)).save(path)
            page = {"original_image": str(path)}
            crop = crop_block(page, formula_block(), None)
            self.assertIsNotNone(crop)
            self.assertEqual(crop.size, (58, 28))  # 50x20 block + 4px padding each side

    def test_registry_lists_formula_model(self):
        model = next(m for m in load_registry()["models"] if m["id"] == "rapid-latex-ocr-onnx")
        self.assertTrue(model["license_checked"])
        self.assertEqual(len(model["files"]), 4)
        self.assertTrue(all(len(f["sha256"]) == 64 for f in model["files"]))


if __name__ == "__main__":
    unittest.main()
