#!/usr/bin/env python3
"""Fit Platt confidence calibration from OCR results against verified references.

Mirrors the C++ `Calibrator::fit` optimiser (logistic regression on logit(raw),
gradient descent with light L2 shrinkage toward identity) so the produced JSON can be
loaded directly by `Calibrator::from_json`.

IMPORTANT: only samples whose reference has `reference_status` starting with
`verified` are accepted (e.g. `verified_synthetic` for rendered test pages). Real
handwritten samples need human-verified labels first. Provisional labels are
rejected so the tool cannot silently calibrate on model consensus.
"""

from __future__ import annotations

import argparse
import json
import math
import unicodedata
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
DEFAULT_REFS = ROOT / "testdata" / "references"

# Mirrors engine/confidence/calibration.hpp Thresholds defaults.
THRESHOLDS = {"high": 0.90, "medium": 0.75, "low": 0.55}


def normalize(text: str) -> str:
    text = unicodedata.normalize("NFKC", text or "")
    return "".join(ch for ch in text if not ch.isspace())


def sigmoid(z: float) -> float:
    if z >= 0:
        return 1.0 / (1.0 + math.exp(-z))
    e = math.exp(z)
    return e / (1.0 + e)


def clamp_prob(p: float) -> float:
    return min(1.0 - 1e-6, max(1e-6, p))


def logit(p: float) -> float:
    p = clamp_prob(p)
    return math.log(p / (1.0 - p))


def apply_params(raw: float, a: float, b: float) -> float:
    return min(1.0, max(0.0, sigmoid(a * logit(raw) + b)))


def fit_platt(samples: list[tuple[float, bool]], lr: float = 0.2, l2: float = 1e-3,
              iterations: int = 600) -> tuple[float, float]:
    if not samples:
        raise ValueError("cannot fit calibration with zero samples")
    positives = sum(1 for _, ok in samples if ok)
    base_rate = (positives + 0.5) / (len(samples) + 1.0)
    a = 1.0
    b = math.log(base_rate / (1.0 - base_rate))
    for _ in range(iterations):
        grad_a = grad_b = 0.0
        for raw, ok in samples:
            z = logit(raw)
            pred = sigmoid(a * z + b)
            err = pred - (1.0 if ok else 0.0)
            grad_a += err * z
            grad_b += err
        n = len(samples)
        grad_a = grad_a / n + l2 * (a - 1.0)
        grad_b = grad_b / n
        a -= lr * grad_a
        b -= lr * grad_b
    return min(8.0, max(0.05, a)), min(12.0, max(-12.0, b))


def ece(samples: list[tuple[float, bool]], a: float, b: float, bins: int = 10) -> float:
    if not samples:
        return 0.0
    buckets = [[0.0, 0.0, 0] for _ in range(bins)]  # conf_sum, correct_sum, count
    for raw, ok in samples:
        p = apply_params(raw, a, b)
        idx = min(bins - 1, int(p * bins))
        buckets[idx][0] += p
        buckets[idx][1] += 1.0 if ok else 0.0
        buckets[idx][2] += 1
    total = len(samples)
    err = 0.0
    for conf_sum, ok_sum, count in buckets:
        if count == 0:
            continue
        err += count / total * abs(conf_sum / count - ok_sum / count)
    return err


def brier(samples: list[tuple[float, bool]], a: float = 1.0, b: float = 0.0) -> float:
    if not samples:
        return 0.0
    return sum((apply_params(raw, a, b) - (1.0 if ok else 0.0)) ** 2 for raw, ok in samples) / len(samples)


def review_metrics(samples: list[tuple[float, bool]], a: float, b: float,
                   threshold: float = 0.75) -> dict:
    """Yellow-review precision/recall: flagged when calibrated < threshold."""
    tp = fp = fn = tn = 0
    for raw, ok in samples:
        flagged = apply_params(raw, a, b) < threshold
        if flagged and not ok:
            tp += 1
        elif flagged and ok:
            fp += 1
        elif not flagged and not ok:
            fn += 1
        else:
            tn += 1
    precision = tp / (tp + fp) if (tp + fp) else None
    recall = tp / (tp + fn) if (tp + fn) else None
    return {"flagged": tp + fp, "total": len(samples), "errors_flagged": tp, "errors_total": tp + fn,
            "precision": round(precision, 4) if precision is not None else None,
            "recall": round(recall, 4) if recall is not None else None}


def load_samples(odm: dict, references_dir: Path) -> list[dict]:
    """Match ODM pages to verified references and label each node correct/incorrect."""
    samples: list[dict] = []
    for page in odm.get("pages", []):
        stem = Path(page.get("original_image", "")).stem
        ref_path = Path(references_dir) / f"{stem}.json"
        if not ref_path.is_file():
            continue
        ref = json.loads(ref_path.read_text(encoding="utf-8"))
        status = str(ref.get("reference_status", ""))
        if not status.startswith("verified"):
            continue
        page_text = normalize(ref.get("reference_text") or "\n".join(ref.get("reference_lines", [])))
        for node in page.get("ocr_results", []):
            text = normalize(node.get("text", ""))
            correct = bool(text) and text in page_text
            samples.append({
                "sample": stem, "kind": node.get("kind", "other"),
                "raw": float(node.get("confidence", 0.0)), "correct": correct,
                "text": text, "reference_status": status,
            })
    return samples


def build_calibration(samples: list[dict], calibrator_id: str, model_id: str,
                      min_kind_samples: int = 6) -> dict:
    if not samples:
        raise ValueError("no verified samples found")
    def as_pairs(rows):
        return [(r["raw"], r["correct"]) for r in rows]

    params = []
    all_pairs = as_pairs(samples)
    a, b = fit_platt(all_pairs)
    params.append({"model_id": model_id, "kind": "*", "a": round(a, 6), "b": round(b, 6),
                   "sample_count": len(all_pairs),
                   "ece_before": round(ece(all_pairs, 1.0, 0.0), 6),
                   "ece_after": round(ece(all_pairs, a, b), 6)})
    kinds = sorted({r["kind"] for r in samples})
    for kind in kinds:
        rows = [r for r in samples if r["kind"] == kind]
        if len(rows) < min_kind_samples:
            continue
        pairs = as_pairs(rows)
        ka, kb = fit_platt(pairs)
        params.append({"model_id": model_id, "kind": kind, "a": round(ka, 6), "b": round(kb, 6),
                       "sample_count": len(pairs),
                       "ece_before": round(ece(pairs, 1.0, 0.0), 6),
                       "ece_after": round(ece(pairs, ka, kb), 6)})
    return {"id": calibrator_id, "params": params}


def summarize(samples: list[dict], calibration: dict) -> dict:
    def find(kind):
        for p in calibration["params"]:
            if p["kind"] == kind:
                return p
        return calibration["params"][0]

    report = {"samples": len(samples), "accuracy": round(
        sum(1 for s in samples if s["correct"]) / len(samples), 4), "groups": {}}
    groups = {"*": samples}
    for kind in sorted({s["kind"] for s in samples}):
        groups[kind] = [s for s in samples if s["kind"] == kind]
    for name, rows in groups.items():
        pairs = [(r["raw"], r["correct"]) for r in rows]
        p = find(name)
        report["groups"][name] = {
            "n": len(pairs),
            "ece_before": round(ece(pairs, 1.0, 0.0), 4),
            "ece_after_global": round(ece(pairs, calibration["params"][0]["a"],
                                          calibration["params"][0]["b"]), 4),
            "brier_before": round(brier(pairs), 4),
            "brier_after": round(brier(pairs, p["a"], p["b"]), 4),
            "review_before": review_metrics(pairs, 1.0, 0.0),
            "review_after": review_metrics(pairs, p["a"], p["b"]),
        }
    return report


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--odm", required=True)
    parser.add_argument("--references", default=str(DEFAULT_REFS))
    parser.add_argument("--model-id", default="ppocrv6-small-onnx")
    parser.add_argument("--calibrator-id", default="ppocrv6-small-synthetic-platt")
    parser.add_argument("--out", required=True)
    parser.add_argument("--report", default="")
    parser.add_argument("--min-kind-samples", type=int, default=6)
    args = parser.parse_args(argv)
    odm = json.loads(Path(args.odm).read_text(encoding="utf-8"))
    samples = load_samples(odm, Path(args.references))
    calibration = build_calibration(samples, args.calibrator_id, args.model_id,
                                    args.min_kind_samples)
    Path(args.out).parent.mkdir(parents=True, exist_ok=True)
    Path(args.out).write_text(json.dumps(calibration, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    report = summarize(samples, calibration)
    report["dataset"] = "verified_synthetic only; not real handwriting"
    if args.report:
        Path(args.report).parent.mkdir(parents=True, exist_ok=True)
        Path(args.report).write_text(json.dumps(report, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(report, ensure_ascii=False, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
