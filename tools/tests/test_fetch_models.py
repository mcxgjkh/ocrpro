import json
import os
import sys
import tempfile
import unittest
import zipfile

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

from fetch_models import install_from_wheel, load_registry, sha256_file  # noqa: E402


class FetchModelsTest(unittest.TestCase):
    def _make_wheel(self, path: str, files: dict) -> None:
        with zipfile.ZipFile(path, "w") as zf:
            for name, data in files.items():
                zf.writestr("pkg/models/" + name, data)

    def test_install_verifies_and_activates(self):
        with tempfile.TemporaryDirectory() as tmp:
            wheel = os.path.join(tmp, "pkg-1.0.whl")
            self._make_wheel(wheel, {"m.onnx": b"model bytes"})
            model = {
                "id": "m1", "version": "1.0", "category": "General",
                "license_checked": True,
                "files": [{"name": "m.onnx", "sha256": sha256_file(wheel) if False else
                           __import__("hashlib").sha256(b"model bytes").hexdigest()}],
            }
            result = install_from_wheel(__import__("pathlib").Path(wheel), model,
                                        __import__("pathlib").Path(tmp) / "Models")
            self.assertEqual(result["version"], "1.0")
            self.assertTrue(os.path.exists(os.path.join(tmp, "Models", "General", "m1", "1.0", "m.onnx")))
            current = open(os.path.join(tmp, "Models", "General", "m1", "CURRENT")).read().strip()
            self.assertEqual(current, "1.0")

    def test_bad_sha_rejected_and_no_file_left(self):
        with tempfile.TemporaryDirectory() as tmp:
            wheel = os.path.join(tmp, "pkg-bad.whl")
            self._make_wheel(wheel, {"m.onnx": b"tampered"})
            model = {"id": "m2", "version": "1.0", "category": "General",
                     "license_checked": True,
                     "files": [{"name": "m.onnx", "sha256": "0" * 64}]}
            with self.assertRaises(ValueError):
                install_from_wheel(__import__("pathlib").Path(wheel), model,
                                   __import__("pathlib").Path(tmp) / "Models")
            self.assertFalse(os.path.exists(
                os.path.join(tmp, "Models", "General", "m2", "1.0", "m.onnx")))

    def test_license_unchecked_refused(self):
        with tempfile.TemporaryDirectory() as tmp:
            model = {"id": "m3", "version": "1.0", "license_checked": False,
                     "files": [{"name": "x.onnx", "sha256": "0" * 64}]}
            with self.assertRaises(ValueError):
                install_from_wheel(__import__("pathlib").Path("x.whl"), model,
                                   __import__("pathlib").Path(tmp))

    def test_registry_contains_verified_rapidocr(self):
        reg = load_registry()
        model = next(m for m in reg["models"] if m["id"] == "rapidocr-ppocrv4-onnx")
        self.assertTrue(model["license_checked"])
        self.assertEqual(len(model["files"]), 3)


if __name__ == "__main__":
    unittest.main()
