#!/usr/bin/env python3
"""Formula recognition evaluation (stage 4 §6.3) on annotated formula samples.

Input JSONL rows (one per formula region): {sample_id, reference_latex, predicted_latex}
(optional: style, source). Metrics: normalized CER, exact match, empty prediction
rate, and a lightweight LaTeX structural parse check (balanced braces and
begin/end environments). Real accuracy requires verified formula annotations;
unannotated model outputs must not be used as references.
"""

from __future__ import annotations

import argparse
import json
import re
import sys
import unicodedata
from pathlib import Path


def normalize(latex: str | None) -> str:
    text = unicodedata.normalize("NFKC", latex or "")
    return re.sub(r"\s+", "", text)


def edit_distance(a: str, b: str) -> int:
    if len(a) < len(b):
        a, b = b, a
    prev = list(range(len(b) + 1))
    for i, ca in enumerate(a, 1):
        cur = [i]
        for j, cb in enumerate(b, 1):
            cur.append(min(prev[j] + 1, cur[j - 1] + 1, prev[j - 1] + (ca != cb)))
        prev = cur
    return prev[-1]


def latex_parse_ok(latex: str) -> bool:
    if not latex or not latex.strip():
        return False
    depth = 0
    for ch in latex:
        if ch == "{":
            depth += 1
        elif ch == "}":
            depth -= 1
            if depth < 0:
                return False
    if depth != 0:
        return False
    envs: list[str] = []
    for token in re.findall(r"\\(begin|end)\{([^}]*)\}", latex):
        kind, name = token
        if kind == "begin":
            envs.append(name)
        else:
            if not envs or envs.pop() != name:
                return False
    return not envs


def evaluate_rows(rows: list[dict]) -> dict:
    total_chars = total_edits = exact = parse_ok = empty_pred = 0
    for row in rows:
        ref = normalize(row.get("reference_latex"))
        pred = normalize(row.get("predicted_latex"))
        total_chars += len(ref)
        total_edits += edit_distance(ref, pred)
        if pred == ref and ref:
            exact += 1
        if not pred:
            empty_pred += 1
        if ref and latex_parse_ok(str(row.get("predicted_latex") or "")):
            parse_ok += 1
    samples = len(rows)
    return {
        "samples": samples,
        "ref_chars": total_chars,
        "cer": round(total_edits / total_chars, 4) if total_chars else None,
        "exact_match": round(exact / samples, 4) if samples else None,
        "empty_prediction_rate": round(empty_pred / samples, 4) if samples else None,
        "latex_parse_success_rate": round(parse_ok / samples, 4) if samples else None,
    }


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Formula CER / exact / LaTeX parse evaluation")
    parser.add_argument("--jsonl", required=True)
    parser.add_argument("--out", default="")
    args = parser.parse_args(argv)
    rows = [json.loads(line) for line in Path(args.jsonl).read_text(encoding="utf-8").splitlines()
            if line.strip()]
    report = evaluate_rows(rows)
    text = json.dumps(report, ensure_ascii=False, indent=1)
    if args.out:
        Path(args.out).write_text(text + "\n", encoding="utf-8")
    print(text)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
