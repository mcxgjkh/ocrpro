import json
import os
import sys
import tempfile
import unittest
import zipfile

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

import hashlib  # noqa: E402
import threading  # noqa: E402
from http.server import BaseHTTPRequestHandler, HTTPServer  # noqa: E402
from pathlib import Path  # noqa: E402

from fetch_models import (has_direct_urls, install_from_urls, install_from_wheel,  # noqa: E402
                          load_registry, sha256_file)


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


class _RangeHandler(BaseHTTPRequestHandler):
    payload = b""
    requests_seen = []

    def do_GET(self):  # noqa: N802
        rng = self.headers.get("Range")
        type(self).requests_seen.append(rng)
        data = type(self).payload
        if rng and rng.startswith("bytes="):
            start = int(rng.split("=")[1].split("-")[0])
            if start > 0:
                self.send_response(206)
                self.send_header("Content-Range", f"bytes {start}-{len(data)-1}/{len(data)}")
                body = data[start:]
            else:
                self.send_response(200)
                body = data
        else:
            self.send_response(200)
            body = data
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def log_message(self, *args):
        pass


class UrlInstallTest(unittest.TestCase):
    def _serve(self, payload: bytes):
        _RangeHandler.payload = payload
        _RangeHandler.requests_seen = []
        server = HTTPServer(("127.0.0.1", 0), _RangeHandler)
        thread = threading.Thread(target=server.serve_forever, daemon=True)
        thread.start()
        self.addCleanup(server.server_close)
        self.addCleanup(server.shutdown)
        return f"http://127.0.0.1:{server.server_port}/model.onnx"

    def test_direct_url_install_and_resume(self):
        payload = b"direct model bytes " * 100
        url = self._serve(payload)
        model = {"id": "u1", "version": "1.0", "category": "General", "license_checked": True,
                 "files": [{"name": "m.onnx", "url": url,
                            "sha256": hashlib.sha256(payload).hexdigest(),
                            "size_bytes": len(payload)}]}
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp) / "Models"
            target = root / "General" / "u1" / "1.0"
            target.mkdir(parents=True)
            (target / "m.onnx.part").write_bytes(payload[:40])
            result = install_from_urls(model, root)
            self.assertEqual(result["version"], "1.0")
            self.assertEqual((target / "m.onnx").read_bytes(), payload)
            self.assertFalse((target / "m.onnx.part").exists())
            self.assertIn("bytes=40-", _RangeHandler.requests_seen)
            self.assertEqual((root / "General" / "u1" / "CURRENT").read_text().strip(), "1.0")

    def test_direct_url_bad_sha_leaves_nothing(self):
        url = self._serve(b"tampered payload")
        model = {"id": "u2", "version": "1.0", "category": "General", "license_checked": True,
                 "files": [{"name": "m.onnx", "url": url, "sha256": "0" * 64}]}
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp) / "Models"
            with self.assertRaises(ValueError):
                install_from_urls(model, root)
            self.assertFalse((root / "General" / "u2" / "1.0" / "m.onnx").exists())
            self.assertFalse((root / "General" / "u2" / "1.0" / "m.onnx.part").exists())

    def test_layout_model_registered_with_direct_url(self):
        reg = load_registry()
        model = next(m for m in reg["models"] if m["id"] == "pp-doclayoutv3-onnx")
        self.assertTrue(model["license_checked"])
        self.assertEqual(model["category"], "Layout")
        self.assertEqual(len(model["files"]), 1)
        spec = model["files"][0]
        self.assertEqual(len(spec["sha256"]), 64)
        self.assertTrue(spec["url"].startswith("https://"))
        self.assertGreater(spec["size_bytes"], 100_000_000)

    def test_local_only_model_is_registered_but_not_downloadable(self):
        reg = load_registry()
        model = next(m for m in reg["models"] if m["id"] == "ocrpro-ctc-crnn-synthetic")
        self.assertTrue(model["local_only"])
        self.assertEqual(model["status"], "experimental")
        self.assertEqual(len(model["files"]), 1)
        self.assertEqual(len(model["files"][0]["sha256"]), 64)
        self.assertNotIn("url", model["files"][0])
        self.assertFalse(has_direct_urls(model))

    def test_registry_v5_v6_manifests_verified(self):
        reg = load_registry()
        for mid, count in [("ppocrv5-mobile-onnx", 2), ("ppocrv5-server-onnx", 2),
                           ("ppocrv6-tiny-onnx", 2), ("ppocrv6-small-onnx", 2),
                           ("ppocrv6-medium-onnx", 2)]:
            model = next(m for m in reg["models"] if m["id"] == mid)
            self.assertTrue(model["license_checked"])
            self.assertEqual(len(model["files"]), count)
            for spec in model["files"]:
                self.assertEqual(len(spec["sha256"]), 64)
                self.assertTrue(spec["url"].startswith("https://"))
                self.assertGreater(spec["size_bytes"], 0)


if __name__ == "__main__":
    unittest.main()
