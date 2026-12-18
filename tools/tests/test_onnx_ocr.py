import os
import sys
import unittest

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

from onnx_ocr import box_to_bbox, build_raw_odm, infer_kind  # noqa: E402


class OnnxOcrHelpersTest(unittest.TestCase):
    def test_infer_kind(self):
        self.assertEqual(infer_kind("牛顿定律"), "zh")
        self.assertEqual(infer_kind("hello world"), "en")
        self.assertEqual(infer_kind("今天学习 Newton"), "mixed")
        self.assertEqual(infer_kind("12345"), "number")
        self.assertEqual(infer_kind("F = ma"), "formula")

    def test_box_to_bbox(self):
        box = [[10, 20], [110, 22], [108, 52], [8, 50]]
        bbox = box_to_bbox(box)
        self.assertEqual(bbox, {"x": 8.0, "y": 20.0, "w": 102.0, "h": 32.0})

    def test_build_raw_odm(self):
        box = [[0, 0], [10, 0], [10, 5], [0, 5]]
        pages = [[[box, "牛顿", 0.9]]]
        doc = build_raw_odm(pages, "t", "p1.png")
        self.assertEqual(doc["odm_version"], "1.0.0")
        self.assertEqual(len(doc["pages"]), 1)
        node = doc["pages"][0]["ocr_results"][0]
        self.assertEqual(node["text"], "牛顿")
        self.assertEqual(node["kind"], "zh")
        self.assertEqual(node["model_id"], "rapidocr-ppocrv4-onnx")
        self.assertAlmostEqual(node["confidence"], 0.9)


if __name__ == "__main__":
    unittest.main()
