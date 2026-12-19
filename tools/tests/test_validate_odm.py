import os
import sys
import unittest

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

from validate_odm import validate_odm  # noqa: E402


def base_doc():
    return {
        "odm_version": "1.0.0",
        "pages": [{
            "ocr_results": [{
                "id": "n1", "original_text": "原文", "text": "原文", "confidence": 0.9,
                "confidence_level": "high", "bbox": {"x": 0, "y": 0, "w": 10, "h": 10},
                "quad": [{"x": 0, "y": 0}] * 4, "block_id": "b1", "needs_review": False,
            }],
            "layout_blocks": [{"id": "b1", "type": "paragraph", "node_ids": ["n1"]}],
        }],
        "confidence_info": {"review_count": 0},
    }


class ValidateOdmTest(unittest.TestCase):
    def test_valid_document(self):
        self.assertEqual(validate_odm(base_doc()), [])

    def test_detects_broken_reference_and_review_count(self):
        doc = base_doc()
        doc["pages"][0]["layout_blocks"][0]["node_ids"] = ["missing"]
        doc["confidence_info"]["review_count"] = 2
        issues = validate_odm(doc)
        self.assertTrue(any("missing node" in x for x in issues))
        self.assertTrue(any("review_count" in x for x in issues))

    def test_detects_negative_bbox_and_bad_level(self):
        doc = base_doc()
        doc["pages"][0]["ocr_results"][0]["bbox"]["w"] = -1
        doc["pages"][0]["ocr_results"][0]["confidence_level"] = "unknown"
        issues = validate_odm(doc)
        self.assertTrue(any("negative bbox" in x for x in issues))
        self.assertTrue(any("confidence_level" in x for x in issues))


if __name__ == "__main__":
    unittest.main()
