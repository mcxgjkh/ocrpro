#!/usr/bin/env python3
"""Per-language evaluation (Chinese / English / mixed) against a page reference.

Reference pages are `page-N.json` files with `reference_status` and `reference_lines`
(or `reference_text`). Every reported number carries the reference status: results
against `user_provided` or `provisional_*` references are NOT verified accuracy.

Language grouping is script based (CJK vs Latin), never translation based: reference
lines and model nodes are grouped independently and compared inside their own group.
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


def script_of(text: str) -> str:
    """zh | en | mixed | other — pure script statistics, no translation."""
    has_cjk = False
    has_latin = False
    for ch in text:
        if "\u4e00" <= ch <= "\u9fff" or "\u3000" <= ch <= "\u303f" or "\uff00" <= ch <= "\uffef":
            has_cjk = True
        elif ch.isascii() and ch.isalpha():
            has_latin = True
    if has_cjk and has_latin:
        return "mixed"
    if has_cjk:
        return "zh"
    if has_latin:
        return "en"
    return "other"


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
    for path in sorted(ref_dir.glob("page-*.json")):
        data = json.loads(path.read_text(encoding="utf-8"))
        page = int(data.get("page", path.stem.split("-")[-1]))
        lines = data.get("reference_lines") or (data.get("reference_text") or "").splitlines()
        data["_lines"] = [line for line in lines if line.strip()]
        pages[page] = data
    return pages


def is_cjk_char(ch: str) -> bool:
    return ("\u4e00" <= ch <= "\u9fff" or "\u3400" <= ch <= "\u4dbf"
            or "\u3000" <= ch <= "\u303f" or "\uff00" <= ch <= "\uffef")


def is_latin_char(ch: str) -> bool:
    return ch.isascii() and (ch.isalpha() or ch.isdigit())


def filter_script(text: str, lang: str) -> str:
    """Keeps only the characters of one script class, order preserved.

    Character-level filtering makes the metric independent of how the engine or the
    reference splits lines, which is the main source of spurious edits.
    """
    norm = normalize(text)
    if lang == "zh":
        return "".join(ch for ch in norm if is_cjk_char(ch))
    if lang == "en":
        return "".join(ch for ch in norm if is_latin_char(ch))
    if lang == "other":
        return "".join(ch for ch in norm if not is_cjk_char(ch) and not is_latin_char(ch))
    return norm


def node_language(node: dict) -> str:
    """Script class of one node; the engine kind tag is only a hint."""
    return script_of(node.get("text") or node.get("original_text") or "")


def evaluate(odm_path: Path, reference: dict[int, dict]) -> dict:
    doc = json.loads(odm_path.read_text(encoding="utf-8"))
    groups = {name: {"ref_chars": 0, "edits": 0, "ref_words": 0, "word_edits": 0}
              for name in ("zh", "en", "other", "all")}
    statuses: set[str] = set()
    pages_used = 0
    for page_index, page in enumerate(doc.get("pages", [])):
        ref_page = reference.get(page_index + 1)
        if ref_page is None:
            continue
        pages_used += 1
        statuses.add(str(ref_page.get("reference_status", "")))
        ref_text = "\n".join(ref_page["_lines"])
        nodes = page.get("ocr_results", page.get("nodes", []))
        ordered = sorted(nodes, key=lambda n: (n["bbox"]["y"] + n["bbox"]["h"] / 2, n["bbox"]["x"]))
        hyp_text = "\n".join((n.get("text") or n.get("original_text") or "") for n in ordered)
        for lang, g in groups.items():
            ref_norm = filter_script(ref_text, lang)
            hyp_norm = filter_script(hyp_text, lang)
            if not ref_norm and not hyp_norm:
                continue
            g["ref_chars"] += len(ref_norm)
            g["edits"] += levenshtein(ref_norm, hyp_norm)
            if lang in ("en", "all"):
                ref_words = LATIN_WORD_RE.findall(ref_text.lower()) if lang == "en" else \
                    LATIN_WORD_RE.findall(ref_text.lower())
                hyp_words = LATIN_WORD_RE.findall(hyp_text.lower())
                g["ref_words"] += len(ref_words)
                g["word_edits"] += levenshtein(ref_words, hyp_words)
    out = {}
    for lang, g in groups.items():
        if g["ref_chars"] == 0:
            continue
        out[lang] = {
            "ref_chars": g["ref_chars"],
            "cer": round(g["edits"] / g["ref_chars"], 4),
            "latin_words": g["ref_words"],
            "latin_wer": round(g["word_edits"] / g["ref_words"], 4) if g["ref_words"] else None,
        }
    verified = bool(statuses) and all(s.startswith("verified") for s in statuses)
    return {
        "pages": pages_used,
        "reference_status": sorted(statuses),
        "verified_reference": verified,
        "groups": out,
    }


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--reference-dir", required=True)
    parser.add_argument("--model", nargs="+", required=True, help="name=odm.json")
    parser.add_argument("--out", default="")
    args = parser.parse_args(argv)
    reference = load_reference(Path(args.reference_dir))
    report = {
        "reference": {
            "pages": len(reference),
            "statuses": sorted({str(p.get("reference_status", "")) for p in reference.values()}),
        },
        "note": ("Script-based character filtering (zh=CJK, en=ASCII letters/digits, other=symbols, "
                 "all=everything); no translation, no line-splitting dependence. "
                 "Non-verified references must not be reported as accuracy."),
        "models": {},
    }
    for spec in args.model:
        name, _, path = spec.partition("=")
        report["models"][name] = evaluate(Path(path), reference)
    text = json.dumps(report, ensure_ascii=False, indent=2)
    if args.out:
        Path(args.out).parent.mkdir(parents=True, exist_ok=True)
        Path(args.out).write_text(text + "\n", encoding="utf-8")
    print(text)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
