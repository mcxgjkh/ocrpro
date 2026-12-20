import json
import os
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

import build_model_provenance as bmp  # noqa: E402


class ModelProvenanceTest(unittest.TestCase):
    def test_build_and_render(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            ck = root / "best.pt"
            ck.write_bytes(b"checkpoint-bytes")
            charset = root / "charset.json"
            charset.write_text(json.dumps({"name": "t", "version": "1.2", "characters": "ab",
                                           "char_count": 2}), encoding="utf-8")
            split_dir = root / "splits"
            split_dir.mkdir()
            rows = [
                {"sample_id": "s1", "dataset_id": "casia-hwdb2.0", "dataset_version": "2.0",
                 "license_id": "CASIA-HWDB-ACADEMIC"},
            ]
            (split_dir / "train.jsonl").write_text(json.dumps(rows[0]) + "\n", encoding="utf-8")
            summary = {
                "arch": "svtr_lite", "parameters": 1234, "trainable_parameters": 1234,
                "epochs_run": 1, "best": {"cer": 0.5, "epoch": 0},
                "final": {"epoch": 0}, "elapsed_s": 12.5, "device": "cpu", "num_classes": 4,
                "config": {"arch": "svtr_lite", "unified_manifest": str(split_dir),
                           "charset_path": str(charset), "train_split": "train",
                           "val_splits": ["val"], "epochs": 1, "batch_size": 2, "lr": 0.001},
            }
            summary_path = root / "summary.json"
            summary_path.write_text(json.dumps(summary), encoding="utf-8")
            split_report = root / "split_report.json"
            split_report.write_text(json.dumps({
                "counts": {"train": 1, "val": 0, "test": 0},
                "writers": {"train": ["w1"]},
                "leakage_audit": {"ok": True},
                "seed": 1, "val_ratio": 0.1,
            }), encoding="utf-8")
            eval_path = root / "eval.json"
            eval_path.write_text(json.dumps({"splits": {"val": {"samples": 10, "cer": 0.5,
                                                               "line_exact_match": 0.2}}}),
                                 encoding="utf-8")
            licenses = root / "licenses.yaml"
            licenses.write_text("licenses:\n  CASIA-HWDB-ACADEMIC:\n    name: X\n"
                                "    academic_research_allowed: true\n"
                                "    commercial_allowed: false\n"
                                "    model_weights_public_release: not_granted_pending_confirmation\n"
                                "    source_url: https://example\n", encoding="utf-8")
            p = bmp.build_provenance(
                model_id="demo", model_version="0.1.0", repo=root, checkpoint=ck,
                summary_path=summary_path, charset_path=charset,
                split_report_path=split_report, onnx_path=None, eval_path=eval_path,
                license_path=licenses, license_status="weights_not_cleared")
            self.assertEqual(p["architecture"], "svtr_lite")
            self.assertEqual(p["charset"]["num_classes"], 4)
            self.assertEqual(p["checkpoint"]["sha256"],
                             __import__("hashlib").sha256(b"checkpoint-bytes").hexdigest())
            self.assertEqual(p["dataset"]["split_files"]["train"]["sha256"],
                             __import__("hashlib").sha256(
                                 (split_dir / "train.jsonl").read_bytes()).hexdigest())
            self.assertTrue(p["split_report"]["leakage_ok"])
            self.assertIn("CASIA-HWDB-ACADEMIC", p["license_review"]["datasets"])
            self.assertFalse(p["license_review"]["release_allowed"])
            self.assertFalse(p["status"]["deployment_ready"])
            card = bmp.render_card(p)
            self.assertIn("MODEL_CARD", card)
            self.assertIn("not_granted", card)
            self.assertIn("val", card)


if __name__ == "__main__":
    unittest.main()
