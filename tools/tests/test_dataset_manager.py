import hashlib
import http.server
import os
import sys
import tempfile
import threading
import unittest
import zipfile
from pathlib import Path

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

import yaml  # noqa: E402

import dataset_manager as dm  # noqa: E402


PAYLOAD = bytes(range(256)) * 512  # 128 KiB


class RangeHandler(http.server.BaseHTTPRequestHandler):
    def do_GET(self):  # noqa: N802
        data = PAYLOAD
        rng = self.headers.get("Range")
        if rng and rng.startswith("bytes="):
            start = int(rng.split("=")[1].split("-")[0])
            body = data[start:]
            self.send_response(206)
            self.send_header("Content-Range", f"bytes {start}-{len(data) - 1}/{len(data)}")
        else:
            body = data
            self.send_response(200)
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def log_message(self, *args):  # silence test server
        pass


class DatasetManagerTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), RangeHandler)
        cls.port = cls.server.server_address[1]
        cls.thread = threading.Thread(target=cls.server.serve_forever, daemon=True)
        cls.thread.start()

    @classmethod
    def tearDownClass(cls):
        cls.server.shutdown()
        cls.server.server_close()

    def test_repository_registry_and_licenses_validate(self):
        registry = dm.load_yaml(dm.DEFAULT_REGISTRY)
        licenses = dm.load_yaml(dm.DEFAULT_LICENSES)
        self.assertEqual(dm.validate_registry(registry, licenses), [])
        ids = {d["id"] for d in registry["datasets"]}
        self.assertTrue({"casia-hwdb1.1", "casia-hwdb2.0", "scut-ept", "iam"}.issubset(ids))

    def test_validate_flags_missing_license_field_and_bad_access(self):
        registry = {"datasets": [{
            "id": "x", "name": "x", "version": "1", "modality": "offline_image",
            "sample_type": "text_line", "languages": ["zh"], "official_page": "https://e",
            "license_id": "L1", "access_mode": "weird", "requires_application": False,
            "files": [], "storage": "datasets/raw/x",
        }]}
        licenses = {"licenses": {"L1": {"name": "L1"}}}
        problems = dm.validate_registry(registry, licenses)
        self.assertTrue(any("invalid access_mode" in p for p in problems))
        self.assertTrue(any("missing field" in p for p in problems))

    def test_license_gate_blocks_application_datasets(self):
        registry = dm.load_yaml(dm.DEFAULT_REGISTRY)
        licenses = dm.load_yaml(dm.DEFAULT_LICENSES)
        lic_map = licenses["licenses"]
        scut = next(d for d in registry["datasets"] if d["id"] == "scut-ept")
        refusal = dm.check_fetch_allowed(scut, lic_map[scut["license_id"]], True)
        self.assertIn("manual authorization", refusal)
        hwdb = next(d for d in registry["datasets"] if d["id"] == "casia-hwdb2.0")
        lic = lic_map[hwdb["license_id"]]
        self.assertIn("--academic-research", dm.check_fetch_allowed(hwdb, lic, False))
        self.assertEqual(dm.check_fetch_allowed(hwdb, lic, True), "")

    def test_fetch_refuses_application_dataset(self):
        registry = dm.load_yaml(dm.DEFAULT_REGISTRY)
        licenses = dm.load_yaml(dm.DEFAULT_LICENSES)
        with tempfile.TemporaryDirectory() as tmp, self.assertRaises(SystemExit):
            dm.fetch_dataset(registry, licenses, "scut-ept", True, 2, Path(tmp) / "state.yaml",
                             Path(tmp) / "download")

    def test_download_file_resumes_and_hashes(self):
        url = f"http://127.0.0.1:{self.port}/file.bin"
        with tempfile.TemporaryDirectory() as tmp:
            dest = Path(tmp) / "file.bin"
            part = dest.with_name(dest.name + ".part")
            part.write_bytes(PAYLOAD[:1000])
            result = dm.download_file(url, dest, len(PAYLOAD), retries=1)
            self.assertTrue(result["resumed"])
            self.assertEqual(dest.read_bytes(), PAYLOAD)
            self.assertEqual(result["sha256"], hashlib.sha256(PAYLOAD).hexdigest())
            again = dm.download_file(url, dest, len(PAYLOAD), retries=1)
            self.assertTrue(again["already_complete"])
            with self.assertRaises(RuntimeError):
                dm.download_file(url, Path(tmp) / "bad.bin", len(PAYLOAD) + 1, retries=1)

    def test_safe_extract_rejects_traversal(self):
        with tempfile.TemporaryDirectory() as tmp:
            tmp_path = Path(tmp)
            bad = tmp_path / "bad.zip"
            with zipfile.ZipFile(bad, "w") as zf:
                zf.writestr("../evil.txt", "x")
            with self.assertRaises(ValueError):
                dm.safe_extract_zip(bad, tmp_path / "out")
            self.assertFalse((tmp_path / "evil.txt").exists())
            good = tmp_path / "good.zip"
            with zipfile.ZipFile(good, "w") as zf:
                zf.writestr("sub/a.txt", "hello")
            self.assertEqual(dm.safe_extract_zip(good, tmp_path / "out2"), 1)
            self.assertEqual((tmp_path / "out2" / "sub" / "a.txt").read_text(), "hello")

    def test_fetch_and_unpack_end_to_end(self):
        url = f"http://127.0.0.1:{self.port}/a.zip"
        with tempfile.TemporaryDirectory() as tmp:
            tmp_path = Path(tmp)
            registry = {"datasets": [{
                "id": "demo", "name": "Demo", "version": "1.0", "modality": "offline_image",
                "sample_type": "text_line", "languages": ["zh"],
                "official_page": "http://127.0.0.1/", "license_id": "L1",
                "access_mode": "academic_direct_download", "requires_application": False,
                "files": [{"name": "a.zip", "bytes": len(PAYLOAD), "split": "train", "url": url}],
                "storage": "datasets/raw/demo/1.0",
            }]}
            licenses = {"licenses": {"L1": {
                "name": "L1", "copyright_holder": "x", "source_url": "http://x",
                "terms_summary": "academic only", "academic_research_allowed": True,
                "commercial_allowed": False, "requires_application": False,
                "raw_redistribution_allowed": False, "converted_redistribution_allowed": False,
                "model_weights_public_release": "not_granted_pending_confirmation",
                "attribution_required": True, "citation": "x", "checked_at": "2026-12-20",
            }}}
            state = tmp_path / "state.yaml"
            download_root = tmp_path / "download"
            result = dm.fetch_dataset(registry, licenses, "demo", True, 2, state, download_root)
            self.assertEqual(result["failures"], [])
            state_data = dm.load_yaml(state)
            self.assertEqual(len(state_data["downloads"]), 1)
            self.assertEqual(state_data["downloads"][0]["sha256"],
                             hashlib.sha256(PAYLOAD).hexdigest())
            # A zip payload is invalid, so unpack uses a real zip separately.
            raw_root = tmp_path / "raw"
            real_zip = download_root / "demo" / "a.zip"
            with zipfile.ZipFile(real_zip, "w") as zf:
                zf.writestr("train/page1.dgrl", b"data")
            dm.unpack_dataset(registry, "demo", state, download_root, raw_root)
            self.assertTrue((raw_root / "demo" / "1.0" / "train" / "page1.dgrl").is_file())


if __name__ == "__main__":
    unittest.main()
