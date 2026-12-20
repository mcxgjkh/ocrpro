"""Writer isolation and duplicate/leakage audits for unified dataset manifests."""

from __future__ import annotations

import hashlib
import re


def normalize_text(text: str) -> str:
    return re.sub(r"\s+", "", text or "")


def text_fingerprint(text: str) -> str:
    return hashlib.sha256(normalize_text(text).encode("utf-8")).hexdigest()


def writer_sets(samples: list[dict]) -> dict[str, set[str]]:
    result: dict[str, set[str]] = {}
    for sample in samples:
        result.setdefault(str(sample.get("split", "unassigned")), set()).add(str(sample.get("writer_id", "")))
    result.get("unassigned", set()).discard("")
    return result


def writer_overlaps(samples: list[dict]) -> dict[str, list[str]]:
    """Pairwise writer overlaps between splits, e.g. {'test|train': ['w1', ...]}."""
    by_split = writer_sets(samples)
    splits = sorted(by_split)
    overlaps: dict[str, list[str]] = {}
    for i in range(len(splits)):
        for j in range(i + 1, len(splits)):
            a, b = splits[i], splits[j]
            shared = sorted(by_split[a] & by_split[b])
            if shared:
                overlaps[f"{a}|{b}"] = shared
    return overlaps


def duplicate_fingerprints(samples: list[dict], field: str) -> dict[str, int]:
    """Counts of identical values that appear in more than one split."""
    seen: dict[str, set[str]] = {}
    for sample in samples:
        value = sample.get(field)
        if not value:
            continue
        seen.setdefault(str(value), set()).add(str(sample.get("split", "unassigned")))
    return {k: len(v) for k, v in seen.items() if len(v) > 1}


def audit_split_leakage(samples: list[dict]) -> dict:
    overlaps = writer_overlaps(samples)
    text_hashes: dict[str, set[str]] = {}
    page_hashes: dict[str, set[str]] = {}
    image_hashes: dict[str, set[str]] = {}
    for sample in samples:
        split = str(sample.get("split", "unassigned"))
        text = str(sample.get("text", ""))
        if len(normalize_text(text)) >= 2:
            text_hashes.setdefault(text_fingerprint(text), set()).add(split)
        if sample.get("page_id"):
            page_hashes.setdefault(str(sample["page_id"]), set()).add(split)
        img_fp = sample.get("image_sha256") or ""
        if img_fp:
            image_hashes.setdefault(img_fp, set()).add(split)
    duplicate_text = {k: sorted(v) for k, v in text_hashes.items() if len(v) > 1}
    duplicate_pages = {k: sorted(v) for k, v in page_hashes.items() if len(v) > 1}
    duplicate_images = {k: sorted(v) for k, v in image_hashes.items() if len(v) > 1}
    # Isolated single characters legitimately repeat across writers; only flag
    # multi-character texts and images/pages as leakage candidates.
    return {
        "writer_overlaps": overlaps,
        "writer_disjoint": not overlaps,
        "duplicate_multi_char_texts_across_splits": len(duplicate_text),
        "duplicate_pages_across_splits": len(duplicate_pages),
        "duplicate_images_across_splits": len(duplicate_images),
        "ok": not overlaps and not duplicate_pages and not duplicate_images,
    }
