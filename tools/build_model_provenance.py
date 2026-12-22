#!/usr/bin/env python3
"""Build MODEL_PROVENANCE.json and MODEL_CARD.md from a trained experiment.

Collects the records required by stage-4 plan §9: model id/version, git commit,
checkpoint & ONNX hashes, architecture/parameters, dataset ids/versions and
split hashes, charset version/hash, training config, evaluation metrics, license
review status, inference environment and intended limitations.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import platform
import subprocess
import sys
from datetime import datetime, timezone
from pathlib import Path

import yaml


def sha256_file(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as handle:
        for chunk in iter(lambda: handle.read(1 << 20), b""):
            digest.update(chunk)
    return digest.hexdigest()


def git_commit(repo: Path) -> str:
    try:
        return subprocess.check_output(["git", "-C", str(repo), "rev-parse", "HEAD"],
                                       text=True).strip()
    except Exception:
        return ""


def build_provenance(
    *,
    model_id: str,
    model_version: str,
    repo: Path,
    checkpoint: Path,
    summary_path: Path,
    charset_path: Path | None = None,
    split_report_path: Path | None = None,
    onnx_path: Path | None = None,
    eval_path: Path | None = None,
    license_path: Path | None = None,
    license_status: str = "weights_not_cleared",
    release_allowed: bool = False,
) -> dict:
    summary = json.loads(summary_path.read_text(encoding="utf-8"))
    config = summary.get("config", {})
    charset_path = charset_path or (Path(config["charset_path"]) if config.get("charset_path") else None)
    charset = None
    if charset_path and charset_path.is_file():
        data = json.loads(charset_path.read_text(encoding="utf-8"))
        charset = {
            "name": data.get("name"), "version": str(data.get("version")),
            "char_count": data.get("char_count", len(str(data.get("characters", "")))),
            "num_classes": data.get("char_count", len(str(data.get("characters", "")))) + 2,
            "sha256": sha256_file(charset_path),
        }
    dataset = {"unified_manifest": config.get("unified_manifest", ""),
               "train_split": config.get("train_split", ""),
               "val_splits": config.get("val_splits", []),
               "dataset_ids": []}
    if config.get("unified_manifest"):
        split_dir = Path(config["unified_manifest"])
        for name in ("train", "val", "test"):
            f = split_dir / f"{name}.jsonl"
            if f.is_file():
                dataset.setdefault("split_files", {})[name] = {
                    "path": str(f), "sha256": sha256_file(f),
                }
        first = split_dir / "train.jsonl"
        if first.is_file():
            ids = {}
            with first.open(encoding="utf-8") as handle:
                for line in handle:
                    if not line.strip():
                        continue
                    row = json.loads(line)
                    ids[f"{row.get('dataset_id')}@{row.get('dataset_version')}"] = (
                        row.get("dataset_id"), row.get("dataset_version"), row.get("license_id"))
            dataset["dataset_ids"] = [dict(zip(("dataset_id", "dataset_version", "license_id"), v))
                                      for v in sorted(ids.values(), key=lambda x: str(x[0]))]
    split_report = None
    if split_report_path and split_report_path.is_file():
        raw = json.loads(split_report_path.read_text(encoding="utf-8"))
        split_report = {
            "path": str(split_report_path), "sha256": sha256_file(split_report_path),
            "counts": raw.get("counts"), "seed": raw.get("seed"), "val_ratio": raw.get("val_ratio"),
            "leakage_ok": (raw.get("leakage_audit") or {}).get("ok"),
            "writers_per_split": {k: len(v) for k, v in (raw.get("writers") or {}).items()},
        }
    onnx_info = None
    if onnx_path and onnx_path.is_file():
        onnx_info = {"path": str(onnx_path), "sha256": sha256_file(onnx_path),
                     "size_bytes": onnx_path.stat().st_size}
    evaluation = None
    if eval_path and eval_path.is_file():
        evaluation = {"path": str(eval_path), "sha256": sha256_file(eval_path),
                      "results": json.loads(eval_path.read_text(encoding="utf-8"))}
    license_review = {"status": license_status, "release_allowed": bool(release_allowed)}
    if license_path and license_path.is_file():
        licenses = yaml.safe_load(license_path.read_text(encoding="utf-8")).get("licenses", {})
        used = sorted({d.get("license_id") for d in dataset.get("dataset_ids", []) if d.get("license_id")})
        license_review["datasets"] = {
            lid: {
                "name": (licenses.get(lid) or {}).get("name"),
                "academic_research_allowed": (licenses.get(lid) or {}).get("academic_research_allowed"),
                "commercial_allowed": (licenses.get(lid) or {}).get("commercial_allowed"),
                "model_weights_public_release": (licenses.get(lid) or {}).get("model_weights_public_release"),
                "source_url": (licenses.get(lid) or {}).get("source_url"),
            }
            for lid in used
        }
    return {
        "schema_version": 1,
        "generated_at": datetime.now(timezone.utc).replace(microsecond=0).isoformat(),
        "model_id": model_id,
        "model_version": model_version,
        "git_commit": git_commit(repo),
        "architecture": summary.get("arch", config.get("arch", "crnn")),
        "parameters": summary.get("parameters"),
        "trainable_parameters": summary.get("trainable_parameters"),
        "num_classes": summary.get("num_classes"),
        "checkpoint": {"path": str(checkpoint), "sha256": sha256_file(checkpoint),
                       "size_bytes": checkpoint.stat().st_size},
        "onnx": onnx_info,
        "charset": charset,
        "dataset": dataset,
        "split_report": split_report,
        "training_config": config,
        "training_summary": {
            "epochs_run": summary.get("epochs_run"),
            "best": summary.get("best"),
            "final": summary.get("final"),
            "elapsed_s": summary.get("elapsed_s"),
            "device": summary.get("device"),
            "train_samples": summary.get("train_samples"),
        },
        "evaluation": evaluation,
        "license_review": license_review,
        "inference_environment": {
            "python": platform.python_version(),
            "platform": platform.platform(),
            "note": "CPU training/inference on Linux cloud (no GPU); ONNX Runtime CPU",
        },
        "status": {
            "experimental": True,
            "artifact_verified": False,
            "runtime_verified": False,
            "benchmark_verified": False,
            "deployment_ready": False,
            "production": False,
        },
    }


def render_card(p: dict) -> str:
    lines = [
        f"# 模型卡（MODEL_CARD）: {p['model_id']} v{p['model_version']}",
        "",
        f"生成时间：{p['generated_at']} · Git commit `{p['git_commit']}` · **仅研究/实验状态**",
        "",
        "## 基本信息",
        "",
        "| 项 | 值 |",
        "| --- | --- |",
        f"| 架构 | `{p['architecture']}`（代码 `training/models/`） |",
        f"| 参数量 | {p['parameters']:,} |",
        f"| 输出类别数 | {p['num_classes']} |",
        f"| 字符表 | {p['charset']['name'] if p['charset'] else 'n/a'} v{p['charset']['version'] if p['charset'] else 'n/a'}"
        f"（{p['charset']['char_count'] if p['charset'] else 'n/a'} 字符，SHA-256 {p['charset']['sha256'][:16] if p['charset'] else ''}…） |",
        f"| Checkpoint SHA-256 | `{p['checkpoint']['sha256']}`（{p['checkpoint']['size_bytes']} B） |",
        f"| ONNX | {('`' + p['onnx']['sha256'] + '` (' + str(p['onnx']['size_bytes']) + ' B)') if p['onnx'] else '尚未导出'} |",
        f"| 训练数据 | {', '.join(d['dataset_id'] + '@' + str(d['dataset_version']) for d in p['dataset'].get('dataset_ids', [])) or 'n/a'} |",
        f"| 划分 | {p['split_report']['counts'] if p['split_report'] else 'n/a'}；泄漏审计 ok={p['split_report']['leakage_ok'] if p['split_report'] else 'n/a'} |",
        f"| 许可审查 | `{p['license_review']['status']}`；允许公开发布权重：{'是' if p['license_review']['release_allowed'] else '否'} |",
    ]
    for lid, info in (p["license_review"].get("datasets") or {}).items():
        lines.append(f"| 数据集许可 | {lid}: model_weights_public_release={info.get('model_weights_public_release')}, "
                     f"commercial_allowed={info.get('commercial_allowed')} |")
    lines += [
        "",
        "## 训练配置摘要",
        "",
        "```json",
        json.dumps({k: v for k, v in p["training_config"].items()
                    if k in ("arch", "epochs", "samples_per_epoch", "batch_size", "lr",
                             "weight_decay", "lr_schedule", "seed", "line_max_width",
                             "unified_manifest")}, ensure_ascii=False, indent=1),
        "```",
        "",
        f"训练运行：epochs_run={p['training_summary']['epochs_run']}，耗时 {p['training_summary']['elapsed_s']} s，"
        f"设备 {p['training_summary']['device']}。",
        "",
        "## 评估结果",
        "",
    ]
    evaluation = p.get("evaluation")
    if evaluation and isinstance(evaluation.get("results"), dict):
        lines += ["| split | samples | CER | line exact |", "| --- | ---: | ---: | ---: |"]
        for split, metrics in (evaluation["results"].get("splits") or {}).items():
            lines.append(f"| {split} | {metrics.get('samples')} | {metrics.get('cer')} | {metrics.get('line_exact_match')} |")
    else:
        lines.append("尚无评估结果。")
    lines += [
        "",
        "## 状态与限制",
        "",
        "- 状态：experimental；未通过 `benchmark_verified`/`deployment_ready`（见 `docs/models/MODEL_GATE_REPORT.md`）。",
        "- 数据许可：CASIA-HWDB 仅学术研究使用，权重公开发布未获授权 → **不得公开发布该权重**，仅本地研究评估。",
        "- 训练环境：Linux 云端 CPU，无 GPU；未做量化与真机部署验证。",
        "- 训练集/测试集按书写者隔离；官方 test 集未参与训练或模型选择。",
        "",
    ]
    return "\n".join(lines)


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Build model provenance JSON and model card")
    parser.add_argument("--model-id", required=True)
    parser.add_argument("--model-version", default="0.1.0")
    parser.add_argument("--repo", default=str(Path(__file__).resolve().parent.parent))
    parser.add_argument("--checkpoint", required=True)
    parser.add_argument("--summary", required=True)
    parser.add_argument("--charset", default="")
    parser.add_argument("--split-report", default="")
    parser.add_argument("--onnx", default="")
    parser.add_argument("--eval", default="")
    parser.add_argument("--licenses", default=str(Path(__file__).resolve().parent.parent / "datasets" / "registry" / "licenses.yaml"))
    parser.add_argument("--license-status", default="weights_not_cleared")
    parser.add_argument("--release-allowed", action="store_true")
    parser.add_argument("--out-json", default="docs/models/MODEL_PROVENANCE.json")
    parser.add_argument("--out-md", default="docs/models/MODEL_CARD.md")
    args = parser.parse_args(argv)
    p = build_provenance(
        model_id=args.model_id, model_version=args.model_version, repo=Path(args.repo),
        checkpoint=Path(args.checkpoint), summary_path=Path(args.summary),
        charset_path=Path(args.charset) if args.charset else None,
        split_report_path=Path(args.split_report) if args.split_report else None,
        onnx_path=Path(args.onnx) if args.onnx else None,
        eval_path=Path(args.eval) if args.eval else None,
        license_path=Path(args.licenses), license_status=args.license_status,
        release_allowed=args.release_allowed,
    )
    Path(args.out_json).write_text(json.dumps(p, ensure_ascii=False, indent=1) + "\n", encoding="utf-8")
    Path(args.out_md).write_text(render_card(p) + "\n", encoding="utf-8")
    print(f"wrote {args.out_json} and {args.out_md}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
