"""OCR evaluation metrics (CER / WER / line accuracy / detection recall).

Only references marked as verified are allowed into accuracy aggregates. Provisional or
model-generated labels are reported separately and never treated as ground truth.
"""

from __future__ import annotations

import json
import sys
import unicodedata
from dataclasses import dataclass, field
from typing import Any, Iterable, Sequence

VERIFIED_STATUSES = {"verified", "verified_synthetic"}


def normalize_text(text: str, lowercase: bool = False) -> str:
    text = unicodedata.normalize("NFC", text or "")
    if lowercase:
        text = text.lower()
    return text


def edit_distance(ref: Sequence[Any], hyp: Sequence[Any]) -> int:
    """Levenshtein distance with O(min(n,m)) memory."""
    if len(ref) < len(hyp):
        ref, hyp = hyp, ref
    if not hyp:
        return len(ref)
    previous = list(range(len(hyp) + 1))
    for i, r in enumerate(ref, start=1):
        current = [i]
        for j, h in enumerate(hyp, start=1):
            cost = 0 if r == h else 1
            current.append(min(previous[j] + 1, current[j - 1] + 1, previous[j - 1] + cost))
        previous = current
    return previous[-1]


def cer(reference: str, hypothesis: str, lowercase: bool = False) -> float:
    ref = normalize_text(reference, lowercase)
    hyp = normalize_text(hypothesis, lowercase)
    if not ref:
        return 0.0 if not hyp else 1.0
    return edit_distance(ref, hyp) / len(ref)


def wer(reference: str, hypothesis: str, lowercase: bool = True) -> float:
    ref_words = normalize_text(reference, lowercase).split()
    hyp_words = normalize_text(hypothesis, lowercase).split()
    if not ref_words:
        return 0.0 if not hyp_words else 1.0
    return edit_distance(ref_words, hyp_words) / len(ref_words)


def line_match_rate(reference_lines: Iterable[str], hypothesis_lines: Iterable[str]) -> float:
    ref = [normalize_text(x).strip() for x in reference_lines if normalize_text(x).strip()]
    if not ref:
        return 0.0
    remaining = [normalize_text(x).strip() for x in hypothesis_lines if normalize_text(x).strip()]
    matched = 0
    for line in ref:
        if line in remaining:
            remaining.remove(line)
            matched += 1
    return matched / len(ref)


def _iou(a: dict[str, float], b: dict[str, float]) -> float:
    ax0, ay0 = a["x"], a["y"]
    ax1, ay1 = ax0 + a["w"], ay0 + a["h"]
    bx0, by0 = b["x"], b["y"]
    bx1, by1 = bx0 + b["w"], by0 + b["h"]
    ix0, iy0 = max(ax0, bx0), max(ay0, by0)
    ix1, iy1 = min(ax1, bx1), min(ay1, by1)
    iw, ih = max(0.0, ix1 - ix0), max(0.0, iy1 - iy0)
    inter = iw * ih
    union = a["w"] * a["h"] + b["w"] * b["h"] - inter
    return inter / union if union > 0 else 0.0


def detection_recall(
    reference_boxes: Sequence[dict[str, float]],
    hypothesis_boxes: Sequence[dict[str, float]],
    iou_threshold: float = 0.5,
) -> float:
    if not reference_boxes:
        return 1.0
    used = [False] * len(hypothesis_boxes)
    matched = 0
    for ref in reference_boxes:
        best_idx, best_iou = -1, 0.0
        for i, hyp in enumerate(hypothesis_boxes):
            if used[i]:
                continue
            value = _iou(ref, hyp)
            if value > best_iou:
                best_iou, best_idx = value, i
        if best_idx >= 0 and best_iou >= iou_threshold:
            used[best_idx] = True
            matched += 1
    return matched / len(reference_boxes)


@dataclass
class ScanRecord:
    sample_id: str
    scenario: str
    reference: str
    hypothesis: str
    reference_status: str = "provisional"
    reference_lines: list[str] = field(default_factory=list)
    hypothesis_lines: list[str] = field(default_factory=list)
    ref_boxes: list[dict[str, float]] = field(default_factory=list)
    hyp_boxes: list[dict[str, float]] = field(default_factory=list)


def evaluate(records: Iterable[ScanRecord], lowercase: bool = False) -> dict[str, Any]:
    """Aggregate metrics per scenario using verified references only."""
    per_scenario: dict[str, dict[str, Any]] = {}
    skipped = 0
    accepted = 0
    for rec in records:
        if rec.reference_status not in VERIFIED_STATUSES:
            skipped += 1
            continue
        accepted += 1
        bucket = per_scenario.setdefault(
            rec.scenario,
            {
                "samples": 0,
                "cer_sum": 0.0,
                "wer_sum": 0.0,
                "line_match_sum": 0.0,
                "line_samples": 0,
                "detection_recall_sum": 0.0,
                "detection_samples": 0,
            },
        )
        bucket["samples"] += 1
        bucket["cer_sum"] += cer(rec.reference, rec.hypothesis, lowercase=lowercase)
        bucket["wer_sum"] += wer(rec.reference, rec.hypothesis, lowercase=True)
        if rec.reference_lines:
            bucket["line_match_sum"] += line_match_rate(rec.reference_lines, rec.hypothesis_lines)
            bucket["line_samples"] += 1
        if rec.ref_boxes:
            bucket["detection_recall_sum"] += detection_recall(rec.ref_boxes, rec.hyp_boxes)
            bucket["detection_samples"] += 1

    summary: dict[str, Any] = {"verified_samples": accepted, "skipped_provisional": skipped,
                               "scenarios": {}}
    for scenario, b in sorted(per_scenario.items()):
        summary["scenarios"][scenario] = {
            "samples": b["samples"],
            "cer": b["cer_sum"] / b["samples"],
            "wer": b["wer_sum"] / b["samples"],
            "line_match_rate": (b["line_match_sum"] / b["line_samples"]) if b["line_samples"] else None,
            "detection_recall": (
                b["detection_recall_sum"] / b["detection_samples"]
                if b["detection_samples"]
                else None
            ),
        }
    return summary


def main(argv: Sequence[str]) -> int:
    if len(argv) < 2:
        print("usage: ocr_metrics.py <records.jsonl>", file=sys.stderr)
        return 2
    records = []
    with open(argv[1], "r", encoding="utf-8") as fh:
        for line in fh:
            if not line.strip():
                continue
            data = json.loads(line)
            records.append(ScanRecord(**data))
    report = evaluate(records)
    print(json.dumps(report, ensure_ascii=False, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv))
