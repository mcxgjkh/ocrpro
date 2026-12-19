#!/usr/bin/env python3
"""Evaluate model ODMs against a page-by-page reference directory (local, gitignored).

Reference pages are `page-N.json` files carrying `reference_status` and `reference_text`.
Reports are always tagged with the reference status; `user_provided` or `provisional_*`
results are explicitly NOT verified accuracy statistics.
"""

from __future__ import annotations

import argparse
import json
import re
import unicodedata
from pathlib import Path

LATIN_WORD_RE = re.compile(r"[A-Za-z0-9']+")


def normalize(text: str) -> str:
    text = unicodedata.normalize("NFKC", text or "")
    return "".join(ch for ch in text if not ch.isspace())


def levenshtein(a, b) -> int:
    if len(a) < len(b):
        a, b = b, a
    prev = list(range(len(b) + 1))
    for i, ca in enumerate(a, 1):
        cur = [i]
        for j, cb in enumerate(b, 1):
            cur.append(min(prev[j] + 1, cur[j - 1] + 1, prev[j - 1] + (ca != cb)))
        prev = cur
    return prev[-1]


def load_reference(ref_dir: Path) -> dict[int, dict]:
    pages = {}
    for path in ref_dir.glob("page-*.json"):
        data = json.loads(path.read_text(encoding="utf-8"))
        pages[int(data.get("page", path.stem.split("-")[-1]))] = data
    return pages


def odm_page_text(page: dict) -> str:
    nodes = page.get("ocr_results", page.get("nodes", []))
    ordered = sorted(nodes, key=lambda n: (n["bbox"]["y"] + n["bbox"]["h"] / 2, n["bbox"]["x"]))
    return "\n".join(n.get("text") or n.get("original_text") or "" for n in ordered)


def evaluate_model(odm_path: Path, reference: dict[int, dict]) -> dict:
    doc = json.loads(odm_path.read_text(encoding="utf-8"))
    total_chars = total_edits = total_ref_words = total_word_edits = 0
    pages_report = []
    statuses = set()
    for page_index, page in enumerate(doc.get("pages", [])):
        ref_page = reference.get(page_index + 1)
        if ref_page is None:
            continue
        statuses.add(ref_page.get("reference_status", ""))
        ref_text = normalize(ref_page.get("reference_text", ""))
        hyp_text = normalize(odm_page_text(page))
        edits = levenshtein(ref_text, hyp_text)
        ref_words = LATIN_WORD_RE.findall(ref_page.get("reference_text", "").lower())
        hyp_words = LATIN_WORD_RE.findall(odm_page_text(page).lower())
        word_edits = levenshtein(ref_words, hyp_words)
        total_chars += len(ref_text)
        total_edits += edits
        total_ref_words += len(ref_words)
        total_word_edits += word_edits
        pages_report.append({
            "page": page_index + 1, "ref_chars": len(ref_text), "hyp_chars": len(hyp_text),
            "cer": round(edits / len(ref_text), 4) if ref_text else None,
            "latin_wer": round(word_edits / len(ref_words), 4) if ref_words else None,
        })
    verified = bool(statuses) and all(s.startswith("verified") for s in statuses)
    return {
        "pages": len(pages_report),
        "reference_status": sorted(statuses),
        "verified_reference": verified,
        "cer": round(total_edits / total_chars, 4) if total_chars else None,
        "latin_wer": round(total_word_edits / total_ref_words, 4) if total_ref_words else None,
        "ref_chars": total_chars,
        "per_page": pages_report,
    }


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--reference-dir", required=True)
    parser.add_argument("--model", nargs="+", required=True, help="name=odm.json")
    parser.add_argument("--out", default="")
    args = parser.parse_args(argv)
    reference = load_reference(Path(args.reference_dir))
    report = {"reference": {"pages": len(reference),
                            "statuses": sorted({p.get("reference_status", "") for p in reference.values()})},
              "models": {}}
    for spec in args.model:
        name, _, path = spec.partition("=")
        report["models"][name] = evaluate_model(Path(path), reference)
    text = json.dumps(report, ensure_ascii=False, indent=2)
    if args.out:
        Path(args.out).parent.mkdir(parents=True, exist_ok=True)
        Path(args.out).write_text(text + "\n", encoding="utf-8")
    print(text)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
