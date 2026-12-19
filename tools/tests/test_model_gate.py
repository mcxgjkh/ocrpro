import hashlib
import json
import os
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

from model_gate import (  # noqa: E402
    build_report,
    evaluate_model,
    init_evidence,
    render_markdown,
    verify_artifacts,
)


def sha(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def make_model(status="validated", with_files=True):
    files = []
    if with_files:
        files = [{"name": "det.onnx", "size_bytes": 3, "sha256": sha(b"det")}]
    return {
        "id": "demo-model",
        "status": status,
        "license": "Apache-2.0",
        "license_checked": True,
        "files": files,
    }


def full_evidence():
    return {
        "model_id": "demo-model",
        "runtime": {"passed": True, "engine": "ocrpro_core"},
        "benchmark": {
            "reference_status": "verified_human",
            "dataset": "handwritten-verified-v1",
            "independent_test_set": True,
            "samples": 120,
            "cer": 0.12,
            "wer": 0.18,
        },
        "cross_writer": {"passed": True, "writers": 4, "reference_status": "verified_human"},
        "speed": {"passed": True, "hardware": "RTX 2060", "ms_per_page": 900},
        "regression": {"passed": True},
        "promotion": {"approved": True, "approved_by": "maintainer"},
    }


class ModelGateTest(unittest.TestCase):
    def test_artifact_only_is_not_deployment_ready(self):
        result = evaluate_model(make_model(), models_root=None, evidence=None)
        self.assertTrue(result["stages"]["artifact_verified"])
        self.assertFalse(result["stages"]["runtime_verified"])
        self.assertFalse(result["stages"]["benchmark_verified"])
        self.assertFalse(result["stages"]["deployment_ready"])
        self.assertFalse(result["stages"]["production"])
        self.assertTrue(result["conditions"]["license_ok"])
        self.assertIn("runtime_ok", result["failed_conditions"])

    def test_full_verified_evidence_reaches_production(self):
        result = evaluate_model(make_model(), models_root=None, evidence=full_evidence())
        for name in ("artifact_verified", "runtime_verified", "benchmark_verified",
                     "deployment_ready", "production"):
            self.assertTrue(result["stages"][name], name)
        self.assertEqual(result["failed_conditions"], [])

    def test_user_provided_reference_never_counts_as_benchmark(self):
        evidence = full_evidence()
        evidence["benchmark"]["reference_status"] = "user_provided_unverified"
        evidence["cross_writer"]["reference_status"] = "user_provided_unverified"
        result = evaluate_model(make_model(), models_root=None, evidence=evidence)
        self.assertFalse(result["stages"]["benchmark_verified"])
        self.assertFalse(result["stages"]["deployment_ready"])
        self.assertIn("independent_eval_ok", result["failed_conditions"])
        self.assertIn("cross_writer_ok", result["failed_conditions"])

    def test_synthetic_reference_never_counts_as_benchmark(self):
        evidence = full_evidence()
        evidence["benchmark"]["reference_status"] = "verified_synthetic"
        result = evaluate_model(make_model(), models_root=None, evidence=evidence)
        self.assertFalse(result["stages"]["benchmark_verified"])
        self.assertFalse(result["stages"]["deployment_ready"])

    def test_independent_test_set_and_writer_threshold_required(self):
        evidence = full_evidence()
        evidence["benchmark"]["independent_test_set"] = False
        evidence["cross_writer"]["writers"] = 1
        result = evaluate_model(make_model(), models_root=None, evidence=evidence)
        self.assertTrue(result["stages"]["benchmark_verified"])
        self.assertFalse(result["stages"]["deployment_ready"])
        self.assertIn("independent_eval_ok", result["failed_conditions"])
        self.assertIn("cross_writer_ok", result["failed_conditions"])

    def test_local_file_hash_mismatch_fails_artifact_gate(self):
        model = make_model()
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / "det.onnx").write_bytes(b"bad")
            ok, detail = verify_artifacts(model, root)
            self.assertFalse(ok)
            self.assertEqual(detail["local_files_checked"], 1)
            self.assertEqual(detail["local_files_matched"], 0)
            (root / "det.onnx").write_bytes(b"det")
            ok, detail = verify_artifacts(model, root)
            self.assertTrue(ok)
            self.assertEqual(detail["local_files_matched"], 1)

    def test_missing_license_or_files_is_experimental_and_not_artifact_verified(self):
        model = make_model(with_files=False)
        model["license_checked"] = False
        model["license"] = "TBD"
        result = evaluate_model(model, models_root=None, evidence=None)
        self.assertFalse(result["stages"]["artifact_verified"])
        self.assertTrue(result["stages"]["experimental"])
        self.assertFalse(result["conditions"]["license_ok"])

    def test_evidence_model_id_mismatch_raises(self):
        evidence = full_evidence()
        evidence["model_id"] = "other"
        with self.assertRaises(ValueError):
            evaluate_model(make_model(), models_root=None, evidence=evidence)

    def test_build_report_summary_and_markdown(self):
        registry = {"models": [make_model(), make_model(status="experimental")]}
        report = build_report(registry, None, {"demo-model": full_evidence()})
        self.assertEqual(report["summary"]["total"], 2)
        self.assertEqual(report["summary"]["deployment_ready"], 2)
        text = render_markdown(report)
        self.assertIn("MODEL_GATE_REPORT", text)
        self.assertIn("demo-model", text)

    def test_init_evidence_template_and_no_overwrite(self):
        registry = {"models": [make_model()]}
        with tempfile.TemporaryDirectory() as tmp:
            path = init_evidence("demo-model", registry, Path(tmp))
            data = json.loads(path.read_text(encoding="utf-8"))
            self.assertEqual(data["model_id"], "demo-model")
            self.assertFalse(data["runtime"]["passed"])
            with self.assertRaises(SystemExit):
                init_evidence("demo-model", registry, Path(tmp))


if __name__ == "__main__":
    unittest.main()
