import json
import os
import struct
import sys
import tempfile
import unittest
from pathlib import Path

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

from training.datasets.augment import AugmentConfig, augment_gray  # noqa: E402
from training.datasets.classroom_dataset import Charset, UnifiedLineDataset  # noqa: E402


class AugmentTest(unittest.TestCase):
    def setUp(self):
        self.img = np.full((48, 320), 255, dtype=np.uint8)
        self.img[10:40, 20:60] = 30  # dark block = ink

    def test_deterministic_with_recorded_params(self):
        cfg = AugmentConfig(seed=7)
        out1, params1 = augment_gray(self.img, cfg, 123)
        out2, params2 = augment_gray(self.img, cfg, 123)
        self.assertTrue((out1 == out2).all())
        self.assertEqual(params1.to_dict(), params2.to_dict())
        recorded = params1.to_dict()
        self.assertIn("seed", recorded)
        self.assertIn("rotate_deg", recorded)
        self.assertLessEqual(abs(recorded["rotate_deg"]), cfg.rotate_max_deg + 1e-9)
        # different seed -> different params/output (probability > 0 of at least one diff)
        out3, _ = augment_gray(self.img, cfg, 999)
        self.assertFalse((out1 == out3).all())

    def test_light_strength_preserves_structure(self):
        cfg = AugmentConfig(seed=1)
        for seed in range(5):
            out, _ = augment_gray(self.img, cfg, seed)
            self.assertEqual(out.shape, self.img.shape)
            # background stays bright and ink stays dark: structure preserved
            self.assertGreater(float((out > 200).mean()), 0.5)
            self.assertLess(float(out[10:40, 20:60].mean()), 200.0)

    def test_dataset_augmentation_only_when_configured(self):
        with tempfile.TemporaryDirectory() as tmp:
            tmp = Path(tmp)
            recs = [("好", 2, 4, bytes([5, 255, 6, 255, 7, 255, 8, 255]))]
            out = bytearray(); offsets = []
            for tag, w, h, bitmap in recs:
                body = tag.encode("gb2312") + struct.pack("<HH", w, h) + bitmap
                offsets.append(len(out))
                out += struct.pack("<I", len(body) + 4) + body
            gnt = tmp / "w1.gnt"
            gnt.write_bytes(bytes(out))
            row = json.dumps({"sample_id": "s0", "dataset_id": "d", "dataset_version": "1",
                              "writer_id": "w1", "page_id": "w1", "image_path": str(gnt),
                              "text": "好", "bounding_box": None, "character_labels": ["好"],
                              "language": "zh", "script_type": "han", "document_type": "sheet",
                              "sample_type": "isolated_character", "license_id": "L",
                              "split": "train", "source_reference": "r",
                              "image_offset": offsets[0], "image_size": 0,
                              "image_format": "gnt"}, ensure_ascii=False)
            (tmp / "train.jsonl").write_text(row + "\n", encoding="utf-8")
            charset = Charset({"name": "t", "version": "1", "characters": "好"})
            plain = UnifiedLineDataset(tmp / "train.jsonl", charset)
            aug = UnifiedLineDataset(tmp / "train.jsonl", charset,
                                     augment_config={"seed": 5})
            base_img, target, text = plain[0]
            aug_img, target2, text2 = aug[0]
            self.assertEqual(target.tolist(), target2.tolist())
            self.assertEqual(text, text2)
            self.assertEqual(tuple(base_img.shape), tuple(aug_img.shape))
            # augmented run is deterministic for the same seed/index
            aug_img2, _, _ = aug[0]
            self.assertTrue(bool((aug_img == aug_img2).all()))


if __name__ == "__main__":
    unittest.main()
