#!/usr/bin/env python3
"""Provisional (AI-generated) reference labels and human-review workflow.

The user's handwritten samples have no verified transcription. This tool:

1. `build`: aligns text lines from several OCR models by geometry and builds a
   *provisional* reference by cross-model consensus. Every line is tagged
   `provisional_consensus` or `provisional_disputed`; nothing is `verified*`.
2. `export-review`: writes a CSV worksheet so a human can accept/correct lines.
3. `apply-review`: turns reviewed rows into `reference_status=verified_human`.
4. `evaluate`: computes CER/WER/line-match for each model against a reference and
   records `verified: true|false` so provisional numbers can never be mistaken
   for real accuracy.

Note texts stay in local files under `testdata/real/` (gitignored) and are never
printed by this tool; only aggregate metrics are printed.
"""

from __future__ import annotations

import argparse
import csv
import json
import sys
import unicodedata
from pathlib import Path

VERIFIED_PREFIX = "verified"


def normalize_text(text: str) -> str:
    text = unicodedata.normalize("NFKC", text or "")
    return "".join(ch for ch in text if not ch.isspace())


def levenshtein(a: str, b: str) -> int:
    if len(a) < len(b):
        a, b = b, a
    prev = list(range(len(b) + 1))
    for i, ca in enumerate(a, 1):
        cur = [i]
        for j, cb in enumerate(b, 1):
            cur.append(min(prev[j] + 1, cur[j - 1] + 1, prev[j - 1] + (ca != cb)))
        prev = cur
    return prev[-1]


def similarity(a: str, b: str) -> float:
    na, nb = normalize_text(a), normalize_text(b)
    if not na and not nb:
        return 1.0
    denom = max(len(na), len(nb))
    return 1.0 - levenshtein(na, nb) / denom if denom else 1.0


def iou(a: dict, b: dict) -> float:
    ax2, ay2 = a["x"] + a["w"], a["y"] + a["h"]
    bx2, by2 = b["x"] + b["w"], b["y"] + b["h"]
    ix = max(0.0, min(ax2, bx2) - max(a["x"], b["x"]))
    iy = max(0.0, min(ay2, by2) - max(a["y"], b["y"]))
    inter = ix * iy
    if inter <= 0:
        return 0.0
    union = a["w"] * a["h"] + b["w"] * b["h"] - inter
    return inter / union if union > 0 else 0.0


def _bbox_of(bbox: dict) -> dict:
    return {"x": float(bbox.get("x", 0)), "y": float(bbox.get("y", 0)),
            "w": float(bbox.get("w", 0)), "h": float(bbox.get("h", 0))}


def load_odm_lines(odm_path: str | Path) -> list[list[dict]]:
    """Load per-page lines ({text, bbox, confidence}) from an ODM JSON file."""
    doc = json.loads(Path(odm_path).read_text(encoding="utf-8"))
    pages: list[list[dict]] = []
    for page in doc.get("pages", []):
        lines = []
        for node in page.get("ocr_results", page.get("nodes", [])):
            text = node.get("text") or node.get("original_text") or ""
            lines.append({"text": text, "bbox": _bbox_of(node.get("bbox", {})),
                          "confidence": float(node.get("confidence", 0.0))})
        pages.append(lines)
    return pages


def line_overlap_score(a: dict, b: dict) -> float:
    """Tolerance-based line overlap: models often cut line boundaries differently."""
    ax2, ay2 = a["x"] + a["w"], a["y"] + a["h"]
    bx2, by2 = b["x"] + b["w"], b["y"] + b["h"]
    y_ov = max(0.0, min(ay2, by2) - max(a["y"], b["y"]))
    x_ov = max(0.0, min(ax2, bx2) - max(a["x"], b["x"]))
    min_h, min_w = min(a["h"], b["h"]), min(a["w"], b["w"])
    max_w = max(a["w"], b["w"])
    if min_h <= 0 or min_w <= 0 or max_w <= 0:
        return 0.0
    if y_ov < 0.5 * min_h or x_ov < 0.25 * min_w:
        return 0.0
    return (y_ov / min_h) * (x_ov / max_w)


def cluster_page(model_pages: list[list[dict]], models: list[str], overlap_threshold: float = 0.3) -> list[dict]:
    """Group lines of one page across models by tolerant geometric overlap."""
    clusters: list[dict] = []
    for model, lines in zip(models, model_pages):
        for line in sorted(lines, key=lambda l: (-l["bbox"]["y"], l["bbox"]["x"])):
            best, best_score = None, overlap_threshold
            for c in clusters:
                if model in c["by_model"]:
                    continue
                score = line_overlap_score(line["bbox"], c["bbox"])
                if score > best_score:
                    best, best_score = c, score
            if best is None:
                clusters.append({"bbox": dict(line["bbox"]), "by_model": {model: line}})
            else:
                best["by_model"][model] = line
    clusters.sort(key=lambda c: (round(c["bbox"]["y"] / max(1.0, c["bbox"]["h"])), c["bbox"]["x"]))
    return clusters


def consensus_for_cluster(cluster: dict, models: list[str], agree_threshold: float = 0.5) -> dict:
    by_model = cluster["by_model"]
    present = [m for m in models if m in by_model]
    candidates = [by_model[m]["text"] for m in present]
    best_idx = 0
    best_score = -1.0
    for i, text in enumerate(candidates):
        score = sum(similarity(text, other) for other in candidates)
        if score > best_score:
            best_idx, best_score = i, score
    consensus = candidates[best_idx] if candidates else ""
    agree = sum(1 for t in candidates if similarity(consensus, t) >= agree_threshold)
    agreement = agree / len(models) if models else 0.0
    return {"text": consensus, "bbox": cluster["bbox"], "agreement": round(agreement, 4),
            "agree_models": agree, "total_models": len(models)}


def build_provisional_reference(model_pages_by_name: dict[str, list[list[dict]]]) -> dict:
    models = sorted(model_pages_by_name)
    if not models:
        raise ValueError("no model outputs supplied")
    page_count = len(next(iter(model_pages_by_name.values())))
    pages = []
    for page_index in range(page_count):
        clusters = cluster_page([model_pages_by_name[m][page_index] for m in models], models)
        lines = []
        for i, cluster in enumerate(clusters, 1):
            info = consensus_for_cluster(cluster, models)
            status = "provisional_consensus" if info["agreement"] >= 0.5 else "provisional_disputed"
            lines.append({
                "id": f"p{page_index}_l{i}", "bbox": info["bbox"], "text": info["text"],
                "agreement": info["agreement"], "agree_models": info["agree_models"],
                "total_models": info["total_models"], "reference_status": status,
                "candidates": {m: cluster["by_model"][m]["text"] for m in models if m in cluster["by_model"]},
            })
        pages.append({"page_index": page_index, "lines": lines})
    return {"schema": "ocrpro.provisional_reference/1", "verified": False,
            "models": models, "pages": pages}


def export_review_csv(reference: dict, out_csv: str | Path) -> int:
    path = Path(out_csv)
    path.parent.mkdir(parents=True, exist_ok=True)
    count = 0
    with open(path, "w", encoding="utf-8-sig", newline="") as fh:
        writer = csv.writer(fh)
        writer.writerow(["page", "line_id", "reference_status", "agreement", "text",
                         "accept_1_or_0", "corrected_text", "reviewer", "notes"])
        for page in reference.get("pages", []):
            for line in page.get("lines", []):
                writer.writerow([page["page_index"], line["id"], line.get("reference_status", ""),
                                 line.get("agreement", ""), line.get("text", ""), "", "", "", ""])
                count += 1
    return count


def apply_review_csv(reference: dict, review_csv: str | Path) -> dict:
    """Apply human review decisions; reviewed lines become verified_human."""
    decisions: dict[tuple[int, str], dict] = {}
    with open(review_csv, encoding="utf-8-sig", newline="") as fh:
        for row in csv.DictReader(fh):
            decisions[(int(row["page"]), row["line_id"])] = row
    out = json.loads(json.dumps(reference))
    verified = 0
    for page in out.get("pages", []):
        for line in page.get("lines", []):
            row = decisions.get((int(page["page_index"]), line["id"]))
            if not row:
                continue
            accept = str(row.get("accept_1_or_0", "")).strip().lower()
            corrected = (row.get("corrected_text") or "").strip()
            if corrected:
                line["text"] = corrected
                line["reference_status"] = "verified_human"
                line["verified_by"] = row.get("reviewer") or "human"
                verified += 1
            elif accept in ("1", "y", "yes", "true", "ok"):
                line["reference_status"] = "verified_human"
                line["verified_by"] = row.get("reviewer") or "human"
                verified += 1
            elif accept in ("0", "n", "no", "false"):
                line["reference_status"] = "rejected_by_human"
    out["verified"] = verified > 0
    out["verified_lines"] = verified
    out["total_lines"] = sum(len(p.get("lines", [])) for p in out.get("pages", []))
    return out


def _is_verified(line: dict) -> bool:
    return str(line.get("reference_status", "")).startswith(VERIFIED_PREFIX)


def _reading_order(lines: list[dict]) -> list[dict]:
    return sorted(lines, key=lambda l: (l["bbox"]["y"] + l["bbox"]["h"] / 2, l["bbox"]["x"]))


def _join_texts(lines: list[dict]) -> tuple[str, list[str]]:
    texts = [l.get("text", "") for l in lines]
    joined = "".join(texts)
    words = []
    for t in texts:
        words.extend((t or "").split())
    return joined, words


def evaluate_model(model_pages: list[list[dict]], reference: dict) -> dict:
    """Page-level CER/WER/line-match of model output against a reference.

    Pages are compared as reading-order text (characters without whitespace for CER,
    whitespace tokens for WER), so differing box boundaries do not skew accuracy.
    """
    ref_pages = reference.get("pages", [])
    total_chars = total_edits = total_ref_words = total_word_edits = 0
    matched_lines = ref_line_count = 0
    verified_only = True
    provisional_lines = verified_lines = 0
    for page_idx, ref_page in enumerate(ref_pages):
        lines = [l for l in ref_page.get("lines", []) if l.get("reference_status") != "rejected_by_human"]
        for line in lines:
            if _is_verified(line):
                verified_lines += 1
            else:
                verified_only = False
                provisional_lines += 1
        model_lines = model_pages[page_idx] if page_idx < len(model_pages) else []
        ref_joined, ref_words = _join_texts(_reading_order(lines))
        hyp_joined, hyp_words = _join_texts(_reading_order(model_lines))
        ref_norm, hyp_norm = normalize_text(ref_joined), normalize_text(hyp_joined)
        total_chars += len(ref_norm)
        total_edits += levenshtein(ref_norm, hyp_norm)
        total_ref_words += len(ref_words)
        total_word_edits += levenshtein(ref_words, hyp_words)
        for line in lines:
            ref_line_count += 1
            ref_norm_line = normalize_text(line["text"])
            best_score = 0.3
            best_text = None
            for mline in model_lines:
                score = line_overlap_score(mline["bbox"], line["bbox"])
                if score >= best_score:
                    best_score, best_text = score, normalize_text(mline["text"])
            if best_text is not None and best_text == ref_norm_line:
                matched_lines += 1
    any_verified = verified_lines > 0
    cer = total_edits / total_chars if total_chars else None
    wer = total_word_edits / total_ref_words if total_ref_words else None
    return {
        "verified_reference": bool(verified_only and any_verified),
        "reference_verified_flag": bool(reference.get("verified", False)),
        "reference_lines": ref_line_count,
        "verified_lines": verified_lines,
        "provisional_lines": provisional_lines,
        "cer": round(cer, 4) if cer is not None else None,
        "wer": round(wer, 4) if wer is not None else None,
        "line_exact_match": round(matched_lines / ref_line_count, 4) if ref_line_count else None,
        "total_chars": total_chars,
    }


def _parse_inputs(specs: list[str]) -> dict[str, list[list[dict]]]:
    result = {}
    for spec in specs:
        name, _, path = spec.partition("=")
        if not path:
            raise ValueError(f"expected name=path, got {spec!r}")
        result[name] = load_odm_lines(path)
    return result


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser()
    sub = parser.add_subparsers(dest="cmd", required=True)
    p_build = sub.add_parser("build")
    p_build.add_argument("--inputs", nargs="+", required=True, help="name=odm.json")
    p_build.add_argument("--out", required=True)
    p_rev = sub.add_parser("export-review")
    p_rev.add_argument("--ref", required=True)
    p_rev.add_argument("--out", required=True)
    p_apply = sub.add_parser("apply-review")
    p_apply.add_argument("--ref", required=True)
    p_apply.add_argument("--review", required=True)
    p_apply.add_argument("--out", required=True)
    p_eval = sub.add_parser("evaluate")
    p_eval.add_argument("--ref", required=True)
    p_eval.add_argument("--model", nargs="+", required=True, help="name=odm.json")
    p_eval.add_argument("--out")
    args = parser.parse_args(argv)
    if args.cmd == "build":
        ref = build_provisional_reference(_parse_inputs(args.inputs))
        Path(args.out).write_text(json.dumps(ref, ensure_ascii=False, indent=1), encoding="utf-8")
        lines = sum(len(p["lines"]) for p in ref["pages"])
        consensus = sum(1 for p in ref["pages"] for l in p["lines"]
                        if l["reference_status"] == "provisional_consensus")
        print(f"provisional reference: {len(ref['pages'])} pages, {lines} lines, "
              f"{consensus} consensus, {lines - consensus} disputed")
    elif args.cmd == "export-review":
        ref = json.loads(Path(args.ref).read_text(encoding="utf-8"))
        n = export_review_csv(ref, args.out)
        print(f"wrote review worksheet with {n} lines to {args.out}")
    elif args.cmd == "apply-review":
        ref = json.loads(Path(args.ref).read_text(encoding="utf-8"))
        out = apply_review_csv(ref, args.review)
        Path(args.out).write_text(json.dumps(out, ensure_ascii=False, indent=1), encoding="utf-8")
        print(f"verified lines: {out['verified_lines']}/{out['total_lines']}")
    elif args.cmd == "evaluate":
        ref = json.loads(Path(args.ref).read_text(encoding="utf-8"))
        report = {"reference_verified": bool(ref.get("verified", False)), "models": {}}
        for spec in args.model:
            name, _, path = spec.partition("=")
            report["models"][name] = evaluate_model(load_odm_lines(path), ref)
        text = json.dumps(report, ensure_ascii=False, indent=2)
        if args.out:
            Path(args.out).write_text(text, encoding="utf-8")
        print(text)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
