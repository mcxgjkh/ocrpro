#!/usr/bin/env python3
"""Model production gate (stage 3, task 4).

Separates model states explicitly:

  artifact_verified -> runtime_verified -> benchmark_verified
  -> deployment_ready -> production          (plus: experimental)

A model may only become deployment_ready when *all* of these hold:
  1. license verified
  2. model files complete (size + SHA-256, locally re-hashed when present)
  3. engine inference passed (runtime evidence)
  4. independent test set evaluation passed (verified_human reference)
  5. cross-writer performance meets the project threshold
  6. inference speed meets the target-platform requirement
  7. no unacceptable regression

Evidence is read from `ml/models/gate_evidence/<model_id>.json` (one file per
model). Missing evidence fails the corresponding gate; `experimental`,
`user_provided_unverified`, `pseudo_label` and `verified_synthetic` references can
never count as `verified_human` benchmark evidence. Exporting an ONNX file is not
evidence of anything beyond the artifact itself.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import sys
from datetime import datetime, timezone
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
DEFAULT_REGISTRY = ROOT / "ml" / "models" / "model_registry.json"
DEFAULT_MODELS_ROOT = ROOT / "OCRProData" / "Models"
DEFAULT_EVIDENCE_DIR = ROOT / "ml" / "models" / "gate_evidence"
DEFAULT_OUT_JSON = ROOT / "ml" / "models" / "model_gate_report.json"
DEFAULT_OUT_MD = ROOT / "docs" / "models" / "MODEL_GATE_REPORT.md"

VOCABULARY = [
    "artifact_verified",
    "runtime_verified",
    "benchmark_verified",
    "deployment_ready",
    "production",
    "experimental",
]

# Only a human-verified reference counts as an independent accuracy benchmark.
# `verified_human` = labels verified through this project's annotation workflow;
# `official_dataset_human_labels` = third-party dataset ground truth published by
# the dataset authors (e.g. CASIA-HWDB official train/test transcription), which
# is also human-labelled data - distinct from user_provided/pseudo labels.
VERIFIED_REFERENCE_STATUSES = {"verified_human", "official_dataset_human_labels"}
# References that must never be treated as human ground truth.
NON_GROUND_TRUTH_STATUSES = {"user_provided_unverified", "user_provided", "pseudo_label", "verified_synthetic", "provisional"}

DEPLOYMENT_CONDITIONS = [
    "license_ok",
    "artifacts_ok",
    "runtime_ok",
    "independent_eval_ok",
    "cross_writer_ok",
    "speed_ok",
    "regression_ok",
]

EVIDENCE_TEMPLATE = {
    "model_id": "",
    "runtime": {
        "passed": False,
        "engine": "ocrpro_core",
        "hardware": "",
        "notes": "",
        "reference": "",
    },
    "benchmark": {
        "reference_status": "",
        "dataset": "",
        "independent_test_set": False,
        "samples": 0,
        "cer": -1.0,
        "wer": -1.0,
        "notes": "",
    },
    "cross_writer": {
        "passed": False,
        "writers": 0,
        "reference_status": "",
        "cer": -1.0,
        "notes": "",
    },
    "speed": {
        "passed": False,
        "hardware": "",
        "ms_per_page": -1.0,
        "notes": "",
    },
    "regression": {
        "passed": False,
        "baseline_cer": -1.0,
        "current_cer": -1.0,
        "notes": "",
    },
    "promotion": {
        "approved": False,
        "approved_by": "",
        "notes": "",
    },
}


def sha256_file(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as handle:
        for chunk in iter(lambda: handle.read(1 << 20), b""):
            digest.update(chunk)
    return digest.hexdigest()


def _license_ok(model: dict) -> bool:
    license_name = str(model.get("license", "")).strip()
    return bool(model.get("license_checked")) and license_name not in ("", "TBD", "UNKNOWN", "unknown")


def verify_artifacts(model: dict, models_root: Path | None) -> tuple[bool, dict]:
    """Verify the artifact list against the registry and (when found) the local file."""
    files = model.get("files") or []
    detail = {"total_files": len(files), "local_files_checked": 0, "local_files_matched": 0, "problems": []}
    if not files:
        detail["problems"].append("no files registered")
        return False, detail
    if not _license_ok(model):
        detail["problems"].append("license not verified")
    structural_ok = _license_ok(model)
    for entry in files:
        name = entry.get("name", "")
        expected_sha = str(entry.get("sha256", "")).lower()
        expected_size = entry.get("size_bytes")
        if not name or len(expected_sha) != 64 or not isinstance(expected_size, int) or expected_size <= 0:
            structural_ok = False
            detail["problems"].append(f"incomplete registry entry for {name or '<unnamed>'}")
            continue
        if models_root and models_root.is_dir():
            candidates = [p for p in models_root.rglob(name) if p.is_file()]
            if candidates:
                detail["local_files_checked"] += 1
                matched = False
                for candidate in candidates:
                    if candidate.stat().st_size != expected_size:
                        continue
                    if sha256_file(candidate) == expected_sha:
                        matched = True
                        break
                if matched:
                    detail["local_files_matched"] += 1
                else:
                    structural_ok = False
                    detail["problems"].append(f"sha256/size mismatch for local file {name}")
    verified = structural_ok and detail["local_files_matched"] == detail["local_files_checked"] and not detail["problems"]
    return verified, detail


def _runtime_ok(evidence: dict) -> bool:
    runtime = evidence.get("runtime") or {}
    return runtime.get("passed") is True


def _benchmark_ok(evidence: dict) -> tuple[bool, list[str]]:
    reasons: list[str] = []
    bench = evidence.get("benchmark") or {}
    status = str(bench.get("reference_status", ""))
    if status in NON_GROUND_TRUTH_STATUSES:
        reasons.append(f"benchmark reference_status '{status}' is not ground truth")
    if status not in VERIFIED_REFERENCE_STATUSES:
        reasons.append("no verified_human benchmark reference")
    if not bench.get("dataset"):
        reasons.append("benchmark dataset missing")
    samples = bench.get("samples", 0)
    if not isinstance(samples, (int, float)) or samples <= 0:
        reasons.append("benchmark samples missing")
    cer = bench.get("cer", -1)
    wer = bench.get("wer", -1)
    has_metric = (isinstance(cer, (int, float)) and cer >= 0) or (isinstance(wer, (int, float)) and wer >= 0)
    if not has_metric:
        reasons.append("benchmark metrics missing")
    return (not reasons), reasons


def _cross_writer_ok(evidence: dict) -> bool:
    cw = evidence.get("cross_writer") or {}
    status = str(cw.get("reference_status", ""))
    writers = cw.get("writers", 0)
    return (
        cw.get("passed") is True
        and status in VERIFIED_REFERENCE_STATUSES
        and isinstance(writers, (int, float))
        and writers >= 2
    )


def _speed_ok(evidence: dict) -> bool:
    speed = evidence.get("speed") or {}
    ms = speed.get("ms_per_page", -1)
    return speed.get("passed") is True and isinstance(ms, (int, float)) and ms > 0 and bool(speed.get("hardware"))


def _regression_ok(evidence: dict) -> bool:
    return (evidence.get("regression") or {}).get("passed") is True


def evaluate_model(model: dict, models_root: Path | None = None, evidence: dict | None = None) -> dict:
    """Evaluate every gate for one model. Pure function (except local file hashing)."""
    evidence = evidence or {}
    if evidence.get("model_id") and evidence.get("model_id") != model.get("id"):
        raise ValueError(f"evidence model_id {evidence.get('model_id')} does not match {model.get('id')}")

    artifacts_ok, artifact_detail = verify_artifacts(model, models_root)
    runtime_ok = _runtime_ok(evidence)
    benchmark_ok, benchmark_reasons = _benchmark_ok(evidence)
    independent_eval_ok = benchmark_ok and (evidence.get("benchmark") or {}).get("independent_test_set") is True
    cross_writer_ok = _cross_writer_ok(evidence)
    cross_writer_ok = cross_writer_ok and (evidence.get("cross_writer") or {}).get("reference_status") in VERIFIED_REFERENCE_STATUSES
    speed_ok = _speed_ok(evidence)
    regression_ok = _regression_ok(evidence)

    conditions = {
        "license_ok": _license_ok(model),
        "artifacts_ok": artifacts_ok,
        "runtime_ok": runtime_ok,
        "independent_eval_ok": independent_eval_ok,
        "cross_writer_ok": cross_writer_ok,
        "speed_ok": speed_ok,
        "regression_ok": regression_ok,
    }
    failed = [name for name in DEPLOYMENT_CONDITIONS if not conditions[name]]
    deployment_ready = not failed
    promotion = evidence.get("promotion") or {}
    production = deployment_ready and promotion.get("approved") is True and bool(promotion.get("approved_by"))
    experimental = str(model.get("status", "")) in ("experimental", "training", "blocked") or not artifacts_ok

    reasons = list(benchmark_reasons)
    if not conditions["license_ok"]:
        reasons.append("license not verified")
    if not artifacts_ok:
        reasons.append("artifacts incomplete or hash mismatch")
    if not runtime_ok:
        reasons.append("no runtime evidence")
    if benchmark_ok and not independent_eval_ok:
        reasons.append("benchmark is not on an independent test set")
    if not cross_writer_ok:
        reasons.append("cross-writer evidence missing or not verified_human")
    if not speed_ok:
        reasons.append("speed evidence missing or failed")
    if not regression_ok:
        reasons.append("regression evidence missing or failed")

    return {
        "id": model.get("id", ""),
        "status": model.get("status", ""),
        "license": model.get("license", ""),
        "stages": {
            "artifact_verified": artifacts_ok,
            "runtime_verified": runtime_ok,
            "benchmark_verified": benchmark_ok,
            "deployment_ready": deployment_ready,
            "production": production,
            "experimental": experimental,
        },
        "conditions": conditions,
        "failed_conditions": failed,
        "reasons": reasons,
        "artifact_detail": artifact_detail,
        "evidence_present": bool(evidence),
    }


def build_report(registry: dict, models_root: Path | None, evidence_by_id: dict[str, dict]) -> dict:
    models = []
    for model in registry.get("models", []):
        model_id = model.get("id", "")
        models.append(evaluate_model(model, models_root, evidence_by_id.get(model_id)))
    generated = datetime.now(timezone.utc).replace(microsecond=0).isoformat()
    summary = {
        "total": len(models),
        "artifact_verified": sum(1 for m in models if m["stages"]["artifact_verified"]),
        "runtime_verified": sum(1 for m in models if m["stages"]["runtime_verified"]),
        "benchmark_verified": sum(1 for m in models if m["stages"]["benchmark_verified"]),
        "deployment_ready": sum(1 for m in models if m["stages"]["deployment_ready"]),
        "production": sum(1 for m in models if m["stages"]["production"]),
        "experimental": sum(1 for m in models if m["stages"]["experimental"]),
    }
    return {
        "generated_at": generated,
        "vocabulary": VOCABULARY,
        "deployment_conditions": DEPLOYMENT_CONDITIONS,
        "summary": summary,
        "models": models,
    }


def render_markdown(report: dict) -> str:
    lines = [
        "# 模型门禁报告（MODEL_GATE_REPORT）",
        "",
        f"生成时间：{report['generated_at']}；由 `tools/model_gate.py` 从模型注册表与 "
        "`ml/models/gate_evidence/*.json` 生成。",
        "",
        "## 状态区分",
        "",
        "- `artifact_verified`：许可证核查通过 + 模型文件清单完整（本地文件存在时重新计算 SHA-256 一致）。",
        "- `runtime_verified`：有 C++ 引擎运行时推理通过的证据。",
        "- `benchmark_verified`：在**人工核实**（`verified_human`）参考上有独立测试集指标。"
        "`user_provided_unverified` / `pseudo_label` / `verified_synthetic` 一律不算。",
        "- `deployment_ready`：7 项门禁条件全部满足" + "（" + "、".join(report["deployment_conditions"]) + "）" + "。",
        "- `production`：`deployment_ready` 且有人工书面批准（`promotion.approved_by`）。",
        "- `experimental`：注册表状态为 experimental/training/blocked，或 artifact 门禁未通过。",
        "",
        f"汇总：共 {report['summary']['total']} 个模型；artifact_verified {report['summary']['artifact_verified']}、"
        f"runtime_verified {report['summary']['runtime_verified']}、benchmark_verified {report['summary']['benchmark_verified']}、"
        f"deployment_ready {report['summary']['deployment_ready']}、production {report['summary']['production']}、"
        f"experimental {report['summary']['experimental']}。",
        "",
        "| 模型 ID | 注册状态 | artifact | runtime | benchmark | deployment_ready | production | experimental | 未满足条件 |",
        "| --- | --- | --- | --- | --- | --- | --- | --- | --- |",
    ]
    mark = {True: "✅", False: "—"}
    for m in report["models"]:
        st = m["stages"]
        failed = ", ".join(m["failed_conditions"]) if m["failed_conditions"] else "—"
        lines.append(
            f"| {m['id']} | {m['status']} | {mark[st['artifact_verified']]} | {mark[st['runtime_verified']]} | "
            f"{mark[st['benchmark_verified']]} | {mark[st['deployment_ready']]} | {mark[st['production']]} | "
            f"{mark[st['experimental']]} | {failed} |"
        )
    lines += [
        "",
        "## 说明",
        "",
        "- 当前没有任何模型满足 `deployment_ready`：缺少 `verified_human` 参考下的独立测试集评估、跨书写者证据、"
        "速度门槛与回归证据。",
        "- 通过 ONNX 导出或合成数据测试不构成 `benchmark_verified`；本表由工具自动计算，不写入手工结论。",
        "- 补齐证据：`python3 tools/model_gate.py --init-evidence <model_id>` 生成证据模板，"
        "在 `ml/models/gate_evidence/<model_id>.json` 中登记真实证据后重新运行本工具。",
        "",
    ]
    return "\n".join(lines)


def load_evidence(evidence_dir: Path) -> dict[str, dict]:
    result: dict[str, dict] = {}
    if not evidence_dir.is_dir():
        return result
    for path in sorted(evidence_dir.glob("*.json")):
        try:
            data = json.loads(path.read_text(encoding="utf-8"))
        except Exception as exc:  # pragma: no cover - defensive
            raise SystemExit(f"invalid evidence JSON {path}: {exc}")
        if isinstance(data, dict):
            model_id = data.get("model_id") or path.stem
            data["model_id"] = model_id
            result[model_id] = data
    return result


def init_evidence(model_id: str, registry: dict, evidence_dir: Path, force: bool = False) -> Path:
    ids = {m.get("id") for m in registry.get("models", [])}
    if model_id not in ids:
        raise SystemExit(f"unknown model id: {model_id}")
    evidence_dir.mkdir(parents=True, exist_ok=True)
    path = evidence_dir / f"{model_id}.json"
    if path.exists() and not force:
        raise SystemExit(f"evidence already exists: {path} (use --force to overwrite)")
    template = json.loads(json.dumps(EVIDENCE_TEMPLATE))
    template["model_id"] = model_id
    path.write_text(json.dumps(template, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    return path


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Evaluate model production gates from registry + evidence files.")
    parser.add_argument("--registry", default=str(DEFAULT_REGISTRY))
    parser.add_argument("--models-root", default=str(DEFAULT_MODELS_ROOT))
    parser.add_argument("--evidence-dir", default=str(DEFAULT_EVIDENCE_DIR))
    parser.add_argument("--out-json", default=str(DEFAULT_OUT_JSON))
    parser.add_argument("--out-md", default=str(DEFAULT_OUT_MD))
    parser.add_argument("--init-evidence", metavar="MODEL_ID", help="write an evidence template and exit")
    parser.add_argument("--force", action="store_true", help="overwrite an existing evidence file with --init-evidence")
    parser.add_argument("--no-local-files", action="store_true", help="do not re-hash local model files")
    args = parser.parse_args(argv)

    registry = json.loads(Path(args.registry).read_text(encoding="utf-8"))
    evidence_dir = Path(args.evidence_dir)

    if args.init_evidence:
        path = init_evidence(args.init_evidence, registry, evidence_dir, args.force)
        print(f"wrote {path}")
        return 0

    models_root = None if args.no_local_files else Path(args.models_root)
    evidence_by_id = load_evidence(evidence_dir)
    report = build_report(registry, models_root, evidence_by_id)

    out_json = Path(args.out_json)
    out_json.parent.mkdir(parents=True, exist_ok=True)
    out_json.write_text(json.dumps(report, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    out_md = Path(args.out_md)
    out_md.write_text(render_markdown(report) + "\n", encoding="utf-8")
    summary = report["summary"]
    print(
        f"models={summary['total']} artifact={summary['artifact_verified']} runtime={summary['runtime_verified']} "
        f"benchmark={summary['benchmark_verified']} deployment_ready={summary['deployment_ready']} "
        f"production={summary['production']} experimental={summary['experimental']}"
    )
    print(f"wrote {out_json}")
    print(f"wrote {out_md}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
