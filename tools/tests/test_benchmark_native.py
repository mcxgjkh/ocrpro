import json
import os
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

from benchmark_native import pick_det_rec, resolve_model_dir  # noqa: E402


class BenchmarkNativeTest(unittest.TestCase):
    def test_resolve_prefers_current_and_picks_det_rec(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            model = {"id": "m1", "version": "1.0", "category": "General", "files": [
                {"name": "a_det.onnx"}, {"name": "a_rec.onnx"}]}
            v1 = root / "General" / "m1" / "1.0"
            v1.mkdir(parents=True)
            for name in ("a_det.onnx", "a_rec.onnx"):
                (v1 / name).write_bytes(b"x")
            (v1.parent / "CURRENT").write_text("1.0\n")
            resolved = resolve_model_dir(root, model)
            self.assertEqual(resolved, v1)
            det, rec = pick_det_rec(model, resolved)
            self.assertEqual(det.name, "a_det.onnx")
            self.assertEqual(rec.name, "a_rec.onnx")

    def test_missing_files_returns_none(self):
        with tempfile.TemporaryDirectory() as tmp:
            model = {"id": "m2", "version": "1.0", "category": "General",
                     "files": [{"name": "det.onnx"}]}
            self.assertIsNone(resolve_model_dir(Path(tmp), model))
            v = Path(tmp) / "General" / "m2" / "1.0"
            v.mkdir(parents=True)
            self.assertIsNone(pick_det_rec(model, v))


if __name__ == "__main__":
    unittest.main()
