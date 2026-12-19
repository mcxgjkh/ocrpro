#!/usr/bin/env python3
"""Classify recognition errors against a reference (plan 12.2 / P7 error analysis).

Produces per-language edit statistics (substitution / insertion / deletion), the most
frequent confused character pairs and a fragmentation indicator, so model iteration can
target the dominant failure mode instead of guessing. Reference status is always
reported; non-verified references must not be quoted as accuracy.
"""

from __future__ import annotations

import argparse
import json
import sys
import unicodedata
from collections import Counter
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from evaluate_language import filter_script, script_of  # noqa: E402


def normalize(text: str) -> str:
    return "".join(ch for ch in unicodedata.normalize("NFKC", text or "") if not ch.isspace())


def align(ref: str, hyp: str):
    """Levenshtein alignment returning (substitutions, insertions, deletions, pairs)."""
    n, m = len(ref), len(hyp)
    dp = [[0] * (m + 1) for _ in range(n + 1)]
    for i in range(n + 1):
        dp[i][0] = i
    for j in range(m + 1):
        dp[0][j] = j
    for i in range(1, n + 1):
        for j in range(1, m + 1):
            dp[i][j] = min(dp[i - 1][j] + 1, dp[i][j - 1] + 1,
                           dp[i - 1][j - 1] + (ref[i - 1] != hyp[j - 1]))
    subs = ins = dels = 0
    pairs: list[tuple[str, str]] = []
    i, j = n, m
    while i > 0 or j > 0:
        if i > 0 and j > 0 and dp[i][j] == dp[i - 1][j - 1] + (ref[i - 1] != hyp[j - 1]):
            if ref[i - 1] != hyp[j - 1]:
                subs += 1
                pairs.append((ref[i - 1], hyp[j - 1]))
            i -= 1
            j -= 1
        elif i > 0 and dp[i][j] == dp[i - 1][j] + 1:
            dels += 1
            i -= 1
        else:
            ins += 1
            j -= 1
    return subs, ins, dels, pairs


def analyze(odm_path: Path, ref_dir: Path) -> dict:
    doc = json.loads(odm_path.read_text(encoding="utf-8"))
    references = {}
    for path in sorted(ref_dir.glob("page-*.json")):
        data = json.loads(path.read_text(encoding="utf-8"))
        page = int(data.get("page", path.stem.split("-")[-1]))
        references[page] = data
    totals = Counter()
    confusions: Counter[tuple[str, str]] = Counter()
    per_language = {lang: Counter() for lang in ("zh", "en", "other", "all")}
    fragmentation = {"pages": 0, "nodes": 0, "ref_lines": 0}
    statuses: set[str] = set()
    for page_index, page in enumerate(doc.get("pages", [])):
        ref_page = references.get(page_index + 1)
        if ref_page is None:
            continue
        statuses.add(str(ref_page.get("reference_status", "")))
        ref_lines = ref_page.get("reference_lines") or (ref_page.get("reference_text") or "").splitlines()
        ref_lines = [line for line in ref_lines if line.strip()]
        nodes = page.get("ocr_results", page.get("nodes", []))
        ordered = sorted(nodes, key=lambda n: (n["bbox"]["y"] + n["bbox"]["h"] / 2, n["bbox"]["x"]))
        hyp_text = "".join((n.get("text") or n.get("original_text") or "") for n in ordered)
        ref_text = "".join(ref_lines)
        fragmentation["pages"] += 1
        fragmentation["nodes"] += len(ordered)
        fragmentation["ref_lines"] += len(ref_lines)
        for lang, counter in per_language.items():
            r = filter_script(ref_text, lang)
            h = filter_script(hyp_text, lang)
            if not r:
                continue
            subs, ins, dels, pairs = align(r, h)
            counter["ref_chars"] += len(r)
            counter["substitutions"] += subs
            counter["insertions"] += ins
            counter["deletions"] += dels
            if lang == "all":
                confusions.update(pairs)
        totals["pages"] += 1
    groups = {}
    for lang, counter in per_language.items():
        if not counter["ref_chars"]:
            continue
        ref_chars = counter["ref_chars"]
        groups[lang] = {
            "ref_chars": ref_chars,
            "substitutions": counter["substitutions"],
            "insertions": counter["insertions"],
            "deletions": counter["deletions"],
            "cer": round((counter["substitutions"] + counter["insertions"] + counter["deletions"])
                         / ref_chars, 4),
        }
    verified = bool(statuses) and all(s.startswith("verified") for s in statuses)
    return {
        "reference_status": sorted(statuses),
        "verified_reference": verified,
        "groups": groups,
        "top_confusions": [{"ref": a, "hyp": b, "count": c}
                           for (a, b), c in confusions.most_common(20)],
        "fragmentation": {
            **fragmentation,
            "nodes_per_reference_line": round(fragmentation["nodes"] / fragmentation["ref_lines"], 2)
            if fragmentation["ref_lines"] else None,
        },
    }


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--odm", required=True)
    parser.add_argument("--reference-dir", required=True)
    parser.add_argument("--out", default="")
    args = parser.parse_args(argv)
    report = analyze(Path(args.odm), Path(args.reference_dir))
    text = json.dumps(report, ensure_ascii=False, indent=2)
    if args.out:
        Path(args.out).parent.mkdir(parents=True, exist_ok=True)
        Path(args.out).write_text(text + "\n", encoding="utf-8")
    print(text)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
